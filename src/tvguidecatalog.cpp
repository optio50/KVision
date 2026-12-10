#include "tvguidecatalog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>
#include <QVariantMap>
#include <algorithm>

namespace {
const int kMaxGuideBytes = 2 * 1024 * 1024;
const int kMaxPlaylistBytes = 256 * 1024;
const int kWanProbeTimeoutMs = 4000;
const int kWanProbeIntervalMs = 15000;

// Any one of these answering 204 means the public internet can be reached.
// The first success stops the round, so a working link only asks the first.
const char *kWanProbes[] = {
    "https://www.gstatic.com/generate_204",
    "https://cp.cloudflare.com/generate_204",
    "http://connectivity-check.ubuntu.com/",
};
const int kWanProbeCount = int(sizeof(kWanProbes) / sizeof(kWanProbes[0]));

QNetworkRequest tvGuideRequest(const QUrl &url, bool androidClient)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(20000);
    // The show lookup is the Android TV guide address. That address expects this client name.
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      androidClient ? QStringLiteral("okhttp/4.9.3") : QStringLiteral("KVision"));
    request.setRawHeader("Accept", "application/json, text/plain, */*");
    return request;
}

}


TvGuideCatalog::TvGuideCatalog(QObject *parent)
    : QObject(parent)
{
    m_wanTimer = new QTimer(this);
    m_wanTimer->setInterval(kWanProbeIntervalMs);
    connect(m_wanTimer, &QTimer::timeout, this, &TvGuideCatalog::probeWan);
    m_wanTimer->start();
    probeWan();
}

TvGuideCatalog::~TvGuideCatalog()
{
    if (m_listReply) {
        m_listReply->disconnect(this);
        m_listReply->abort();
    }
    if (m_playReply) {
        m_playReply->disconnect(this);
        m_playReply->abort();
    }
    if (m_wanTimer)
        m_wanTimer->stop();
    if (m_wanReply) {
        m_wanReply->disconnect(this);
        m_wanReply->abort();
    }
    if (m_scheduleReply) {
        m_scheduleReply->disconnect(this);
        m_scheduleReply->abort();
    }
    dropLiveTitleReplies();
}

void TvGuideCatalog::setWanUp(bool up)
{
    if (m_wanUp == up)
        return;
    m_wanUp = up;
    emit wanUpChanged();
}

void TvGuideCatalog::probeWan()
{
    if (m_wanReply)
        return;
    m_wanProbe = 0;
    startWanProbe();
}

void TvGuideCatalog::startWanProbe()
{
    if (m_wanProbe < 0 || m_wanProbe >= kWanProbeCount)
        return;
    QNetworkRequest request(QUrl(QString::fromLatin1(kWanProbes[m_wanProbe])));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kWanProbeTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVision"));
    QNetworkReply *reply = m_net.head(request);
    m_wanReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (m_wanReply == reply)
            m_wanReply = nullptr;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && tvGuideWanReachable(status)) {
            setWanUp(true);
            return;
        }
        if (m_wanProbe + 1 < kWanProbeCount) {
            ++m_wanProbe;
            startWanProbe();
            return;
        }
        setWanUp(false);
    });
}

QString TvGuideCatalog::cachePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/KVision/tv-guide");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/channels.json");
}

bool TvGuideCatalog::cacheIsFresh() const
{
    const QFileInfo info(cachePath());
    if (!info.exists() || !info.isFile())
        return false;
    const qint64 age = info.lastModified().secsTo(QDateTime::currentDateTime());
    return age >= 0 && age < 24 * 60 * 60;
}

QByteArray TvGuideCatalog::readCache() const
{
    QFile file(cachePath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray body = file.read(kMaxGuideBytes + 1);
    if (body.size() > kMaxGuideBytes)
        return {};
    return body;
}

void TvGuideCatalog::storeCache(const QByteArray &body) const
{
    if (body.isEmpty() || body.size() > kMaxGuideBytes)
        return;
    QSaveFile file(cachePath());
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(body);
    file.commit();
}

QVariantList TvGuideCatalog::categoryRows() const
{
    QHash<QString, int> counts;
    for (const TvChannel &channel : m_channels)
        counts[channel.genre] += 1;

    QVariantList rows;
    const QStringList names = tvGuideCategories(m_channels);
    for (const QString &name : names) {
        QVariantMap row;
        row.insert(QStringLiteral("name"), name);
        row.insert(QStringLiteral("count"), counts.value(name));
        rows.append(row);
    }
    return rows;
}

QVariantList TvGuideCatalog::sortedChannels(const QVector<TvChannel> &matched) const
{
    QVector<TvChannel> ordered = matched;
    std::sort(ordered.begin(), ordered.end(), [](const TvChannel &a, const TvChannel &b) {
        const bool aNumbered = a.number > 0;
        const bool bNumbered = b.number > 0;
        if (aNumbered != bNumbered)
            return aNumbered;
        if (a.number != b.number)
            return a.number < b.number;
        return a.name.localeAwareCompare(b.name) < 0;
    });

    QVariantList rows;
    for (const TvChannel &channel : ordered) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), channel.id);
        row.insert(QStringLiteral("name"), channel.name);
        row.insert(QStringLiteral("number"), channel.number);
        rows.append(row);
    }
    return rows;
}

QVariantList TvGuideCatalog::channelRows(const QString &genre) const
{
    QVector<TvChannel> matched;
    for (const TvChannel &channel : m_channels) {
        if (channel.genre == genre)
            matched.append(channel);
    }
    return sortedChannels(matched);
}

QVariantList TvGuideCatalog::guideChannels() const
{
    return sortedChannels(m_channels);
}

void TvGuideCatalog::dropLiveTitleReplies()
{
    const QVector<QPointer<QNetworkReply>> replies = m_titleReplies;
    m_titleReplies.clear();
    for (const QPointer<QNetworkReply> &reply : replies) {
        if (!reply)
            continue;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void TvGuideCatalog::emitLiveTitle(const QString &channelId)
{
    if (m_titleSent.contains(channelId))
        return;
    const TvGuideSlot slot = m_slots.value(channelId);
    const bool nowReady = slot.nowId.isEmpty() || m_titles.contains(slot.nowId);
    const bool nextReady = slot.nextId.isEmpty() || m_titles.contains(slot.nextId);
    if (!nowReady || !nextReady)
        return;
    m_titleSent.insert(channelId);
    emit liveTitleReady(channelId, m_titles.value(slot.nowId), m_titles.value(slot.nextId),
                        slot.nowStart, slot.nextStart);
}

void TvGuideCatalog::loadLiveSchedule()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!m_slots.isEmpty() && m_scheduleAt.isValid() && m_scheduleAt.secsTo(now) < 120) {
        emit liveScheduleReady(QString());
        return;
    }
    if (m_scheduleReply)
        return;

    ++m_scheduleGen;
    requestLiveSchedule(m_scheduleGen, m_guideListId == tvGuideBackupListId());
}

void TvGuideCatalog::requestLiveSchedule(int generation, bool backup)
{
    if (m_scheduleReply) {
        m_scheduleReply->abort();
        m_scheduleReply = nullptr;
    }
    const QString listId = backup ? tvGuideBackupListId() : tvGuidePrimaryListId();
    QNetworkReply *reply = m_net.get(tvGuideRequest(tvGuideNowNextUrl(listId), true));
    m_scheduleReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, backup, listId]() {
        if (m_scheduleReply == reply)
            m_scheduleReply = nullptr;
        reply->deleteLater();
        if (generation != m_scheduleGen)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->read(kMaxGuideBytes + 1);
        const bool httpBad = reply->error() != QNetworkReply::NoError || status >= 400 || body.size() > kMaxGuideBytes;
        const QJsonDocument doc = httpBad ? QJsonDocument() : QJsonDocument::fromJson(body);
        if (httpBad || !doc.isObject()) {
            if (!backup) {
                requestLiveSchedule(generation, true);
                return;
            }
            emit liveScheduleReady(QStringLiteral("The live guide could not be read."));
            return;
        }
        m_guideListId = listId;
        m_slots = tvGuideNowAndNext(doc.object(), QDateTime::currentDateTimeUtc().toMSecsSinceEpoch());
        m_scheduleAt = QDateTime::currentDateTimeUtc();
        emit liveScheduleReady(m_slots.isEmpty() ? QStringLiteral("The live guide has no shows.") : QString());
    });
}

void TvGuideCatalog::loadLiveTitles(const QVariantList &channelIds)
{
    ++m_titleGen;
    const int generation = m_titleGen;
    dropLiveTitleReplies();
    m_titleChannels.clear();
    m_titleSent.clear();

    QSet<QString> need;
    for (const QVariant &value : channelIds) {
        const QString channelId = value.toString().trimmed();
        if (!tvGuideChannelIdOk(channelId))
            continue;
        m_titleChannels.append(channelId);
        const TvGuideSlot slot = m_slots.value(channelId);
        if (!slot.nowId.isEmpty() && !m_titles.contains(slot.nowId))
            need.insert(slot.nowId);
        if (!slot.nextId.isEmpty() && !m_titles.contains(slot.nextId))
            need.insert(slot.nextId);
        emitLiveTitle(channelId);
    }

    for (const QString &assetId : need) {
        if (!tvGuideAssetIdOk(assetId))
            continue;
        QUrl url(QStringLiteral("https://android-tv-mds.xumo.com/v2/assets/asset/%1.json").arg(assetId));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("f"), QStringLiteral("title"));
        url.setQuery(query);
        QNetworkReply *reply = m_net.get(tvGuideRequest(url, true));
        m_titleReplies.append(reply);
        connect(reply, &QNetworkReply::finished, this, [this, reply, generation, assetId]() {
            m_titleReplies.removeAll(reply);
            reply->deleteLater();
            if (generation != m_titleGen)
                return;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray body = reply->read(64 * 1024);
            if (reply->error() == QNetworkReply::NoError && status < 400)
                m_titles.insert(assetId, tvGuideAssetTitle(body));
            else
                m_titles.insert(assetId, QString());
            for (const QString &channelId : m_titleChannels)
                emitLiveTitle(channelId);
        });
    }
}

void TvGuideCatalog::applyList(const QByteArray &body, int generation, const QString &networkError)
{
    if (generation != m_listGen)
        return;
    const TvGuideList parsed = parseTvGuideList(body);
    if (parsed.ok && !parsed.channels.isEmpty()) {
        m_channels = parsed.channels;
        emit channelsReady(QString());
        return;
    }
    if (!m_channels.isEmpty()) {
        emit channelsReady(networkError);
        return;
    }
    emit channelsReady(networkError.isEmpty()
                           ? QStringLiteral("The TV guide has no channels.")
                           : networkError);
}

void TvGuideCatalog::loadChannels(bool refresh)
{
    ++m_listGen;
    const int generation = m_listGen;
    if (m_listReply) {
        m_listReply->abort();
        m_listReply = nullptr;
    }

    if (!refresh) {
        const QByteArray cached = readCache();
        const TvGuideList parsed = parseTvGuideList(cached);
        if (parsed.ok && !parsed.channels.isEmpty() && cacheIsFresh()) {
            m_channels = parsed.channels;
            QTimer::singleShot(0, this, [this, generation]() {
                if (generation != m_listGen)
                    return;
                emit channelsReady(QString());
            });
            return;
        }
    }

    requestChannelList(generation, false);
}

void TvGuideCatalog::requestChannelList(int generation, bool backup)
{
    if (m_listReply) {
        m_listReply->abort();
        m_listReply = nullptr;
    }
    const QString listId = backup ? tvGuideBackupListId() : tvGuidePrimaryListId();
    QNetworkReply *reply = m_net.get(tvGuideRequest(tvGuideChannelListUrl(listId), false));
    m_listReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, backup, listId]() {
        if (m_listReply == reply)
            m_listReply = nullptr;
        reply->deleteLater();
        if (generation != m_listGen)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        const bool httpBad = reply->error() != QNetworkReply::NoError || status >= 400 || body.size() > kMaxGuideBytes;
        const TvGuideList parsed = httpBad ? TvGuideList() : parseTvGuideList(body);
        if (!httpBad && parsed.ok && !parsed.channels.isEmpty()) {
            m_guideListId = listId;
            storeCache(body);
            applyList(body, generation, QString());
            return;
        }
        if (!backup) {
            requestChannelList(generation, true);
            return;
        }
        const QByteArray cached = readCache();
        const TvGuideList stale = parseTvGuideList(cached);
        if (stale.ok && !stale.channels.isEmpty()) {
            applyList(cached, generation, QString());
            return;
        }
        applyList(QByteArray(), generation, QStringLiteral("The TV guide could not be read."));
    });
}

void TvGuideCatalog::clearPictures()
{
    const bool hadChoices = !m_pictures.isEmpty();
    const bool hadId = !m_pictureChoiceId.isEmpty();
    m_pictures.clear();
    m_pictureChoiceId.clear();
    if (hadChoices)
        emit pictureChoicesChanged();
    if (hadId)
        emit pictureChoiceIdChanged();
}

QVariantList TvGuideCatalog::pictureChoices() const
{
    QVariantList rows;
    rows.reserve(m_pictures.size());
    for (const TvGuidePicture &picture : m_pictures) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), picture.id);
        row.insert(QStringLiteral("button"), picture.button);
        row.insert(QStringLiteral("label"), picture.label);
        rows.append(row);
    }
    return rows;
}

void TvGuideCatalog::publishPictures(const QVector<TvGuidePicture> &pictures, const QString &chosenUrl)
{
    QString id;
    for (const TvGuidePicture &picture : pictures) {
        if (picture.url == chosenUrl) {
            id = picture.id;
            break;
        }
    }
    m_pictures = pictures;
    const bool idChanged = id != m_pictureChoiceId;
    m_pictureChoiceId = id;
    emit pictureChoicesChanged();
    if (idChanged)
        emit pictureChoiceIdChanged();
}

void TvGuideCatalog::selectPicture(const QString &id)
{
    if (id.isEmpty() || id == m_pictureChoiceId)
        return;
    for (const TvGuidePicture &picture : m_pictures) {
        if (picture.id != id || picture.url.isEmpty())
            continue;
        m_pictureChoiceId = id;
        emit pictureChoiceIdChanged();
        emit pictureSelected(picture.url);
        return;
    }
}

void TvGuideCatalog::finishPlay(int generation, const QString &channelId, const QString &playUrl, const QString &error)
{
    if (generation != m_playGen)
        return;
    emit streamReady(channelId, playUrl, error);
}

void TvGuideCatalog::requestAsset(int generation, const QString &channelId, const QString &assetId)
{
    if (!tvGuideAssetIdOk(assetId)) {
        finishPlay(generation, channelId, QString(), QStringLiteral("This channel has no show right now."));
        return;
    }
    QUrl url(QStringLiteral("https://android-tv-mds.xumo.com/v2/assets/asset/%1.json").arg(assetId));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("f"), QStringLiteral("providers"));
    url.setQuery(query);
    QNetworkReply *reply = m_net.get(tvGuideRequest(url, true));
    m_playReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, channelId]() {
        if (m_playReply == reply)
            m_playReply = nullptr;
        reply->deleteLater();
        if (generation != m_playGen)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || status >= 400 || body.size() > kMaxGuideBytes) {
            finishPlay(generation, channelId, QString(), QStringLiteral("The channel guide could not be read."));
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        const QString raw = tvGuideAssetStream(doc.object());
        const QString play = tvGuideFillStreamUri(raw);
        if (!play.contains(QLatin1String(".m3u8"))) {
            finishPlay(generation, channelId, QString(), QStringLiteral("This channel did not offer a picture."));
            return;
        }
        requestPlaylist(generation, channelId, play);
    });
}

void TvGuideCatalog::requestPlaylist(int generation, const QString &channelId, const QString &masterUrl)
{
    const QUrl url(masterUrl);
    if (!url.isValid() || url.scheme().isEmpty()) {
        finishPlay(generation, channelId, masterUrl, QString());
        return;
    }
    // The master names every picture size. Keep that list for the formats window
    // and start the player on one size. A failed read still plays the master.
    QNetworkReply *reply = m_net.get(tvGuideRequest(url, false));
    m_playReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, channelId, masterUrl]() {
        if (m_playReply == reply)
            m_playReply = nullptr;
        reply->deleteLater();
        if (generation != m_playGen)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->read(kMaxPlaylistBytes + 1);
        if (reply->error() != QNetworkReply::NoError || status >= 400 || body.size() > kMaxPlaylistBytes
            || !body.contains("#EXTM3U")) {
            finishPlay(generation, channelId, masterUrl, QString());
            return;
        }
        const QString finalUrl = reply->url().toString(QUrl::FullyEncoded);
        const QString base = finalUrl.isEmpty() ? masterUrl : finalUrl;
        const QVector<TvGuidePicture> pictures = tvGuidePictures(base, body);
        const QString chosen = tvGuidePickPlayUrl(base, body, tvGuideSubstreamMaxBits());
        publishPictures(pictures, chosen);
        finishPlay(generation, channelId, chosen.isEmpty() ? masterUrl : chosen, QString());
    });
}

void TvGuideCatalog::playChannel(const QString &channelId)
{
    clearPictures();
    if (!tvGuideChannelIdOk(channelId)) {
        emit streamReady(channelId, QString(), QStringLiteral("This channel did not offer a picture."));
        return;
    }
    ++m_playGen;
    const int generation = m_playGen;
    if (m_playReply) {
        m_playReply->abort();
        m_playReply = nullptr;
    }

    const int hour = QDateTime::currentDateTimeUtc().time().hour();
    QUrl url(QStringLiteral("https://android-tv-mds.xumo.com/v2/channels/channel/%1/broadcast.json").arg(channelId));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("hour"), QString::number(hour));
    url.setQuery(query);
    QNetworkReply *reply = m_net.get(tvGuideRequest(url, true));
    m_playReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, channelId]() {
        if (m_playReply == reply)
            m_playReply = nullptr;
        reply->deleteLater();
        if (generation != m_playGen)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || status >= 400 || body.size() > kMaxGuideBytes) {
            finishPlay(generation, channelId, QString(), QStringLiteral("The channel guide could not be read."));
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        if (!doc.isObject()) {
            finishPlay(generation, channelId, QString(), QStringLiteral("The channel guide could not be read."));
            return;
        }
        const QJsonObject broadcast = doc.object();
        const QString direct = tvGuideFillStreamUri(tvGuideBroadcastStream(broadcast));
        if (direct.contains(QLatin1String(".m3u8"))) {
            requestPlaylist(generation, channelId, direct);
            return;
        }
        requestAsset(generation, channelId, tvGuideCurrentAssetId(broadcast, QDateTime::currentDateTimeUtc()));
    });
}

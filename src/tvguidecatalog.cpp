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

QUrl tvGuideListUrl()
{
    QUrl url(QStringLiteral("https://valencia-app-mds.xumo.com/v2/proxy/channels/list/10006.json"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("geoId"), QStringLiteral("us"));
    url.setQuery(query);
    return url;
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

QVariantList TvGuideCatalog::channelRows(const QString &genre) const
{
    QVector<TvChannel> matched;
    for (const TvChannel &channel : m_channels) {
        if (channel.genre == genre)
            matched.append(channel);
    }
    std::sort(matched.begin(), matched.end(), [](const TvChannel &a, const TvChannel &b) {
        const bool aNumbered = a.number > 0;
        const bool bNumbered = b.number > 0;
        if (aNumbered != bNumbered)
            return aNumbered;
        if (a.number != b.number)
            return a.number < b.number;
        return a.name.localeAwareCompare(b.name) < 0;
    });

    QVariantList rows;
    for (const TvChannel &channel : matched) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), channel.id);
        row.insert(QStringLiteral("name"), channel.name);
        row.insert(QStringLiteral("number"), channel.number);
        rows.append(row);
    }
    return rows;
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

    QNetworkReply *reply = m_net.get(tvGuideRequest(tvGuideListUrl(), false));
    m_listReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        if (m_listReply == reply)
            m_listReply = nullptr;
        reply->deleteLater();
        if (generation != m_listGen)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || status >= 400 || body.size() > kMaxGuideBytes) {
            const QByteArray cached = readCache();
            const TvGuideList stale = parseTvGuideList(cached);
            if (stale.ok && !stale.channels.isEmpty()) {
                applyList(cached, generation, QString());
                return;
            }
            applyList(QByteArray(), generation, QStringLiteral("The TV guide could not be read."));
            return;
        }
        const TvGuideList parsed = parseTvGuideList(body);
        if (parsed.ok && !parsed.channels.isEmpty())
            storeCache(body);
        applyList(body, generation, QStringLiteral("The TV guide could not be read."));
    });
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
    // The master names every picture size. Read it and hand the player one size.
    // A failed read still plays the master, so the channel is not dropped.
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
        const QString chosen = tvGuidePickPlayUrl(finalUrl.isEmpty() ? masterUrl : finalUrl, body,
                                                   tvGuideSubstreamMaxBits());
        finishPlay(generation, channelId, chosen.isEmpty() ? masterUrl : chosen, QString());
    });
}

void TvGuideCatalog::playChannel(const QString &channelId)
{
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

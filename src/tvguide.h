#ifndef TVGUIDE_H
#define TVGUIDE_H

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <QVector>
#include <algorithm>

// One live channel from the free TV guide. The play address is not part of this
// record: it is only good for the current show and is read when a channel is chosen.
struct TvChannel {
    QString id;
    QString name;
    QString genre;
    int number = 0;
};

struct TvGuideList {
    bool ok = false;
    QVector<TvChannel> channels;
};

inline QStringList tvGuideCategoryOrder()
{
    return {
        QStringLiteral("Holiday HQ"),
        QStringLiteral("News"),
        QStringLiteral("Movies"),
        QStringLiteral("Sports"),
        QStringLiteral("Combat Sports"),
        QStringLiteral("Automotive"),
        QStringLiteral("Crime TV"),
        QStringLiteral("Action & Drama"),
        QStringLiteral("Comedy"),
        QStringLiteral("Horror & Sci-Fi"),
        QStringLiteral("Animals & Nature"),
        QStringLiteral("Latino"),
        QStringLiteral("Westerns & Country"),
        QStringLiteral("Home & Design"),
        QStringLiteral("Game Shows"),
        QStringLiteral("Food"),
        QStringLiteral("Travel & Lifestyle"),
        QStringLiteral("Reality TV"),
        QStringLiteral("Daytime TV"),
        QStringLiteral("Classic TV"),
        QStringLiteral("History & Learning"),
        QStringLiteral("Faith & Family"),
        QStringLiteral("Kids"),
        QStringLiteral("Pop Culture"),
        QStringLiteral("Music & Radio"),
        QStringLiteral("Local News")
    };
}

inline bool tvGuideIsDrmCallsign(const QString &callsign)
{
    return callsign.endsWith(QLatin1String("-DRM"))
        || callsign.endsWith(QLatin1String("DRM-CMS"));
}

inline QString tvGuideJsonId(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(static_cast<qint64>(value.toDouble()));
    return {};
}

inline int tvGuideJsonInt(const QJsonValue &value)
{
    if (value.isDouble())
        return static_cast<int>(value.toDouble());
    bool ok = false;
    const int n = value.toString().trimmed().toInt(&ok);
    return ok ? n : 0;
}

inline QString tvGuideGenreName(const QJsonValue &genre)
{
    if (genre.isString()) {
        const QString text = genre.toString().trimmed();
        return text.isEmpty() ? QStringLiteral("General") : text;
    }
    if (genre.isArray()) {
        const QJsonArray list = genre.toArray();
        if (!list.isEmpty() && list.at(0).isObject()) {
            const QString text = list.at(0).toObject().value(QStringLiteral("value")).toString().trimmed();
            if (!text.isEmpty())
                return text;
        }
    }
    return QStringLiteral("General");
}

inline bool tvGuideIsLive(const QJsonObject &item)
{
    const QJsonValue live = item.value(QStringLiteral("properties")).toObject().value(QStringLiteral("is_live"));
    if (live.isBool())
        return live.toBool();
    return live.toString() == QLatin1String("true");
}

inline QString tvGuideChannelId(const QJsonObject &item)
{
    const QJsonValue guid = item.value(QStringLiteral("guid"));
    if (guid.isObject())
        return tvGuideJsonId(guid.toObject().value(QStringLiteral("value")));
    return tvGuideJsonId(guid);
}

inline TvGuideList parseTvGuideList(const QByteArray &body)
{
    TvGuideList result;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return result;

    const QJsonObject root = doc.object();
    QJsonArray items;
    const QJsonValue channel = root.value(QStringLiteral("channel"));
    if (channel.isObject())
        items = channel.toObject().value(QStringLiteral("item")).toArray();
    else if (root.value(QStringLiteral("items")).isArray())
        items = root.value(QStringLiteral("items")).toArray();
    else
        return result;

    result.ok = true;
    for (const QJsonValue &value : items) {
        if (!value.isObject())
            continue;
        const QJsonObject item = value.toObject();
        if (tvGuideIsDrmCallsign(item.value(QStringLiteral("callsign")).toString()))
            continue;
        if (!tvGuideIsLive(item))
            continue;
        const QString id = tvGuideChannelId(item);
        const QString name = item.value(QStringLiteral("title")).toString().trimmed();
        if (id.isEmpty() || name.isEmpty())
            continue;
        TvChannel row;
        row.id = id;
        row.name = name;
        row.genre = tvGuideGenreName(item.value(QStringLiteral("genre")));
        row.number = tvGuideJsonInt(item.value(QStringLiteral("number")));
        result.channels.append(row);
    }
    return result;
}

inline QStringList tvGuideCategories(const QVector<TvChannel> &channels)
{
    QSet<QString> have;
    for (const TvChannel &channel : channels)
        have.insert(channel.genre);

    QStringList names;
    for (const QString &name : tvGuideCategoryOrder()) {
        if (have.remove(name))
            names.append(name);
    }
    QStringList rest = have.values();
    rest.sort();
    names.append(rest);
    return names;
}

inline QDateTime tvGuideTime(const QString &raw)
{
    QString text = raw.trimmed();
    if (text.endsWith(QLatin1Char('Z'))) {
        text.chop(1);
        text += QLatin1String("+00:00");
    }
    const int t = text.indexOf(QLatin1Char('T'));
    const int dot = t >= 0 ? text.indexOf(QLatin1Char('.'), t) : -1;
    if (dot > 0) {
        int zone = text.indexOf(QLatin1Char('+'), dot);
        if (zone < 0)
            zone = text.indexOf(QLatin1Char('-'), dot);
        if (zone > dot)
            text.remove(dot, zone - dot);
        else
            text = text.left(dot);
    }
    const QDateTime parsed = QDateTime::fromString(text, Qt::ISODate);
    if (!parsed.isValid())
        return {};
    return parsed.toUTC();
}

inline QString tvGuideCurrentAssetId(const QJsonObject &broadcast, const QDateTime &now)
{
    const QJsonArray assets = broadcast.value(QStringLiteral("assets")).toArray();
    QString fallback;
    const QDateTime moment = now.toUTC();
    for (const QJsonValue &value : assets) {
        if (!value.isObject())
            continue;
        const QJsonObject asset = value.toObject();
        const QString id = tvGuideJsonId(asset.value(QStringLiteral("id")));
        if (id.isEmpty())
            continue;
        if (fallback.isEmpty())
            fallback = id;
        const QDateTime start = tvGuideTime(asset.value(QStringLiteral("start")).toString());
        const QDateTime end = tvGuideTime(asset.value(QStringLiteral("end")).toString());
        if (start.isValid() && end.isValid() && start <= moment && moment < end)
            return id;
    }
    return fallback;
}

inline QString tvGuideBroadcastStream(const QJsonObject &broadcast)
{
    const QString direct = broadcast.value(QStringLiteral("ssaiStreamUrl")).toString();
    if (direct.contains(QLatin1String(".m3u8")))
        return direct;
    const QJsonArray urls = broadcast.value(QStringLiteral("ssaiStreamUrls")).toArray();
    for (const QJsonValue &value : urls) {
        if (value.isString() && value.toString().contains(QLatin1String(".m3u8")))
            return value.toString();
        if (!value.isObject())
            continue;
        const QJsonObject obj = value.toObject();
        const QString uri = obj.value(QStringLiteral("uri")).toString();
        if (uri.contains(QLatin1String(".m3u8")))
            return uri;
        const QString url = obj.value(QStringLiteral("url")).toString();
        if (url.contains(QLatin1String(".m3u8")))
            return url;
    }
    return {};
}

inline QString tvGuideAssetStream(const QJsonObject &asset)
{
    QString fallback;
    const QJsonArray providers = asset.value(QStringLiteral("providers")).toArray();
    for (const QJsonValue &providerValue : providers) {
        const QJsonArray sources = providerValue.toObject().value(QStringLiteral("sources")).toArray();
        for (const QJsonValue &sourceValue : sources) {
            const QJsonObject source = sourceValue.toObject();
            const QString uri = source.value(QStringLiteral("uri")).toString();
            if (uri.isEmpty())
                continue;
            const QString type = source.value(QStringLiteral("type")).toString();
            if (type == QLatin1String("application/x-mpegURL") || uri.contains(QLatin1String(".m3u8")))
                return uri;
            if (fallback.isEmpty())
                fallback = uri;
        }
    }
    return fallback;
}

inline bool tvGuideChannelIdOk(const QString &id)
{
    if (id.isEmpty() || id.size() > 32)
        return false;
    for (const QChar ch : id) {
        if (!ch.isDigit())
            return false;
    }
    return true;
}

inline bool tvGuideAssetIdOk(const QString &id)
{
    if (id.isEmpty() || id.size() > 64)
        return false;
    for (const QChar ch : id) {
        if (!ch.isLetterOrNumber() && ch != QLatin1Char('_') && ch != QLatin1Char('-'))
            return false;
    }
    return true;
}

// One channel in the live guide: the show on now, and the one after it.
struct TvGuideSlot {
    QString nowId;
    QString nextId;
    qint64 nowStart = 0;
    qint64 nextStart = 0;
};

inline QString tvGuideAssetTitle(const QByteArray &body)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject())
        return {};
    return doc.object().value(QStringLiteral("title")).toString().trimmed();
}

// The on-now list is two rows per channel, with no show names. Names are read later.
inline QHash<QString, TvGuideSlot> tvGuideNowAndNext(const QJsonObject &root, qint64 nowMs)
{
    struct Hit {
        QString id;
        qint64 start = 0;
        qint64 end = 0;
    };
    QHash<QString, QVector<Hit>> byChannel;
    const QJsonArray results = root.value(QStringLiteral("results")).toArray();
    for (const QJsonValue &value : results) {
        if (!value.isObject())
            continue;
        const QJsonObject item = value.toObject();
        const QString channelId = tvGuideJsonId(item.value(QStringLiteral("channelId")));
        const QString assetId = tvGuideJsonId(item.value(QStringLiteral("id")));
        if (!tvGuideChannelIdOk(channelId) || !tvGuideAssetIdOk(assetId))
            continue;
        const qint64 start = static_cast<qint64>(item.value(QStringLiteral("start")).toDouble());
        const qint64 end = static_cast<qint64>(item.value(QStringLiteral("end")).toDouble());
        if (start <= 0 || end <= start)
            continue;
        byChannel[channelId].append(Hit{assetId, start, end});
    }

    QHash<QString, TvGuideSlot> guideSlots;
    for (auto it = byChannel.constBegin(); it != byChannel.constEnd(); ++it) {
        QVector<Hit> hits = it.value();
        std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.start < b.start; });
        TvGuideSlot slot;
        int nowIndex = -1;
        for (int i = 0; i < hits.size(); ++i) {
            if (hits.at(i).start <= nowMs && nowMs < hits.at(i).end) {
                nowIndex = i;
                break;
            }
        }
        if (nowIndex >= 0) {
            slot.nowId = hits.at(nowIndex).id;
            slot.nowStart = hits.at(nowIndex).start;
            if (nowIndex + 1 < hits.size()) {
                slot.nextId = hits.at(nowIndex + 1).id;
                slot.nextStart = hits.at(nowIndex + 1).start;
            }
        } else {
            for (const Hit &hit : hits) {
                if (hit.start >= nowMs) {
                    slot.nextId = hit.id;
                    slot.nextStart = hit.start;
                    break;
                }
            }
        }
        if (!slot.nowId.isEmpty() || !slot.nextId.isEmpty())
            guideSlots.insert(it.key(), slot);
    }
    return guideSlots;
}

// Watch TV asks for list 10006. List 10032 is the same live catalog and is used
// only after 10006 fails.
inline QString tvGuidePrimaryListId()
{
    return QStringLiteral("10006");
}

inline QString tvGuideBackupListId()
{
    return QStringLiteral("10032");
}

inline QUrl tvGuideChannelListUrl(const QString &listId)
{
    if (listId == tvGuideBackupListId())
        return QUrl(QStringLiteral("https://android-tv-mds.xumo.com/v2/channels/list/10032.json"));
    QUrl url(QStringLiteral("https://valencia-app-mds.xumo.com/v2/proxy/channels/list/10006.json"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("geoId"), QStringLiteral("us"));
    url.setQuery(query);
    return url;
}

inline QUrl tvGuideNowNextUrl(const QString &listId)
{
    const QString id = (listId == tvGuideBackupListId()) ? listId : tvGuidePrimaryListId();
    return QUrl(QStringLiteral("https://android-tv-mds.xumo.com/v2/channels/list/%1/onnowandnext.json").arg(id));
}

// The guide leaves bracket words in the play address. They are filled in when
// the channel is chosen. Anything still in brackets is removed.
inline QString tvGuideFillStreamUri(const QString &uri)
{
    if (uri.isEmpty())
        return {};
    QString out = uri;
    out.replace(QLatin1String("[PLATFORM]"), QLatin1String("web"));
    out.replace(QLatin1String("[APP_VERSION]"), QLatin1String("1.0.0"));
    out.replace(QLatin1String("[timestamp]"), QString::number(QDateTime::currentMSecsSinceEpoch()));
    out.replace(QLatin1String("[app_bundle]"), QLatin1String("web.xumo.com"));
    out.replace(QLatin1String("[device_make]"), QLatin1String("KVision"));
    out.replace(QLatin1String("[device_model]"), QLatin1String("KVision"));
    out.replace(QLatin1String("[content_language]"), QLatin1String("en"));
    out.replace(QLatin1String("[IS_LAT]"), QLatin1String("0"));
    const QString bare = QUuid::createUuid().toString(QUuid::WithoutBraces);
    out.replace(QLatin1String("[IFA]"), bare);
    out.replace(QLatin1String("[SESSION_ID]"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    out.replace(QLatin1String("[DEVICE_ID]"), QString(bare).remove(QLatin1Char('-')));
    for (;;) {
        const int open = out.indexOf(QLatin1Char('['));
        if (open < 0)
            break;
        const int close = out.indexOf(QLatin1Char(']'), open + 1);
        if (close < 0)
            break;
        out.remove(open, close - open + 1);
    }
    return out;
}

// The reachability checks answer 204 when the public internet can be reached.
// A portal login page answers 200. A redirect keeps its own status.
inline bool tvGuideWanReachable(int httpStatus)
{
    return httpStatus == 204;
}

// Watch TV is offered while the public internet answers. A tile that is already
// showing a channel keeps its close row, so the camera can be put back.
inline bool tvGuideMenuVisible(bool wanUp, bool tileIsWatching)
{
    return wanUp || tileIsWatching;
}

// A channel master names every picture size. A new channel starts at one size:
// the sharpest picture at or under this cap. When every picture is larger, the
// smallest. Two and a half megabits leaves a clear picture without pulling the
// larger sizes. The formats window can play one of the other sizes afterwards.
inline int tvGuideSubstreamMaxBits()
{
    return 2500000;
}

// One picture size from a channel master. The play address stays in this record
// and is not handed to the window. The window sees the id, the short button
// name, and the label.
struct TvGuidePicture {
    QString id;
    int width = 0;
    int height = 0;
    qint64 bits = 0;
    QString url;
    QString button;
    QString label;
};

inline bool tvGuideStreamInfLine(const QString &line)
{
    return line.startsWith(QLatin1String("#EXT-X-STREAM-INF:"), Qt::CaseInsensitive);
}

// BANDWIDTH= is its own attribute. AVERAGE-BANDWIDTH= contains the same letters
// and is a different number. The real one starts after the tag's colon, a
// comma, or a space.
inline bool tvGuideReadBandwidth(const QString &line, qint64 *bits)
{
    const QString key = QStringLiteral("BANDWIDTH=");
    int from = 0;
    while (from < line.size()) {
        const int at = line.indexOf(key, from, Qt::CaseInsensitive);
        if (at < 0)
            return false;
        const bool boundary = at == 0
            || line.at(at - 1) == QLatin1Char(':')
            || line.at(at - 1) == QLatin1Char(',')
            || line.at(at - 1).isSpace();
        from = at + key.size();
        if (!boundary || from >= line.size() || !line.at(from).isDigit())
            continue;
        qint64 value = 0;
        while (from < line.size() && line.at(from).isDigit()) {
            const int digit = line.at(from).unicode() - QLatin1Char('0').unicode();
            if (value > (qint64(1) << 62) / 10)
                return false;
            value = value * 10 + digit;
            ++from;
        }
        *bits = value;
        return true;
    }
    return false;
}

inline bool tvGuideStreamInfHasPicture(const QString &line)
{
    if (line.contains(QLatin1String("RESOLUTION="), Qt::CaseInsensitive))
        return true;
    const QString lower = line.toLower();
    return lower.contains(QLatin1String("avc1"))
        || lower.contains(QLatin1String("hvc1"))
        || lower.contains(QLatin1String("hev1"))
        || lower.contains(QLatin1String("vp09"))
        || lower.contains(QLatin1String("vp9"))
        || lower.contains(QLatin1String("av01"));
}

// A relative size is resolved against the address that returned the master,
// after any redirect. The master's query is left behind, because the size
// address carries its own.
inline QString tvGuideResolveRendition(const QString &masterUrl, const QString &ref)
{
    const QString trimmed = ref.trimmed();
    if (trimmed.isEmpty())
        return {};
    return QUrl(masterUrl).resolved(QUrl(trimmed)).toString(QUrl::FullyEncoded);
}

inline bool tvGuideReadResolution(const QString &line, int *width, int *height)
{
    const QString key = QStringLiteral("RESOLUTION=");
    int from = 0;
    while (from < line.size()) {
        const int at = line.indexOf(key, from, Qt::CaseInsensitive);
        if (at < 0)
            return false;
        const bool boundary = at == 0
            || line.at(at - 1) == QLatin1Char(':')
            || line.at(at - 1) == QLatin1Char(',')
            || line.at(at - 1).isSpace();
        from = at + key.size();
        if (!boundary)
            continue;
        int wide = 0;
        int high = 0;
        bool inHigh = false;
        bool any = false;
        for (; from < line.size(); ++from) {
            const QChar letter = line.at(from);
            if (letter.isDigit()) {
                any = true;
                int *part = inHigh ? &high : &wide;
                if (*part > (1 << 20) / 10)
                    return false;
                *part = *part * 10 + (letter.unicode() - QLatin1Char('0').unicode());
                continue;
            }
            if (!inHigh && (letter == QLatin1Char('x') || letter == QLatin1Char('X'))) {
                inHigh = true;
                continue;
            }
            break;
        }
        if (!any || !inHigh)
            continue;
        *width = wide;
        *height = high;
        return true;
    }
    return false;
}

// Bits per second, shown the same way as a YouTube row: 2.0M, or 450k under a megabit.
inline QString tvGuideBitrateText(qint64 bits)
{
    if (bits <= 0)
        return {};
    const qint64 kbps = bits / 1000;
    if (kbps <= 0)
        return {};
    if (kbps >= 1000) {
        const qint64 tenths = (kbps + 50) / 100;
        return QString::number(tenths / 10) + QLatin1Char('.') + QString::number(tenths % 10) + QLatin1Char('M');
    }
    return QString::number(kbps) + QLatin1Char('k');
}

inline QString tvGuidePictureButton(int height)
{
    if (height <= 0)
        return QStringLiteral("Picture");
    return QString::number(height) + QLatin1Char('p');
}

inline QString tvGuidePictureLabel(int height, qint64 bits)
{
    QString text = tvGuidePictureButton(height);
    const QString rate = tvGuideBitrateText(bits);
    if (!rate.isEmpty())
        text += QLatin1Char(' ') + rate;
    return text;
}

// Picture rows only, in playlist order. An audio-only row and an I-frame row
// are left out. Two rows with the same height and bitrate get distinct ids.
inline QVector<TvGuidePicture> tvGuideReadPictures(const QString &masterUrl, const QByteArray &playlist)
{
    QVector<TvGuidePicture> pictures;
    QSet<QString> usedIds;
    QString pending;
    bool havePending = false;
    const QStringList lines = QString::fromUtf8(playlist).split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        if (tvGuideStreamInfLine(line)) {
            pending = line;
            havePending = true;
            continue;
        }
        if (line.startsWith(QLatin1Char('#')))
            continue;
        if (!havePending)
            continue;
        const QString inf = pending;
        havePending = false;
        pending.clear();
        if (!tvGuideStreamInfHasPicture(inf))
            continue;
        qint64 bits = 0;
        if (!tvGuideReadBandwidth(inf, &bits))
            continue;
        const QString resolved = tvGuideResolveRendition(masterUrl, line);
        if (resolved.isEmpty())
            continue;
        TvGuidePicture picture;
        picture.bits = bits;
        picture.url = resolved;
        tvGuideReadResolution(inf, &picture.width, &picture.height);
        picture.button = tvGuidePictureButton(picture.height);
        picture.label = tvGuidePictureLabel(picture.height, picture.bits);
        QString id = QString::number(picture.height) + QLatin1Char('-') + QString::number(picture.bits);
        if (usedIds.contains(id)) {
            int extra = 2;
            QString next;
            do {
                next = id + QLatin1Char('-') + QString::number(extra);
                ++extra;
            } while (usedIds.contains(next));
            id = next;
        }
        usedIds.insert(id);
        picture.id = id;
        pictures.append(picture);
    }
    return pictures;
}

// Tallest first. The same height is ordered by bitrate, largest first.
inline QVector<TvGuidePicture> tvGuidePictures(const QString &masterUrl, const QByteArray &playlist)
{
    QVector<TvGuidePicture> pictures = tvGuideReadPictures(masterUrl, playlist);
    std::sort(pictures.begin(), pictures.end(), [](const TvGuidePicture &a, const TvGuidePicture &b) {
        if (a.height != b.height)
            return a.height > b.height;
        if (a.bits != b.bits)
            return a.bits > b.bits;
        return a.id < b.id;
    });
    return pictures;
}

// masterUrl is the address that returned playlist, after any redirect.
// A playlist that is already one size, or that has no usable picture, is
// returned unchanged. Equal bitrates keep the later row.
inline QString tvGuidePickPlayUrl(const QString &masterUrl, const QByteArray &playlist, int maxBits)
{
    const QVector<TvGuidePicture> pictures = tvGuideReadPictures(masterUrl, playlist);
    const TvGuidePicture *best = nullptr;
    const TvGuidePicture *lowest = nullptr;
    for (const TvGuidePicture &picture : pictures) {
        if (!lowest || picture.bits < lowest->bits)
            lowest = &picture;
        if (picture.bits <= qint64(maxBits) && (!best || picture.bits >= best->bits))
            best = &picture;
    }
    if (best)
        return best->url;
    if (lowest)
        return lowest->url;
    return masterUrl;
}

#endif // TVGUIDE_H

#ifndef YOUTUBE_H
#define YOUTUBE_H

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QVector>

// A YouTube page KVision may store. The signed media address is never stored.
struct YouTubeChannel {
    QString id;
    QString name;
    QString group;
    QString url;
    bool enabled = true;
    bool builtin = false;
};

// One video from a channel's Videos tab. The watch page is what the tile asks yt-dlp to play.
struct YouTubeListedVideo {
    QString id;
    QString title;
    QString watchUrl;
};

// The tile asks for this many videos, then offers another page.
inline constexpr int youtubeVideoPageSize = 25;

// Leave a refused web page alone. Resolve a YouTube page again when its media address dies.
enum class YouTubeRetry {
    Leave,
    Resolve
};

inline QString youtubeHostOf(const QUrl &url)
{
    return url.host().toLower();
}

inline bool youtubeIsHost(const QString &host)
{
    return host == QLatin1String("youtu.be")
        || host == QLatin1String("youtube.com")
        || host.endsWith(QLatin1String(".youtube.com"))
        || host == QLatin1String("youtube-nocookie.com")
        || host.endsWith(QLatin1String(".youtube-nocookie.com"));
}

inline QString youtubeNormalize(const QString &raw)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty())
        return {};
    const QUrl url = QUrl::fromUserInput(trimmed);
    if (!url.isValid() || !youtubeIsHost(youtubeHostOf(url)))
        return {};
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return {};

    QString path = url.path();
    if (path.endsWith(QLatin1Char('/')) && path.size() > 1)
        path.chop(1);
    const QString lower = path.toLower();
    if (lower.contains(QLatin1String("/playlist"))
            || lower.contains(QLatin1String("/results"))
            || lower.contains(QLatin1String("/feed"))
            || lower.contains(QLatin1String("/shorts"))
            || lower.contains(QLatin1String("/streams")))
        return {};

    const auto isTab = [](const QString &tab) {
        return tab.compare(QLatin1String("live"), Qt::CaseInsensitive) == 0
            || tab.compare(QLatin1String("videos"), Qt::CaseInsensitive) == 0;
    };

    const QString host = youtubeHostOf(url);
    const QUrlQuery query(url);
    bool ok = false;
    if (host == QLatin1String("youtu.be")) {
        const QString id = path.mid(1);
        ok = !id.isEmpty() && !id.contains(QLatin1Char('/'));
    } else if (lower == QLatin1String("/watch")) {
        ok = !query.queryItemValue(QStringLiteral("v")).trimmed().isEmpty();
    } else if (lower.startsWith(QLatin1String("/live/")) || lower.startsWith(QLatin1String("/embed/"))) {
        const QString id = path.section(QLatin1Char('/'), 2, 2);
        ok = !id.isEmpty() && !id.contains(QLatin1Char('/'));
    } else if (lower.startsWith(QLatin1String("/channel/"))) {
        const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        ok = parts.size() == 3 && parts.at(0) == QLatin1String("channel") && isTab(parts.at(2))
            && !parts.at(1).isEmpty();
        if (ok)
            path = QStringLiteral("/channel/") + parts.at(1) + QLatin1Char('/') + parts.at(2).toLower();
    } else if (path.startsWith(QLatin1String("/@"))) {
        const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        ok = parts.size() == 2 && parts.at(0).startsWith(QLatin1String("@")) && parts.at(0).size() > 1
            && isTab(parts.at(1));
        if (ok)
            path = QLatin1Char('/') + parts.at(0) + QLatin1Char('/') + parts.at(1).toLower();
    }
    if (!ok)
        return {};

    QUrl out;
    out.setScheme(QStringLiteral("https"));
    out.setHost(host == QLatin1String("youtu.be") ? host : QStringLiteral("www.youtube.com"));
    out.setPath(path);
    if (lower == QLatin1String("/watch")) {
        QUrlQuery watchQuery;
        watchQuery.addQueryItem(QStringLiteral("v"), query.queryItemValue(QStringLiteral("v")).trimmed());
        out.setQuery(watchQuery);
    }
    // PrettyDecoded leaves @ as %40. The live address is stored with the @ intact.
    return out.toString().replace(QLatin1String("%40"), QLatin1String("@"));
}

inline bool youtubeIsPage(const QString &raw)
{
    return !youtubeNormalize(raw).isEmpty();
}

// A channel's Videos tab. A live link is a single picture and is not one of these.
inline bool youtubeIsVideoSection(const QString &raw)
{
    const QString kept = youtubeNormalize(raw);
    return kept.endsWith(QLatin1String("/videos"));
}

inline bool youtubeVideoIdOk(const QString &id)
{
    if (id.size() < 6)
        return false;
    for (const QChar ch : id) {
        const ushort u = ch.unicode();
        const bool ok = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')
            || (u >= '0' && u <= '9') || ch == QLatin1Char('_') || ch == QLatin1Char('-');
        if (!ok)
            return false;
    }
    return true;
}

// Lines from yt-dlp --print "%(id)s\t%(title)s". Titles are kept. Media addresses are not.
inline QVector<YouTubeListedVideo> youtubeParseVideoList(const QString &output)
{
    QVector<YouTubeListedVideo> list;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const int tab = line.indexOf(QLatin1Char('\t'));
        if (tab <= 0)
            continue;
        const QString id = line.left(tab).trimmed();
        if (!youtubeVideoIdOk(id))
            continue;
        QString title = line.mid(tab + 1).trimmed();
        if (title.isEmpty())
            title = id;
        YouTubeListedVideo video;
        video.id = id;
        video.title = title;
        video.watchUrl = QStringLiteral("https://www.youtube.com/watch?v=") + id;
        list.append(video);
    }
    return list;
}

inline bool youtubeVideoPageContinues(int count)
{
    return count >= youtubeVideoPageSize;
}

// Low, Med, and High aim at these heights. The closest real picture is used.
// A tie between two heights keeps the shorter one.
inline int youtubeQualityTarget(int height)
{
    if (height > 0 && height <= 360)
        return 360;
    if (height >= 720)
        return 720;
    return 480;
}

// mpv is told these format ids, as ytdl-raw-options=format=397+249.
// A picture that already includes sound is just the picture id.
inline QString youtubeStreamSpec(const QString &videoId, const QString &audioId)
{
    if (videoId.isEmpty() || videoId.contains(QLatin1Char(',')) || videoId.contains(QLatin1Char('+')))
        return {};
    if (audioId.isEmpty())
        return videoId;
    if (audioId.contains(QLatin1Char(',')) || audioId.contains(QLatin1Char('+')))
        return videoId;
    return videoId + QLatin1Char('+') + audioId;
}

// Commas separate raw options. The format pair itself has none.
inline QString youtubeMpvRawOptions(const QString &spec)
{
    QString raw = QStringLiteral("ignore-config=,no-playlist=");
    if (!spec.isEmpty())
        raw += QStringLiteral(",format=") + spec;
    return raw;
}

// A copy in ~/.local/bin is the user's program and wins.
// The copy install.sh stores is next. The package on PATH is often too old
// to read a current YouTube page, so it is only the fallback.
inline QString youtubeYtdlProgram(const QString &userCopy, bool userCopyExists,
                                  const QString &installedCopy, bool installedCopyExists,
                                  const QString &onPath)
{
    if (userCopyExists && !userCopy.isEmpty())
        return userCopy;
    if (installedCopyExists && !installedCopy.isEmpty())
        return installedCopy;
    return onPath;
}

inline QString youtubeYtdlProgramPath()
{
    const QString home = QDir::homePath() + QStringLiteral("/.local/bin/yt-dlp");
    const QString share = QDir::homePath() + QStringLiteral("/.local/share/kvision/yt-dlp");
    return youtubeYtdlProgram(home, QFileInfo::exists(home),
                              share, QFileInfo::exists(share),
                              QStandardPaths::findExecutable(QStringLiteral("yt-dlp")));
}

// One row from yt-dlp's format list. The address is a picture, a sound, or both.
struct YouTubeListedFormat {
    QString id;
    int height = 0;
    int fps = 0;
    int abr = 0;
    int kbps = 0;
    QString vcodec;
    QString acodec;
    QString protocol;
    QString url;
};

// One picture row for the Formats button. The signed address is not copied here.
struct YouTubeVideoChoice {
    QString id;
    int height = 0;
    int fps = 0;
    int kbps = 0;
    QString codec;
    QString button;
    QString label;
};

// The picture to open, and a sound address when that picture file has none.
struct YouTubePicture {
    QString videoUrl;
    QString audioUrl;
    QString videoId;
    QString audioId;
    int height = 0;
};

inline bool youtubeHasVideo(const QString &codec)
{
    const QString name = codec.toLower();
    return !name.isEmpty()
        && name != QLatin1String("none")
        && name != QLatin1String("images");
}

inline bool youtubeHasAudio(const QString &codec)
{
    const QString name = codec.toLower();
    return !name.isEmpty() && name != QLatin1String("none");
}

// A live HLS list names the picture and leaves the sound codec empty.
// That row is still a sound. A picture row says acodec "none".
inline bool youtubeIsAudioOnly(const QString &vcodec, const QString &acodec)
{
    if (youtubeHasVideo(vcodec))
        return false;
    if (youtubeHasAudio(acodec))
        return true;
    const QString video = vcodec.toLower();
    return video.isEmpty() || video == QLatin1String("none");
}

inline int youtubeJsonInt(const QJsonValue &value)
{
    if (value.isDouble())
        return qRound(value.toDouble());
    if (value.isString()) {
        bool ok = false;
        const double number = value.toString().toDouble(&ok);
        return ok ? qRound(number) : 0;
    }
    return 0;
}

// formats[] from yt-dlp -J. Storyboards and rows without an address are skipped.
inline QVector<YouTubeListedFormat> youtubeFormatsFromJson(const QByteArray &json)
{
    QVector<YouTubeListedFormat> list;
    const int start = json.indexOf('{');
    if (start < 0)
        return list;
    const QJsonDocument doc = QJsonDocument::fromJson(json.mid(start));
    const QJsonArray formats = doc.object().value(QStringLiteral("formats")).toArray();
    for (const QJsonValue &item : formats) {
        const QJsonObject row = item.toObject();
        const QString id = row.value(QStringLiteral("format_id")).toString();
        const QString url = row.value(QStringLiteral("url")).toString();
        if (id.startsWith(QLatin1String("sb")) || !url.startsWith(QLatin1String("http"), Qt::CaseInsensitive))
            continue;
        YouTubeListedFormat format;
        format.id = id;
        format.height = youtubeJsonInt(row.value(QStringLiteral("height")));
        format.fps = youtubeJsonInt(row.value(QStringLiteral("fps")));
        format.abr = youtubeJsonInt(row.value(QStringLiteral("abr")));
        format.kbps = youtubeJsonInt(row.value(QStringLiteral("tbr")));
        if (format.kbps <= 0)
            format.kbps = youtubeJsonInt(row.value(QStringLiteral("vbr")));
        format.vcodec = row.value(QStringLiteral("vcodec")).toString();
        format.acodec = row.value(QStringLiteral("acodec")).toString();
        format.protocol = row.value(QStringLiteral("protocol")).toString();
        format.url = url;
        if (!youtubeHasVideo(format.vcodec) && !youtubeIsAudioOnly(format.vcodec, format.acodec))
            continue;
        list.append(format);
    }
    return list;
}

inline QString youtubeCodecName(const QString &vcodec)
{
    const QString name = vcodec.toLower();
    if (name.startsWith(QLatin1String("av01")) || name.startsWith(QLatin1String("av1")))
        return QStringLiteral("AV1");
    if (name.startsWith(QLatin1String("vp9")) || name.startsWith(QLatin1String("vp09")))
        return QStringLiteral("VP9");
    if (name.startsWith(QLatin1String("avc")) || name.startsWith(QLatin1String("h264")))
        return QStringLiteral("AVC");
    const int dot = name.indexOf(QLatin1Char('.'));
    QString head = dot > 0 ? name.left(dot) : name;
    if (head.size() > 6)
        head = head.left(6);
    return head.toUpper();
}

inline QString youtubeBitrateText(int kbps)
{
    if (kbps <= 0)
        return {};
    if (kbps >= 1000) {
        const int tenths = (kbps + 50) / 100;
        return QString::number(tenths / 10) + QLatin1Char('.') + QString::number(tenths % 10) + QLatin1Char('M');
    }
    return QString::number(kbps) + QLatin1Char('k');
}

inline QString youtubeFormatButton(int height, int fps, const QString &codec)
{
    QString text = QString::number(height) + QLatin1Char('p');
    if (fps >= 50)
        text += QString::number(fps);
    if (!codec.isEmpty())
        text += QLatin1Char(' ') + codec;
    return text;
}

inline QString youtubeFormatLabel(int height, int fps, const QString &codec, int kbps)
{
    QString text = youtubeFormatButton(height, fps, codec);
    const QString rate = youtubeBitrateText(kbps);
    if (!rate.isEmpty())
        text += QLatin1Char(' ') + rate;
    return text;
}

inline bool youtubeIsManifest(const QString &protocol)
{
    return protocol.contains(QLatin1String("m3u8"), Qt::CaseInsensitive);
}

// Pictures the Formats button can offer. A manifest row is left out when the
// same page also has a direct picture, so the list is not doubled.
inline QVector<YouTubeVideoChoice> youtubeVideoChoices(const QVector<YouTubeListedFormat> &formats)
{
    bool anyDirect = false;
    for (const YouTubeListedFormat &format : formats) {
        if (youtubeHasVideo(format.vcodec) && format.height > 0 && !format.url.isEmpty()
                && !youtubeIsManifest(format.protocol))
            anyDirect = true;
    }
    QVector<YouTubeVideoChoice> list;
    for (const YouTubeListedFormat &format : formats) {
        if (!youtubeHasVideo(format.vcodec) || format.height <= 0 || format.url.isEmpty() || format.id.isEmpty())
            continue;
        if (anyDirect && youtubeIsManifest(format.protocol))
            continue;
        bool seen = false;
        for (const YouTubeVideoChoice &have : list) {
            if (have.id == format.id) {
                seen = true;
                break;
            }
        }
        if (seen)
            continue;
        YouTubeVideoChoice choice;
        choice.id = format.id;
        choice.height = format.height;
        choice.fps = format.fps;
        choice.kbps = format.kbps;
        choice.codec = youtubeCodecName(format.vcodec);
        choice.button = youtubeFormatButton(choice.height, choice.fps, choice.codec);
        choice.label = youtubeFormatLabel(choice.height, choice.fps, choice.codec, choice.kbps);
        list.append(choice);
    }
    std::sort(list.begin(), list.end(), [](const YouTubeVideoChoice &a, const YouTubeVideoChoice &b) {
        if (a.height != b.height)
            return a.height > b.height;
        if (a.fps != b.fps)
            return a.fps > b.fps;
        if (a.kbps != b.kbps)
            return a.kbps > b.kbps;
        return a.id < b.id;
    });
    return list;
}

inline void youtubeAttachSound(YouTubePicture &picked, const QVector<YouTubeListedFormat> &formats)
{
    if (picked.videoId.isEmpty() || !picked.audioId.isEmpty())
        return;
    const YouTubeListedFormat *sound = nullptr;
    const YouTubeListedFormat *opus249 = nullptr;
    for (const YouTubeListedFormat &format : formats) {
        if (!youtubeIsAudioOnly(format.vcodec, format.acodec) || format.url.isEmpty())
            continue;
        if (format.id == QLatin1String("249"))
            opus249 = &format;
        if (!sound || format.abr >= sound->abr)
            sound = &format;
    }
    const YouTubeListedFormat *chosen = opus249 ? opus249 : sound;
    if (!chosen)
        return;
    picked.audioUrl = chosen->url;
    picked.audioId = chosen->id;
}

// The picture with this format id, plus format 249 when that picture has no sound.
inline YouTubePicture youtubePictureById(const QVector<YouTubeListedFormat> &formats, const QString &videoId)
{
    YouTubePicture picked;
    if (videoId.isEmpty())
        return picked;
    for (const YouTubeListedFormat &format : formats) {
        if (format.id != videoId || !youtubeHasVideo(format.vcodec) || format.url.isEmpty())
            continue;
        picked.videoUrl = format.url;
        picked.videoId = format.id;
        picked.height = format.height;
        if (!youtubeHasAudio(format.acodec))
            youtubeAttachSound(picked, formats);
        return picked;
    }
    return picked;
}

// Closest picture to the requested height. yt-dlp lists the weaker picture first,
// so the later row at that same height is the one kept. A picture with no sound
// takes format 249 when that sound is offered. Otherwise the strongest sound,
// and a live list whose sound rows have no bitrate keeps the later one.
inline YouTubePicture youtubePickPicture(const QVector<YouTubeListedFormat> &formats, int requestedHeight)
{
    const int target = youtubeQualityTarget(requestedHeight);
    const YouTubeListedFormat *picture = nullptr;
    for (const YouTubeListedFormat &format : formats) {
        if (!youtubeHasVideo(format.vcodec) || format.height <= 0 || format.url.isEmpty())
            continue;
        if (!picture) {
            picture = &format;
            continue;
        }
        const int next = qAbs(format.height - target);
        const int have = qAbs(picture->height - target);
        if (next < have || (next == have && format.height < picture->height) || (next == have && format.height == picture->height))
            picture = &format;
    }
    YouTubePicture picked;
    if (!picture)
        return picked;
    picked.videoUrl = picture->url;
    picked.videoId = picture->id;
    picked.height = picture->height;
    if (!youtubeHasAudio(picture->acodec))
        youtubeAttachSound(picked, formats);
    return picked;
}

// The first media address yt-dlp prints. Warnings and later lines are ignored.
inline QString youtubeMediaLine(const QString &output)
{
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString text = line.trimmed();
        if (text.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
                || text.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))
            return text;
    }
    return {};
}

inline QString youtubeErrorLine(const QString &output)
{
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString text = line.trimmed();
        if (text.isEmpty() || text.startsWith(QLatin1String("WARNING"), Qt::CaseInsensitive))
            continue;
        if (text.contains(QLatin1String("http://"), Qt::CaseInsensitive)
                || text.contains(QLatin1String("https://"), Qt::CaseInsensitive))
            continue;
        return text.left(180);
    }
    return QStringLiteral("yt-dlp could not find a picture.");
}

inline YouTubeRetry youtubeRetry(const QString &pageUrl, bool mediaInvalid, bool quiet)
{
    if (!youtubeIsPage(pageUrl))
        return YouTubeRetry::Leave;
    if (mediaInvalid || quiet)
        return YouTubeRetry::Resolve;
    return YouTubeRetry::Leave;
}

// A refused ordinary web address is not opened again. A YouTube page is.
inline bool youtubeOrdinaryHttpsStaysStopped(const QString &pageUrl, bool mediaInvalid)
{
    if (!mediaInvalid || youtubeIsPage(pageUrl))
        return false;
    const QString text = pageUrl.trimmed().toLower();
    return text.startsWith(QLatin1String("http://")) || text.startsWith(QLatin1String("https://"));
}

// The English NTD playlist. The picture address inside it is not stable.
inline QString youtubeNtdMaster()
{
    return QStringLiteral(
        "https://amg17596-amg17596c1-ntdtv-worldwide-3276.playouts.now.amagi.tv/playlist/amg17596-newtangdynastytelevision-ntdtv-ntdtvworldwide/playlist.m3u8");
}

// The antenna feed. The address stays put. The 2 Mbit/s cap lands on 480p.
inline QString youtubeOanMaster()
{
    return QStringLiteral("https://oan-lg.amagi.tv/playlist.m3u8");
}

// The other OAN feed. It publishes one 720p picture, so that picture plays.
inline QString youtubeOanKlowd()
{
    return QStringLiteral("https://a-cdn.klowdtv.com/live1/oan_720p/playlist.m3u8");
}

// Highest rate the player may open for that playlist. The 848x480 picture peaks
// near 1.7 Mbit/s. The next picture is 720p near 3.3 Mbit/s.
inline int youtubeDirectBitrate()
{
    return 2000000;
}

// The station's live feed. It returns a new playlist each time it is read.
// That playlist is not stable and is not what the list stores.
inline QString youtubeRavFeed()
{
    return QStringLiteral("https://api.americasvoice.news/public/live/feed");
}

inline QString youtubeTrimDirect(const QString &raw)
{
    QString text = raw.trimmed();
    if (text.endsWith(QLatin1Char('/')))
        text.chop(1);
    return text;
}

inline bool youtubeIsNewsFeed(const QString &raw)
{
    return youtubeTrimDirect(raw).compare(youtubeRavFeed(), Qt::CaseInsensitive) == 0;
}

inline bool youtubeIsDirectStream(const QString &raw)
{
    const QString text = youtubeTrimDirect(raw);
    return text == youtubeNtdMaster()
        || text == youtubeOanMaster()
        || text == youtubeOanKlowd()
        || youtubeIsNewsFeed(text);
}

// The playlist from a live-feed reply, or empty when the reply is not one.
// The query is kept. It is the token the feed just minted. Callers do not log it.
inline QString youtubeNewsPlaylist(const QByteArray &body)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject())
        return {};
    const QString urlText = doc.object().value(QStringLiteral("url")).toString().trimmed();
    const QUrl url(urlText);
    if (!url.isValid() || url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) != 0)
        return {};
    if (!url.userName().isEmpty() || !url.password().isEmpty())
        return {};
    if (url.host().compare(QLatin1String("api.p1.media"), Qt::CaseInsensitive) != 0)
        return {};
    if (!url.path().endsWith(QLatin1String("/livefeed/main-stream.m3u8"), Qt::CaseInsensitive))
        return {};
    if (url.hasFragment())
        return {};
    const QUrlQuery query(url);
    if (query.queryItemValue(QStringLiteral("token")).isEmpty())
        return {};
    if (query.queryItemValue(QStringLiteral("device_type_slug")).isEmpty())
        return {};
    return url.toString(QUrl::FullyEncoded);
}

// How long to wait before reading the feed again. ttl is a unix expiry.
// A missing or absurd expiry waits 45 minutes, inside the hour these playlists last.
inline int youtubeNewsRenewAfterMs(const QByteArray &body, qint64 nowSec)
{
    const int fallbackMs = 45 * 60 * 1000;
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject())
        return fallbackMs;
    const QJsonValue ttl = doc.object().value(QStringLiteral("ttl"));
    if (!ttl.isDouble() && !ttl.isString())
        return fallbackMs;
    bool ok = false;
    const qint64 expiry = ttl.isDouble() ? static_cast<qint64>(ttl.toDouble()) : ttl.toString().toLongLong(&ok);
    if (ttl.isString() && !ok)
        return fallbackMs;
    const qint64 remain = expiry - nowSec;
    if (remain < 120 || remain > 3 * 60 * 60)
        return fallbackMs;
    const qint64 renew = remain - 90;
    if (renew < 60)
        return 60 * 1000;
    return static_cast<int>(renew * 1000);
}

inline QVector<YouTubeChannel> youtubeBuiltins()
{
    const struct Row {
        const char *id;
        const char *name;
        const char *url;
    } rows[] = {
        {"nbc", "NBC News NOW", "https://www.youtube.com/@NBCNews/live"},
        {"abc", "ABC News Live", "https://www.youtube.com/@ABCNews/live"},
        {"cbs", "CBS News 24/7", "https://www.youtube.com/@CBSNews/live"},
        {"sky", "Sky News", "https://www.youtube.com/@SkyNews/live"},
        {"aljazeera", "Al Jazeera English", "https://www.youtube.com/@AlJazeeraEnglish/live"},
        {"dw", "DW News", "https://www.youtube.com/@DWNews/live"},
        {"france24", "France 24 English", "https://www.youtube.com/@France24_en/live"},
    };
    QVector<YouTubeChannel> list;
    for (const Row &row : rows) {
        YouTubeChannel channel;
        channel.id = QString::fromLatin1(row.id);
        channel.name = QString::fromUtf8(row.name);
        channel.group = QStringLiteral("News");
        channel.url = QString::fromLatin1(row.url);
        channel.enabled = true;
        channel.builtin = true;
        list.append(channel);
    }
    YouTubeChannel ntd;
    ntd.id = QStringLiteral("ntd");
    ntd.name = QStringLiteral("NTD");
    ntd.group = QStringLiteral("News");
    ntd.url = youtubeNtdMaster();
    ntd.enabled = true;
    ntd.builtin = true;
    list.append(ntd);
    YouTubeChannel rav;
    rav.id = QStringLiteral("rav");
    rav.name = QStringLiteral("Real America's Voice");
    rav.group = QStringLiteral("News");
    rav.url = youtubeRavFeed();
    rav.enabled = true;
    rav.builtin = true;
    list.append(rav);
    YouTubeChannel oan;
    oan.id = QStringLiteral("oan");
    oan.name = QStringLiteral("OAN Amagi");
    oan.group = QStringLiteral("News");
    oan.url = youtubeOanMaster();
    oan.enabled = true;
    oan.builtin = true;
    list.append(oan);
    YouTubeChannel klowd;
    klowd.id = QStringLiteral("oan-klowd");
    klowd.name = QStringLiteral("OAN Klowd");
    klowd.group = QStringLiteral("News");
    klowd.url = youtubeOanKlowd();
    klowd.enabled = true;
    klowd.builtin = true;
    list.append(klowd);
    return list;
}

inline QStringList youtubeFixedGroups()
{
    return {QStringLiteral("News"), QStringLiteral("Classic TV"), QStringLiteral("Movies")};
}

inline int youtubeIndexOf(const QVector<YouTubeChannel> &list, const QString &id)
{
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).id == id)
            return i;
    }
    return -1;
}

inline QVector<YouTubeChannel> youtubeApplySaved(const QByteArray &json)
{
    QVector<YouTubeChannel> list = youtubeBuiltins();
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray())
        return list;
    const QJsonArray saved = doc.array();
    for (const QJsonValue &value : saved) {
        if (!value.isObject())
            continue;
        const QJsonObject obj = value.toObject();
        const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
        if (id.isEmpty())
            continue;
        const int at = youtubeIndexOf(list, id);
        if (at >= 0) {
            if (obj.contains(QStringLiteral("enabled")))
                list[at].enabled = obj.value(QStringLiteral("enabled")).toBool();
            continue;
        }
        if (obj.value(QStringLiteral("builtin")).toBool(false))
            continue;
        const QString url = youtubeNormalize(obj.value(QStringLiteral("url")).toString());
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        const QString group = obj.value(QStringLiteral("group")).toString().trimmed();
        if (url.isEmpty() || name.isEmpty() || group.isEmpty())
            continue;
        YouTubeChannel channel;
        channel.id = id;
        channel.name = name;
        channel.group = group;
        channel.url = url;
        channel.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
        channel.builtin = false;
        list.append(channel);
    }
    return list;
}

inline QByteArray youtubeSaveJson(const QVector<YouTubeChannel> &list)
{
    QJsonArray saved;
    for (const YouTubeChannel &channel : list) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), channel.id);
        obj.insert(QStringLiteral("enabled"), channel.enabled);
        if (!channel.builtin) {
            obj.insert(QStringLiteral("name"), channel.name);
            obj.insert(QStringLiteral("group"), channel.group);
            obj.insert(QStringLiteral("url"), channel.url);
            obj.insert(QStringLiteral("builtin"), false);
        }
        saved.append(obj);
    }
    return QJsonDocument(saved).toJson(QJsonDocument::Compact);
}

inline QStringList youtubeGroups(const QVector<YouTubeChannel> &list)
{
    QStringList groups = youtubeFixedGroups();
    for (const YouTubeChannel &channel : list) {
        if (!channel.group.isEmpty() && !groups.contains(channel.group))
            groups.append(channel.group);
    }
    return groups;
}

// OAN is one row. Its two feeds open underneath it.
inline QString youtubeMenuFolder(const YouTubeChannel &channel)
{
    if (channel.id == QLatin1String("oan") || channel.id == QLatin1String("oan-klowd"))
        return QStringLiteral("OAN");
    return {};
}

inline QString youtubeMenuChoice(const YouTubeChannel &channel)
{
    if (channel.id == QLatin1String("oan"))
        return QStringLiteral("Amagi");
    if (channel.id == QLatin1String("oan-klowd"))
        return QStringLiteral("Klowd");
    return channel.name;
}

inline QVector<YouTubeChannel> youtubeMenu(const QVector<YouTubeChannel> &list)
{
    QVector<YouTubeChannel> menu;
    for (const YouTubeChannel &channel : list) {
        if (channel.enabled)
            menu.append(channel);
    }
    return menu;
}

inline bool youtubeSetEnabled(QVector<YouTubeChannel> &list, const QString &id, bool enabled)
{
    const int at = youtubeIndexOf(list, id);
    if (at < 0 || list.at(at).enabled == enabled)
        return false;
    list[at].enabled = enabled;
    return true;
}

inline bool youtubeRemove(QVector<YouTubeChannel> &list, const QString &id)
{
    const int at = youtubeIndexOf(list, id);
    if (at < 0 || list.at(at).builtin)
        return false;
    list.removeAt(at);
    return true;
}

// Empty on success. Otherwise the sentence to show.
inline QString youtubeAdd(QVector<YouTubeChannel> &list, const QString &name, const QString &group,
                          const QString &url, const QString &id)
{
    const QString keptName = name.trimmed();
    const QString keptGroup = group.trimmed();
    const QString keptUrl = youtubeNormalize(url);
    if (keptName.isEmpty())
        return QStringLiteral("Type a name.");
    if (keptGroup.isEmpty())
        return QStringLiteral("Type a group.");
    if (keptUrl.isEmpty())
        return QStringLiteral("That is not a YouTube video, live link, or videos tab.");
    if (id.trimmed().isEmpty())
        return QStringLiteral("That channel could not be saved.");
    for (const YouTubeChannel &channel : list) {
        if (channel.url == keptUrl)
            return QStringLiteral("That channel is already in the list.");
    }
    YouTubeChannel channel;
    channel.id = id.trimmed();
    channel.name = keptName;
    channel.group = keptGroup;
    channel.url = keptUrl;
    channel.enabled = true;
    channel.builtin = false;
    list.append(channel);
    return {};
}

#endif

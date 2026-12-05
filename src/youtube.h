#ifndef YOUTUBE_H
#define YOUTUBE_H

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
    int abr = 0;
    QString vcodec;
    QString acodec;
    QString url;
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
        format.abr = youtubeJsonInt(row.value(QStringLiteral("abr")));
        format.vcodec = row.value(QStringLiteral("vcodec")).toString();
        format.acodec = row.value(QStringLiteral("acodec")).toString();
        format.url = url;
        if (!youtubeHasVideo(format.vcodec) && !youtubeIsAudioOnly(format.vcodec, format.acodec))
            continue;
        list.append(format);
    }
    return list;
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
    if (youtubeHasAudio(picture->acodec))
        return picked;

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
    if (chosen) {
        picked.audioUrl = chosen->url;
        picked.audioId = chosen->id;
    }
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

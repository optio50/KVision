#ifndef PICTURERULES_H
#define PICTURERULES_H

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

// One saved row: when `from` reports a ticked kind, each camera in `to` takes one picture
// for the visit, each camera in `audio` plays its warning sound, and each camera in `flash`
// flashes its light. A later kind on that row does not ask a snapshot camera again until
// the visit is over. Another snapshot camera on the row still gets its own picture.
// The three lists are separate. Keys are "address#channel".
// A kind may name a zone, "Line crossing zone 2". The kind alone means every zone.
struct PictureRule {
    QString from;
    QStringList to;
    QStringList audio;
    QStringList flash;
    QStringList kinds;
};

// A lens on a connection that can take the picture. local is the channel on that device.
// nvrChannel is the recorder channel the lens belongs to (the same number, on a camera that is its own recorder).
struct PictureLens {
    int local = 0;
    int nvrChannel = 0;
    QString name;
};

// One open event connection. The picture is asked for on a connection that is already open.
struct PictureConn {
    QString ip;
    QString recIp;
    bool recorderMode = false;
    int recChannel = 0;
    QString name;
    int httpPort = 80;
    QString user;
    QString pass;
    QVector<PictureLens> lenses;
    QVector<QPair<int, QString>> channelNames;
    QVector<QPair<int, QString>> channelDevices; // recorder channel -> that camera's own address
};

// Where to send a warning sound or a flashing light. The camera's own address, with a login
// already used for that camera.
struct PictureAlarm {
    bool ok = false;
    QString ip;
    int httpPort = 80;
    QString user;
    QString pass;
};

// Where to send the picture request, and the name to put on the caption.
struct PictureShot {
    bool ok = false;
    QString connectionIp;
    int channel = 0;
    QString name;
};

// Where the recording of that picture is stored. An NVR channel is read from the recorder.
// A camera named on its own address is read from that camera.
struct PicturePlayback {
    bool ok = false;
    QString ip;
    int channel = 0;
    QString user;
    QString pass;
};

// One line in logs/asked-pictures.log. The detection log uses it to put this file on the detecting camera's row.
struct AskedPictureNote {
    qint64 secs = 0;
    QString sourceKey;
    QString kind;
    QString path;
    QString name;
};

inline QString pictureHost(const QString &address)
{
    return address.section(QLatin1Char(':'), 0, 0).trimmed();
}

inline QString pictureCameraKey(const QString &recorderIp, int channel)
{
    const QString host = pictureHost(recorderIp);
    if (host.isEmpty() || channel <= 0)
        return QString();
    return host + QLatin1Char('#') + QString::number(channel);
}

// The key written on the detection line for this report. lensNvrChannel is the recorder channel
// from the lens map (0 when the report has no lens entry). It wins over the connection's own channel,
// which is how the log line names a second lens.
inline QString pictureEventKey(const QString &recIp, const QString &connIp, bool recorderMode,
                               int eventChannel, int recChannel, int lensNvrChannel)
{
    if (recIp.isEmpty())
        return QString();
    int ch = ((recIp == connIp || recorderMode) && eventChannel > 0) ? eventChannel : recChannel;
    if (!recorderMode && lensNvrChannel > 0)
        ch = lensNvrChannel;
    if (ch <= 0)
        return QString();
    return pictureCameraKey(recIp, ch);
}

inline bool pictureKeyParts(const QString &key, QString *host, int *channel)
{
    const int at = key.lastIndexOf(QLatin1Char('#'));
    if (at <= 0 || !host || !channel)
        return false;
    const int ch = key.mid(at + 1).toInt();
    const QString h = pictureHost(key.left(at));
    if (h.isEmpty() || ch <= 0)
        return false;
    *host = h;
    *channel = ch;
    return true;
}

// A saved list, or the older single camera string.
inline QStringList pictureRuleList(const QJsonValue &v)
{
    QStringList out;
    if (v.isArray()) {
        for (const QJsonValue &i : v.toArray()) {
            const QString s = i.toString().trimmed();
            if (!s.isEmpty() && !out.contains(s))
                out << s;
        }
    } else if (v.isString()) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty())
            out << s;
    }
    return out;
}

inline QVector<PictureRule> parsePictureRules(const QString &json)
{
    QVector<PictureRule> out;
    const QJsonArray arr = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue &v : arr) {
        if (!v.isObject())
            continue;
        const QJsonObject o = v.toObject();
        PictureRule r;
        r.from = o.value(QLatin1String("from")).toString().trimmed();
        r.to = pictureRuleList(o.value(QLatin1String("to")));
        r.audio = pictureRuleList(o.value(QLatin1String("audio")));
        r.flash = pictureRuleList(o.value(QLatin1String("flash")));
        const QJsonValue kinds = o.value(QLatin1String("kinds"));
        const auto addKind = [&r](const QString &s) {
            if (s.isEmpty() || r.kinds.contains(s))
                return;
            // The old single "Motion" tick meant every motion report. It is both ticks now.
            if (s == QLatin1String("Motion")) {
                if (!r.kinds.contains(QStringLiteral("Smart motion")))
                    r.kinds << QStringLiteral("Smart motion");
                if (!r.kinds.contains(QStringLiteral("Plain motion")))
                    r.kinds << QStringLiteral("Plain motion");
                return;
            }
            r.kinds << s;
        };
        if (kinds.isArray()) {
            for (const QJsonValue &k : kinds.toArray())
                addKind(k.toString().trimmed());
        } else if (kinds.isString()) {
            for (const QString &s : kinds.toString().split(QLatin1Char(',')))
                addKind(s.trimmed());
        }
        if (r.from.isEmpty() || (r.to.isEmpty() && r.audio.isEmpty() && r.flash.isEmpty()))
            continue;
        out.append(r);
    }
    return out;
}

// "Line crossing zone 2". Zone 0 is not a zone.
inline QString pictureRuleZoneKind(const QString &kind, int zone)
{
    if (kind.isEmpty() || zone <= 0)
        return QString();
    return kind + QStringLiteral(" zone ") + QString::number(zone);
}

// The zone number in a detection "where" string, or 0 when the report names none.
inline int pictureRuleZoneNumber(const QString &where)
{
    const QStringList tok = where.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (int i = 0; i + 1 < tok.size(); ++i) {
        if (tok.at(i) != QLatin1String("zone"))
            continue;
        bool ok = false;
        const int zone = tok.at(i + 1).toInt(&ok);
        if (ok && zone > 0)
            return zone;
    }
    return 0;
}

// True when the saved list names at least one zone of this kind.
inline bool pictureRuleHasZoneTick(const QStringList &kinds, const QString &kind)
{
    if (kind.isEmpty())
        return false;
    const QString prefix = kind + QStringLiteral(" zone ");
    for (const QString &saved : kinds) {
        if (!saved.startsWith(prefix))
            continue;
        bool ok = false;
        if (saved.mid(prefix.size()).toInt(&ok) > 0 && ok)
            return true;
    }
    return false;
}

// A ticked zone asks only for that zone, even when the kind itself is also ticked.
// The kind alone, with no zone ticked, matches every zone.
inline bool pictureRuleKindMatches(const QStringList &kinds, const QString &kind, int zone)
{
    if (kind.isEmpty())
        return false;
    if (pictureRuleHasZoneTick(kinds, kind)) {
        const QString zoned = pictureRuleZoneKind(kind, zone);
        return !zoned.isEmpty() && kinds.contains(zoned);
    }
    return kinds.contains(kind);
}

// Cameras named by one of the three lists. A snapshot skips the camera that reported the event.
// The sound and the light do not. Two rows that name the same camera count once.
// zone 0 matches a kind that names no zone. A larger zone also matches "Kind zone N".
inline QStringList pictureRuleCameras(const QVector<PictureRule> &rules, const QString &fromKey, const QString &kind,
                                     const QStringList PictureRule::*field, bool skipSelf, int zone = 0)
{
    QStringList out;
    if (fromKey.isEmpty() || kind.isEmpty())
        return out;
    for (const PictureRule &r : rules) {
        if (r.from != fromKey || !pictureRuleKindMatches(r.kinds, kind, zone))
            continue;
        for (const QString &key : r.*field) {
            if (key.isEmpty() || (skipSelf && key == r.from))
                continue;
            if (!out.contains(key))
                out << key;
        }
    }
    return out;
}

// The cameras to ask for a picture.
inline QStringList pictureRuleTargets(const QVector<PictureRule> &rules, const QString &fromKey, const QString &kind,
                                      int zone = 0)
{
    return pictureRuleCameras(rules, fromKey, kind, &PictureRule::to, true, zone);
}

inline QStringList pictureRuleAudio(const QVector<PictureRule> &rules, const QString &fromKey, const QString &kind,
                                    int zone = 0)
{
    return pictureRuleCameras(rules, fromKey, kind, &PictureRule::audio, false, zone);
}

inline QStringList pictureRuleFlash(const QVector<PictureRule> &rules, const QString &fromKey, const QString &kind,
                                    int zone = 0)
{
    return pictureRuleCameras(rules, fromKey, kind, &PictureRule::flash, false, zone);
}

// The quiet-gap name for a warning sound or a flashing light. The kind alone, when a tick names
// no zone. The zone name when only a zone tick matched, so zone 1 does not use up zone 2's gap.
// A snapshot does not use this. pictureRulePictureGates gives that camera one ask for the whole row.
inline QString pictureRuleQuietKind(const QVector<PictureRule> &rules, const QString &fromKey, const QString &kind,
                                    int zone, const QString &target, const QStringList PictureRule::*field, bool skipSelf)
{
    bool plain = false;
    bool zoned = false;
    const QString zoneKind = pictureRuleZoneKind(kind, zone);
    for (const PictureRule &r : rules) {
        if (r.from != fromKey)
            continue;
        bool names = false;
        for (const QString &key : r.*field) {
            if (key.isEmpty() || (skipSelf && key == r.from) || key != target)
                continue;
            names = true;
            break;
        }
        if (!names)
            continue;
        if (pictureRuleHasZoneTick(r.kinds, kind)) {
            if (!zoneKind.isEmpty() && r.kinds.contains(zoneKind))
                zoned = true;
        } else if (r.kinds.contains(kind)) {
            plain = true;
        }
    }
    if (plain || !zoned)
        return kind;
    return zoneKind;
}

// One picture per snapshot camera on a row, for the visit. Every kind and zone on that row
// shares the gate, so the first match asks and a later event does not. A second snapshot
// camera has its own gate. A different row has its own gate, even when it names the same camera.
// Empty when this event does not ask that camera.
inline QStringList pictureRulePictureGates(const QVector<PictureRule> &rules, const QString &fromKey,
                                           const QString &kind, int zone, const QString &target)
{
    QStringList gates;
    if (fromKey.isEmpty() || kind.isEmpty() || target.isEmpty())
        return gates;
    for (const PictureRule &rule : rules) {
        if (rule.from != fromKey || target == rule.from)
            continue;
        if (!pictureRuleKindMatches(rule.kinds, kind, zone))
            continue;
        if (!rule.to.contains(target))
            continue;
        const QString gate = rule.from + QLatin1Char('\n') + rule.kinds.join(QLatin1Char('\n'))
                + QLatin1Char('\n') + rule.to.join(QLatin1Char('\n'))
                + QLatin1Char('|') + target;
        if (!gates.contains(gate))
            gates << gate;
    }
    return gates;
}

// The first report of a visit asks. A repeat before the quiet gap does not.
inline bool pictureAskDue(qint64 lastMs, qint64 nowMs, qint64 quietMs)
{
    if (lastMs <= 0)
        return true;
    return nowMs - lastMs >= quietMs;
}

// The file kind of a picture asked for by a rule. It is not a detection kind, so it does not
// take the place of a picture that camera saved for its own event.
inline QString pictureAskedKind()
{
    return QStringLiteral("Asked");
}

// The playback address only names a whole second, so the recording opens one second before the event.
// The end is a few seconds later so the device has frames to send.
// The Z on the time is the recorder's local clock, the same clock the recording search uses. It is not UTC.
// The channel is the channel on the device that holds the recording.
inline int pictureRulePlaybackLeadSeconds()
{
    return 1;
}

inline int pictureRulePlaybackSpanSeconds()
{
    return 4;
}

// The first open. Some seconds play at about a minute. Others still answer 400.
inline int pictureRulePlaybackReadySeconds()
{
    return 60;
}

// A clock far ahead does not hold the first open longer than this.
inline int pictureRulePlaybackDelayCapMs()
{
    return 75000;
}

// Asked at 14:32:45, the same channel answered 400 through 90 seconds and played at 120.
// Later opens continue until this age. The live picture is already saved.
inline int pictureRulePlaybackGiveUpSeconds()
{
    return 180;
}

// Gap between those later opens. A 400 comes back at once, so this is not a long hold.
inline int pictureRulePlaybackRetryGapMs()
{
    return 30000;
}

// A bad clock cannot keep opening the same second.
inline int pictureRulePlaybackMaxTries()
{
    return 8;
}

// Milliseconds until the next open. 0 means stop and keep the live picture.
inline int pictureRulePlaybackRetryMs(qint64 eventSecs, qint64 nowMs, int tries)
{
    if (eventSecs <= 0 || tries < 0 || tries >= pictureRulePlaybackMaxTries())
        return 0;
    const qint64 giveUpMs = (eventSecs + pictureRulePlaybackGiveUpSeconds()) * 1000;
    if (nowMs >= giveUpMs)
        return 0;
    const qint64 room = giveUpMs - nowMs;
    return int(qMin(room, qint64(pictureRulePlaybackRetryGapMs())));
}

// leadSeconds is how far before the event the recording opens. Zero opens on the event second.
inline QString pictureRulePlaybackPath(int channel, const QDateTime &eventTime, int leadSeconds)
{
    if (channel <= 0 || !eventTime.isValid())
        return {};
    const QDateTime start = eventTime.toLocalTime().addSecs(-qMax(0, leadSeconds));
    const QDateTime end = start.addSecs(pictureRulePlaybackSpanSeconds());
    const QString form = QStringLiteral("yyyyMMdd'T'HHmmss'Z'");
    return QStringLiteral("/Streaming/tracks/%1?starttime=%2&endtime=%3")
            .arg(channel * 100 + 1)
            .arg(start.toString(form), end.toString(form));
}

inline QString pictureRulePlaybackPath(int channel, const QDateTime &eventTime)
{
    return pictureRulePlaybackPath(channel, eventTime, pictureRulePlaybackLeadSeconds());
}

// The recording read was already asked. Opening the wall closes the event stream, and the read still
// finishes from the login and the picture name it already has. A read that never got those stays put.
inline bool pictureRulePlaybackMayOpen(bool connectionOpen, bool havePlaybackLogin, bool havePictureAddress)
{
    if (connectionOpen)
        return true;
    return havePlaybackLogin && havePictureAddress;
}

// Milliseconds to wait before opening that range. A clock far ahead waits at most the cap.
inline int pictureRulePlaybackDelayMs(qint64 eventSecs, qint64 nowMs)
{
    if (eventSecs <= 0)
        return 0;
    const qint64 readyMs = (eventSecs + pictureRulePlaybackReadySeconds()) * 1000;
    if (nowMs >= readyMs)
        return 0;
    const qint64 wait = readyMs - nowMs;
    return int(qMin(wait, qint64(pictureRulePlaybackDelayCapMs())));
}

// Frames kept from that opening, in milliseconds after the first frame.
// The opening is one second before the event, so the first kept frame is that full second.
// The later frames step toward the event.
inline QVector<int> pictureRuleKeptFrameMs()
{
    return {0, 300, 600, 900};
}

// A named event keeps that spread. An event that stays Other opens on its own second and keeps one frame.
inline int pictureRulePlaybackLeadSecondsFor(bool namedEvent)
{
    return namedEvent ? pictureRulePlaybackLeadSeconds() : 0;
}

inline QVector<int> pictureRuleKeptFrameMsFor(bool namedEvent)
{
    if (namedEvent)
        return pictureRuleKeptFrameMs();
    return {0};
}

// The recording behind a picture-rule snapshot. A key that names a recorder is that recorder's
// channel, on every recorder. A key that names a camera is that camera. The snapshot itself
// still goes to the camera (resolvePictureShot).
inline PicturePlayback resolvePicturePlayback(const QVector<PictureConn> &conns, const QString &key)
{
    QString host;
    int channel = 0;
    if (!pictureKeyParts(key, &host, &channel))
        return {};
    auto filled = [](const PictureConn &c, const QString &ip, int ch) {
        PicturePlayback p;
        p.ok = !ip.isEmpty() && ch > 0 && !c.user.isEmpty();
        p.ip = pictureHost(ip);
        p.channel = ch;
        p.user = c.user;
        p.pass = c.pass;
        return p;
    };
    for (const PictureConn &c : conns) {
        if (c.recorderMode && pictureHost(c.ip) == host)
            return filled(c, c.ip, channel);
    }
    // The recorder connection is not open. The camera that sits on this channel still names it.
    for (const PictureConn &c : conns) {
        if (c.recorderMode || pictureHost(c.recIp) != host || pictureHost(c.ip) == host)
            continue;
        bool mine = c.recChannel == channel;
        for (const PictureLens &lens : c.lenses) {
            if (lens.nvrChannel == channel)
                mine = true;
        }
        if (!mine)
            continue;
        return filled(c, host, channel);
    }
    for (const PictureConn &c : conns) {
        if (c.recorderMode || pictureHost(c.ip) != host)
            continue;
        int local = channel;
        if (!c.lenses.isEmpty()) {
            local = 0;
            for (const PictureLens &lens : c.lenses) {
                if (lens.local == channel || lens.nvrChannel == channel) {
                    local = lens.local > 0 ? lens.local : channel;
                    break;
                }
            }
            if (local <= 0)
                continue;
        }
        return filled(c, c.ip, local);
    }
    return {};
}

// Prefer the camera's own connection. A recorder connection is not a substitute: the snapshot
// stays on the camera that was asked. A key with no open camera connection is not a shot.
inline PictureShot resolvePictureShot(const QVector<PictureConn> &conns, const QString &key)
{
    QString host;
    int ch = 0;
    if (!pictureKeyParts(key, &host, &ch))
        return PictureShot();
    for (const PictureConn &c : conns) {
        const QString ip = pictureHost(c.ip);
        const QString rec = pictureHost(c.recIp);
        if (c.recorderMode)
            continue;
        if (rec != host && ip != host)
            continue;
        if (!c.lenses.isEmpty()) {
            for (const PictureLens &lens : c.lenses) {
                const int want = (rec == ip) ? lens.local : lens.nvrChannel;
                if (want != ch)
                    continue;
                PictureShot s;
                s.ok = true;
                s.connectionIp = c.ip;
                s.channel = lens.local > 0 ? lens.local : 1;
                s.name = lens.name.isEmpty() ? c.name : lens.name;
                return s;
            }
            continue;
        }
        if (rec == host && c.recChannel == ch) {
            PictureShot s;
            s.ok = true;
            s.connectionIp = c.ip;
            s.channel = (rec == ip) ? ch : 1;
            s.name = c.name;
            return s;
        }
    }
    return PictureShot();
}

// The camera's own address for a warning sound or a flashing light. A camera on its own uses
// its connection. A recorder channel uses the open connection for that channel when events come
// from the cameras, so the recorder connection does not have to be open. When only the recorder
// connection knows the address, the camera's own login is used if that connection is open.
// Otherwise the recorder's login is used on the camera's address.
inline PictureAlarm resolvePictureAlarm(const QVector<PictureConn> &conns, const QString &key)
{
    QString host;
    int ch = 0;
    if (!pictureKeyParts(key, &host, &ch))
        return PictureAlarm();
    auto filled = [](const PictureConn &c, const QString &ip, int port) {
        PictureAlarm a;
        a.ok = !ip.isEmpty() && !c.user.isEmpty() && !c.pass.isEmpty();
        a.ip = ip;
        a.httpPort = port > 0 ? port : 80;
        a.user = c.user;
        a.pass = c.pass;
        return a;
    };
    auto channelOnCamera = [ch](const PictureConn &c) {
        if (c.recChannel == ch)
            return true;
        for (const PictureLens &lens : c.lenses) {
            if (lens.nvrChannel == ch)
                return true;
        }
        return false;
    };
    for (const PictureConn &c : conns) {
        if (c.recorderMode)
            continue;
        if (pictureHost(c.ip) == host)
            return filled(c, pictureHost(c.ip), c.httpPort);
    }
    // The camera that sits on this recorder channel, listened to on its own address.
    for (const PictureConn &c : conns) {
        if (c.recorderMode || pictureHost(c.recIp) != host || !channelOnCamera(c))
            continue;
        return filled(c, pictureHost(c.ip), c.httpPort);
    }
    for (const PictureConn &c : conns) {
        if (!c.recorderMode || pictureHost(c.ip) != host)
            continue;
        QString device;
        for (const QPair<int, QString> &d : c.channelDevices) {
            if (d.first == ch && !d.second.isEmpty())
                device = pictureHost(d.second);
        }
        if (device.isEmpty())
            return PictureAlarm();
        for (const PictureConn &own : conns) {
            if (!own.recorderMode && pictureHost(own.ip) == device)
                return filled(own, device, own.httpPort);
        }
        return filled(c, device, 80);
    }
    return PictureAlarm();
}

inline QString askedPictureLine(const AskedPictureNote &n)
{
    QString name = n.name;
    name.replace(QLatin1Char('\t'), QLatin1Char(' '));
    name.replace(QLatin1Char('\n'), QLatin1Char(' '));
    name.replace(QLatin1Char('\r'), QLatin1Char(' '));
    return QString::number(n.secs) + QLatin1Char('\t') + n.sourceKey + QLatin1Char('\t')
            + n.kind + QLatin1Char('\t') + n.path + QLatin1Char('\t') + name;
}

inline bool parseAskedPictureLine(const QString &line, AskedPictureNote *out)
{
    if (!out)
        return false;
    const QStringList p = line.split(QLatin1Char('\t'));
    if (p.size() < 5)
        return false;
    bool ok = false;
    const qint64 secs = p.at(0).toLongLong(&ok);
    if (!ok || secs <= 0 || p.at(1).isEmpty() || p.at(2).isEmpty() || p.at(3).isEmpty())
        return false;
    out->secs = secs;
    out->sourceKey = p.at(1);
    out->kind = p.at(2);
    out->path = p.at(3);
    out->name = p.mid(4).join(QStringLiteral(" "));
    return true;
}

inline QString askedPictureIndexKey(const QString &sourceKey, qint64 secs, const QString &kind)
{
    return sourceKey + QLatin1Char('\n') + QString::number(secs) + QLatin1Char('\n') + kind;
}

// True when any list on a row names this recorder-channel key.
inline bool pictureRuleMentions(const QVector<PictureRule> &rules, const QString &key)
{
    if (key.isEmpty())
        return false;
    for (const PictureRule &r : rules) {
        if (r.from == key || r.to.contains(key) || r.audio.contains(key) || r.flash.contains(key))
            return true;
    }
    return false;
}

// One PictureRules.log line. The stamp is the same shape as Detection.log so the 30-day trim applies.
// Tabs keep the five fields apart. Plain motion itself is not a line here; only a rule action is.
inline QString pictureRuleLogLine(const QDateTime &when, const QString &action, const QString &fromKey,
                                  const QString &kind, const QString &targetKey)
{
    auto field = [](QString s) {
        s.replace(QLatin1Char('\t'), QLatin1Char(' '));
        s.replace(QLatin1Char('\n'), QLatin1Char(' '));
        s.replace(QLatin1Char('\r'), QLatin1Char(' '));
        return s;
    };
    return QLocale::c().toString(when, QStringLiteral("dd MMM yyyy HH:mm:ss")) + QLatin1Char('\t')
            + field(action) + QLatin1Char('\t') + field(fromKey) + QLatin1Char('\t')
            + field(kind) + QLatin1Char('\t') + field(targetKey);
}

// Index 1 is the file the second already uses. A later shot in that same second is -2, -3, ...
// before .jpg, so the first file stays.
inline QString indexedPicturePath(const QString &canonical, int index)
{
    if (index <= 1 || !canonical.endsWith(QLatin1String(".jpg")))
        return canonical;
    QString path = canonical;
    path.insert(path.size() - 4, QLatin1Char('-') + QString::number(index));
    return path;
}

#endif

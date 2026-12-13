#ifndef LINKAGE_SWITCH_H
#define LINKAGE_SWITCH_H

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Some cameras keep Flashing Alarm and Audio Alarm behind one switch,
// disturbEnabled on /ISAPI/System/status/disturbParams. True means those
// named outputs are off, so a quick tool for that output does nothing even
// though the trigger command is accepted. A camera that does not answer the
// document does not have the switch.
struct LinkageSwitch
{
    bool present = false;
    bool holdsLight = false;
    bool holdsAudio = false;
};

inline LinkageSwitch linkageSwitchFromDisturb(const QByteArray &body, int httpCode)
{
    LinkageSwitch out;
    if (httpCode != 200)
        return out;
    const QJsonArray list = QJsonDocument::fromJson(body).object().value(QStringLiteral("disturbChannelList")).toArray();
    if (list.isEmpty())
        return out;
    const QJsonObject channel = list.at(0).toObject();
    if (!channel.contains(QStringLiteral("disturbEnabled")))
        return out;
    out.present = true;
    if (!channel.value(QStringLiteral("disturbEnabled")).toBool())
        return out;
    const QJsonArray notes = channel.value(QStringLiteral("disturbNotificationList")).toArray();
    if (notes.isEmpty()) {
        out.holdsLight = true;
        out.holdsAudio = true;
        return out;
    }
    for (const QJsonValue &note : notes) {
        const QString method = note.toObject().value(QStringLiteral("notificationMethod")).toString();
        if (method == QLatin1String("whiteLight"))
            out.holdsLight = true;
        else if (method == QLatin1String("audio"))
            out.holdsAudio = true;
    }
    return out;
}

// One play of a clip the camera names. The siren is 3 seconds. A spoken message is 5.
// Zero means it cannot be timed: a beep, "audio warning", a clip that mixes the siren
// with words, or a blank name. The camera's repeat count is not part of this.
inline int linkageWarningPlaySeconds(const QString &description)
{
    const QString folded = description.trimmed().toLower();
    if (folded.isEmpty() || folded == QLatin1String("beep sound") || folded == QLatin1String("audio warning")
        || folded.contains(QLatin1String("(siren)")))
        return 0;
    return folded == QLatin1String("siren") ? 3 : 5;
}

// The camera writes "Warning,this is...". The menu shows a space after the comma. The id stays.
inline QString linkageWarningLabel(const QString &description)
{
    const QString text = description.trimmed();
    QString out;
    out.reserve(text.size() + 4);
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        out.append(c);
        if (c == QLatin1Char(',') && i + 1 < text.size() && !text.at(i + 1).isSpace())
            out.append(QLatin1Char(' '));
    }
    return out;
}

// The clips a camera publishes for its warning. Alert clips first, then Beep Sound.
// id is the number the one-clip test uses. raw is the camera's own wording, used to
// time one play. name is the menu label. A custom slot is not listed: an empty upload
// has no name here, and this does not invent one. A missing page is an empty list.
inline QVariantList linkageWarningClips(const QByteArray &capBody, int http)
{
    QVariantList out;
    if (http != 200 || capBody.isEmpty())
        return out;
    const QJsonObject cap = QJsonDocument::fromJson(capBody).object().value(QStringLiteral("AudioAlarmCap")).toObject();
    if (cap.isEmpty())
        return out;
    const auto addList = [&](const QString &listKey, const QString &idKey, const QString &descKey) {
        const QJsonArray list = cap.value(listKey).toArray();
        for (const QJsonValue &rowValue : list) {
            const QJsonObject row = rowValue.toObject();
            const int id = row.value(idKey).toInt(0);
            const QString raw = row.value(descKey).toString().trimmed();
            if (id < 1 || raw.isEmpty())
                continue;
            bool seen = false;
            for (const QVariant &have : out) {
                if (have.toMap().value(QStringLiteral("id")).toInt() == id) {
                    seen = true;
                    break;
                }
            }
            if (seen)
                continue;
            out.append(QVariantMap{{QStringLiteral("id"), id},
                                   {QStringLiteral("name"), linkageWarningLabel(raw)},
                                   {QStringLiteral("raw"), raw}});
        }
    };
    addList(QStringLiteral("AlertAudioTypeListCap"), QStringLiteral("alertAudioID"), QStringLiteral("alertAudioDescription"));
    addList(QStringLiteral("audioTypeListCap"), QStringLiteral("audioID"), QStringLiteral("audioDescription"));
    return out;
}

// A spoken warning is 5 seconds. The clip named Siren is 3 seconds. Repeats leave 2 seconds
// between plays, so two spoken plays are 12 seconds. Zero means the clip or the repeat count
// cannot be timed: a beep, a custom clip, a clip that mixes the siren with words, a missing
// page, or a count outside the range the camera publishes.
inline int linkageAlarmSeconds(const QByteArray &audioBody, const QByteArray &capBody, int audioHttp, int capHttp)
{
    if (audioHttp != 200 || capHttp != 200 || audioBody.isEmpty() || capBody.isEmpty())
        return 0;
    const QJsonObject audio = QJsonDocument::fromJson(audioBody).object().value(QStringLiteral("AudioAlarm")).toObject();
    const QJsonObject cap = QJsonDocument::fromJson(capBody).object().value(QStringLiteral("AudioAlarmCap")).toObject();
    if (audio.isEmpty() || cap.isEmpty() || !audio.contains(QStringLiteral("alarmTimes")))
        return 0;
    const QJsonObject timesCap = cap.value(QStringLiteral("alarmTimes")).toObject();
    const int minTimes = timesCap.value(QStringLiteral("@min")).toInt(1);
    const int maxTimes = timesCap.value(QStringLiteral("@max")).toInt(50);
    const int times = audio.value(QStringLiteral("alarmTimes")).toInt(0);
    if (minTimes < 1 || maxTimes < minTimes || times < minTimes || times > maxTimes)
        return 0;
    const QString cls = audio.value(QStringLiteral("audioClass")).toString();
    if (cls == QLatin1String("customAudio"))
        return 0;
    int id = audio.value(QStringLiteral("audioID")).toInt(0);
    QString idKey = QStringLiteral("audioID");
    QString descKey = QStringLiteral("audioDescription");
    QString listKey = QStringLiteral("audioTypeListCap");
    if (cls == QLatin1String("alertAudio")) {
        id = audio.value(QStringLiteral("alertAudioID")).toInt(id);
        idKey = QStringLiteral("alertAudioID");
        descKey = QStringLiteral("alertAudioDescription");
        listKey = QStringLiteral("AlertAudioTypeListCap");
    } else if (cls == QLatin1String("promptAudio")) {
        id = 12;
    }
    if (id < 1)
        return 0;
    QString description;
    const QJsonArray list = cap.value(listKey).toArray();
    for (const QJsonValue &rowValue : list) {
        const QJsonObject row = rowValue.toObject();
        if (row.value(idKey).toInt() != id)
            continue;
        description = row.value(descKey).toString().trimmed();
        break;
    }
    const int onePlay = linkageWarningPlaySeconds(description);
    if (onePlay < 1)
        return 0;
    return onePlay * times + 2 * (times - 1);
}

// The flashing light runs for durationTime seconds on the white-light document.
// The camera allows 1 to 60. Anything else is not a usable wait.
inline int linkageLightSeconds(const QByteArray &body, int httpCode)
{
    if (httpCode != 200)
        return 0;
    const QJsonObject light = QJsonDocument::fromJson(body).object().value(QStringLiteral("WhiteLightAlarm")).toObject();
    if (!light.contains(QStringLiteral("durationTime")))
        return 0;
    const int seconds = light.value(QStringLiteral("durationTime")).toInt(0);
    if (seconds < 1 || seconds > 60)
        return 0;
    return seconds;
}

#endif

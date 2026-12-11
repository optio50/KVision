#ifndef LINKAGE_SWITCH_H
#define LINKAGE_SWITCH_H

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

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
    const QString folded = description.toLower();
    if (description.isEmpty() || folded == QLatin1String("beep sound") || folded == QLatin1String("audio warning")
        || folded.contains(QLatin1String("(siren)")))
        return 0;
    const int onePlay = folded == QLatin1String("siren") ? 3 : 5;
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

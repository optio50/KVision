#ifndef YOLOLIVELIST_H
#define YOLOLIVELIST_H

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

// The Vulkan runner and the two model files. A missing piece leaves the right-click row off.
inline QString yoloLiveShareHome()
{
    return QDir::homePath() + QStringLiteral("/.local/share/kvision/yolo-live");
}

inline bool yoloLiveInstalledAt(const QString &pythonPath, const QString &paramPath, const QString &binPath)
{
    const QFileInfo python(pythonPath);
    const QFileInfo param(paramPath);
    const QFileInfo weights(binPath);
    return python.isExecutable() && param.isFile() && param.size() > 0
        && weights.isFile() && weights.size() > 0;
}

// Oldest camera first. Four at most. A fifth tick drops the first one.
constexpr int kYoloLiveMaxCameras = 4;
struct YoloLiveToggle {
    QStringList cameras;
    bool turnedOn = false;
    QString dropped;
};

// A live box under 0.20 is left off. The control can raise that floor. It cannot lower it.
inline double yoloLiveFloor(double requested)
{
    if (!(requested >= 0.20))
        return 0.20;
    if (requested > 0.90)
        return 0.90;
    return requested;
}

// Each camera keeps its own score. A camera with no entry stays at 0.20.
inline double yoloLiveFloorFor(const QString &json, const QString &key)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject())
        return 0.20;
    const QJsonValue value = doc.object().value(key.trimmed());
    if (value.isUndefined() || value.isNull())
        return 0.20;
    return yoloLiveFloor(value.toDouble(0.20));
}

// The recorder picture id. Channel 13's sub stream is 1302. The main stream is 1301.
inline int yoloLivePictureChannel(int channel, bool mainStream)
{
    if (channel < 1)
        channel = 1;
    return channel * 100 + (mainStream ? 1 : 2);
}

inline QStringList yoloLiveCleanList(const QStringList &current)
{
    QStringList list;
    for (const QString &one : current) {
        const QString key = one.trimmed();
        if (!key.isEmpty() && !list.contains(key))
            list.append(key);
    }
    while (list.size() > kYoloLiveMaxCameras)
        list.removeFirst();
    return list;
}

inline QStringList yoloLiveListFromJson(const QString &json)
{
    QStringList raw;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray())
        return raw;
    const QJsonArray arr = doc.array();
    raw.reserve(arr.size());
    for (const QJsonValue &value : arr)
        raw.append(value.toString());
    return yoloLiveCleanList(raw);
}

inline QString yoloLiveListToJson(const QStringList &list)
{
    QJsonArray arr;
    const QStringList clean = yoloLiveCleanList(list);
    for (const QString &key : clean)
        arr.append(key);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

inline YoloLiveToggle yoloLiveToggle(const QStringList &current, const QString &key)
{
    YoloLiveToggle out;
    QStringList list = yoloLiveCleanList(current);
    const QString want = key.trimmed();
    if (want.isEmpty()) {
        out.cameras = list;
        return out;
    }
    const int at = list.indexOf(want);
    if (at >= 0) {
        list.removeAt(at);
        out.cameras = list;
        return out;
    }
    if (list.size() >= kYoloLiveMaxCameras) {
        out.dropped = list.first();
        list.removeFirst();
    }
    list.append(want);
    out.cameras = list;
    out.turnedOn = true;
    return out;
}

#endif

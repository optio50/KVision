#ifndef DETECTIONSOUND_H
#define DETECTIONSOUND_H

#include <QHash>
#include <QString>

// The shipped sounds. Anything else, including a blank, plays Ping.
inline QString detectionSoundId(const QString &saved)
{
    const QString id = saved.trimmed().toLower();
    if (id == QLatin1String("pop") || id == QLatin1String("ping") || id == QLatin1String("tick")
            || id == QLatin1String("drop") || id == QLatin1String("chime") || id == QLatin1String("delete")
            || id == QLatin1String("bell") || id == QLatin1String("bubble")
            || id == QLatin1String("alarm") || id == QLatin1String("warning")
            || id == QLatin1String("buzzer") || id == QLatin1String("motion")
            || id == QLatin1String("otheralarm"))
        return id;
    return QStringLiteral("ping");
}

// One camera, one wait. Two tiles of that camera share the key, so they share the wait.
inline int detectionSoundGapMs()
{
    return 10000;
}

// The counter is the camera. The detection type is not part of the name.
// When the camera's own address is known, both lenses use it. A recorder connection
// has no single camera address, so the recorder channel is the counter.
inline QString detectionSoundCamera(const QString &cameraIp, const QString &recorderChannel)
{
    const QString ip = cameraIp.trimmed();
    if (!ip.isEmpty())
        return ip;
    return recorderChannel.trimmed();
}

// KVision's own volume for the alert, 0 to 100. The sound files use the full digital level,
// and 22 is the quiet level they were first heard at. Anything outside 0 to 100 returns 22.
// Qt plays this gain before the system mixer, so the same steps apply on PulseAudio, PipeWire, and ALSA.
inline int detectionSoundLevelDefault()
{
    return 22;
}

inline int detectionSoundLevel(int saved)
{
    if (saved < 0 || saved > 100)
        return detectionSoundLevelDefault();
    return saved;
}

inline double detectionSoundGain(int saved)
{
    return detectionSoundLevel(saved) / 100.0;
}

class DetectionSoundClock {
public:
    // True when this camera may play at nowMs. An empty key never plays.
    // A clock that jumps backwards still plays, and the wait starts from that earlier time.
    bool claim(const QString &key, qint64 nowMs)
    {
        if (key.isEmpty())
            return false;
        const qint64 last = m_at.value(key, 0);
        if (last > 0 && nowMs >= last && nowMs - last < detectionSoundGapMs())
            return false;
        m_at.insert(key, nowMs);
        return true;
    }

private:
    QHash<QString, qint64> m_at;
};

#endif

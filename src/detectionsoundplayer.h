#ifndef DETECTIONSOUNDPLAYER_H
#define DETECTIONSOUNDPLAYER_H

#include "detectionsound.h"

#include <QObject>

class QSoundEffect;

// The window process plays the short detection sounds. The background logger does not construct this.
class DetectionSound : public QObject {
    Q_OBJECT
public:
    explicit DetectionSound(QObject *parent = nullptr);

    // True when this camera's wait has passed. Records the time when it has.
    Q_INVOKABLE bool claim(const QString &cameraKey);
    // The name of the counter: the camera's address, or the recorder channel when that address is unknown.
    Q_INVOKABLE QString cameraKey(const QString &cameraIp, const QString &recorderChannel) const;
    // Plays the chosen sound now. A preview uses this and does not call claim.
    Q_INVOKABLE void play(const QString &savedId);
    // 0 is silent and 100 is as loud as the sound file allows. The computer's main volume still applies.
    Q_INVOKABLE void setLevel(int percent);

private:
    DetectionSoundClock m_clock;
    QHash<QString, QSoundEffect *> m_effects;
    QHash<QString, bool> m_loadWarned;
};

#endif

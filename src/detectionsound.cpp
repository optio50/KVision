#include "detectionsoundplayer.h"

#include <QDateTime>
#include <QDebug>
#include <QSoundEffect>
#include <QUrl>

DetectionSound::DetectionSound(QObject *parent)
    : QObject(parent)
{
    const char *ids[] = {"pop", "ping", "tick", "drop", "chime", "delete", "bell", "bubble", "alarm", "warning", "buzzer", "motion", "otheralarm"};
    for (const char *id : ids) {
        auto *effect = new QSoundEffect(this);
        effect->setSource(QUrl(QStringLiteral("qrc:/sounds/detect-") + QLatin1String(id) + QStringLiteral(".wav")));
        effect->setLoopCount(1);
        m_effects.insert(QLatin1String(id), effect);
    }
    setLevel(detectionSoundLevelDefault());
}

bool DetectionSound::claim(const QString &cameraKey)
{
    return m_clock.claim(cameraKey, QDateTime::currentMSecsSinceEpoch());
}

QString DetectionSound::cameraKey(const QString &cameraIp, const QString &recorderChannel) const
{
    return detectionSoundCamera(cameraIp, recorderChannel);
}

void DetectionSound::setLevel(int percent)
{
    const double gain = detectionSoundGain(percent);
    for (QSoundEffect *effect : m_effects)
        effect->setVolume(gain);
}

void DetectionSound::play(const QString &savedId)
{
    const QString id = detectionSoundId(savedId);
    QSoundEffect *effect = m_effects.value(id, nullptr);
    if (!effect)
        return;
    if (effect->status() == QSoundEffect::Error) {
        if (!m_loadWarned.value(id)) {
            m_loadWarned.insert(id, true);
            qWarning() << "[Detection sound]" << id << "did not load";
        }
        return;
    }
    effect->play();
}

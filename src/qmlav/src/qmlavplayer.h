#ifndef QMLAVPLAYER_H
#define QMLAVPLAYER_H

#include <QQmlParserStatus>
#include <QMediaPlayer>
#include <QAbstractVideoSurface>
#include <QVideoSurfaceFormat>
#include <QAudioOutput>
#include <QTimer>
#include <atomic>
#include <memory>
#include <QImage>
#include <QMutex>

#include "hwdecode_decision.h"

#include "qmlavframe.h"
#include "qmlavdemuxer.h"
#include "qmlavaudioiodevice.h"
#include "qmlavpropertyhelpers.h"

class QmlAVPlayer : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(QAbstractVideoSurface *videoSurface READ videoSurface WRITE setVideoSurface)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)
    // Milliseconds since epoch of the last picture presented. 0 until the first one, and after the source changes.
    Q_PROPERTY(qint64 lastFrameAtMs READ lastFrameAtMs NOTIFY lastFrameAtMsChanged)
    // One stop only. Set before clearing the source to leave the last picture up.
    Q_PROPERTY(bool holdLastFrame READ holdLastFrame WRITE setHoldLastFrame)
    // Under a maximized camera, or while the window is minimized. The socket stays open.
    Q_PROPERTY(bool covered READ covered WRITE setCovered NOTIFY coveredChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    // YouTube only. Set before source when the picture file has no sound.
    Q_PROPERTY(QUrl audioSource READ audioSource WRITE setAudioSource NOTIFY audioSourceChanged)

    QMLAV_PROPERTY_DECL(QVariantMap, avOptions, setAVOptions, avOptionsChanged);
    QMLAV_PROPERTY_DECL(bool, autoLoad, setAutoLoad, autoLoadChanged) = true;
    QMLAV_PROPERTY_DECL(bool, autoPlay, setAutoPlay, autoPlayChanged) = false;
    QMLAV_PROPERTY(int, loops, setLoops, loopsChanged) = 1; // NOTE: Implemented partially (Once playing and infinite loop behavior)
    QMLAV_PROPERTY_DECL(QUrl, source, setSource, sourceChanged);
    QMLAV_PROPERTY_READONLY(QMediaPlayer::State, playbackState, playbackStateChanged) = QMediaPlayer::StoppedState;
    QMLAV_PROPERTY_READONLY(QMediaPlayer::MediaStatus, status, statusChanged) = QMediaPlayer::NoMedia;
    QMLAV_PROPERTY_READONLY(QVariant, bufferProgress, bufferProgressChanged) = 1.0; // TODO:
    QMLAV_PROPERTY_DECL(bool, muted, setMuted, mutedChanged) = false;
    // Follows the tile volume. It is not part of avOptions, so changing it leaves the picture up.
    QMLAV_PROPERTY_DECL(bool, decodeAudio, setDecodeAudio, decodeAudioChanged) = true;
    QMLAV_PROPERTY_DECL(double, volume, setVolume, volumeChanged) = 0.0;
    QMLAV_PROPERTY_READONLY(bool, hasVideo, hasVideoChanged) = false;
    QMLAV_PROPERTY_READONLY(QString, videoCodec, videoCodecChanged) = QString(); // "H.265", "H.264"... once the video is open
    QMLAV_PROPERTY_READONLY(bool, hasAudio, hasAudioChanged) = false;
    QMLAV_PROPERTY_READONLY(bool, framePresented, framePresentedChanged) = false;

public:
    Q_INVOKABLE double bytesRead() const;

    // The tile names the camera. A wide graphics row is reported once for that camera.
    Q_PROPERTY(QString graphicsRowCameraKey READ graphicsRowCameraKey WRITE setGraphicsRowCameraKey)
    Q_PROPERTY(QString graphicsRowCameraName READ graphicsRowCameraName WRITE setGraphicsRowCameraName)
    QString graphicsRowCameraKey() const { return m_graphicsRowCameraKey; }
    void setGraphicsRowCameraKey(const QString &key) { m_graphicsRowCameraKey = key; }
    QString graphicsRowCameraName() const { return m_graphicsRowCameraName; }
    void setGraphicsRowCameraName(const QString &name) { m_graphicsRowCameraName = name; }

    QmlAVPlayer(QObject *parent = nullptr);
    ~QmlAVPlayer() override;

    QAbstractVideoSurface *videoSurface() const { return m_videoSurface; }
    int fps() const { return m_fps; }
    qint64 lastFrameAtMs() const { return m_lastFrameAtMs; }
    bool holdLastFrame() const { return m_holdLastFrame; }
    void setHoldLastFrame(bool hold) { m_holdLastFrame = hold; }
    bool covered() const { return m_covered; }
    void setCovered(bool covered);
    bool paused() const { return m_paused; }
    QUrl audioSource() const { return m_audioSource; }
    Q_INVOKABLE qint64 positionMs() const;
    Q_INVOKABLE qint64 durationMs() const;
    virtual void classBegin() override {}
    virtual void componentComplete() override;

signals:
    void fpsChanged();
    void lastFrameAtMsChanged();
    void coveredChanged();
    // The window rejected a GL texture. The tile retries once without the hardware keys.
    void hardwareRejected();
    void pausedChanged();
    void audioSourceChanged();

public slots:
    void play();
    void setPaused(bool paused);
    void setAudioSource(const QUrl &source);
    void seekMs(qint64 positionMs);
    void stop();
    void setVideoSurface(QAbstractVideoSurface *surface);
    void frameHandler(const std::shared_ptr<QmlAVFrame> frame);

protected:
    bool load();
    void stateMachine();
    void reset();

    void setPlaybackState(const QMediaPlayer::State state);
    void setStatus(const QMediaPlayer::MediaStatus status);
    void setHasVideo(bool hasVideo);
    void setVideoCodec(const QString &codec);
    void setHasAudio(bool hasAudio);
    void setFramePresented(bool framePresented);
    void noteFramePresented();
    void releaseAudioOutput();
    void enqueueFrame(const std::shared_ptr<QmlAVFrame> &frame);
    void noteDecodedVideoFrame();
    void flushLiveVideo();
    void rejectHardware();
    void presentOwnedPicture(const QImage &picture);

private:
    bool m_complete;
    QmlAVDemuxer *m_demuxer;
    std::atomic<bool> m_stopping{false};
    QAbstractVideoSurface *m_videoSurface;
    QTimer m_playTimer;

    QmlAVAudioIODevice m_audioIODevice;
    QAudioOutput *m_audioOutput;
    bool m_holdLastFrame = false;
    bool m_covered = false;
    int m_coveredArrivals = 0;
    bool m_paused = false;
    QUrl m_audioSource;
    bool m_audioArmed = false;
    int m_fps = 0;
    int m_fpsCounter = 0;
    qint64 m_lastFpsTime = 0;
    QMutex m_fpsMutex;
    qint64 m_lastFrameAtMs = 0;
    bool m_hardwareRejectSent = false;
    QString m_graphicsRowCameraKey;
    QString m_graphicsRowCameraName;
    QMutex m_liveVideoMutex;
    LatestHold<std::shared_ptr<QmlAVFrame>> m_liveVideo;
    // The picture on the tile. Copied out before the stream is dropped.
    std::shared_ptr<QmlAVVideoFrame> m_shownPicture;
};

#endif // QMLAVPLAYER_H

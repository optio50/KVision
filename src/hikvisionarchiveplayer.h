#ifndef HIKVISIONARCHIVEPLAYER_H
#define HIKVISIONARCHIVEPLAYER_H

#include <QQuickItem>
#include <QDateTime>
#include <QPointer>
#include <QThread>
#include <mutex>
#include <atomic>
#include <memory>
#include <vector>
#include <deque>
#include <QVector>
#include <QHash>
#include <QRectF>
#include <QPointF>
#include "hcnetsdk_compat.h"
#include "hikvisionvca.h"

#include <QAudioOutput>
#include <QAudioFormat>

class ArchivePicture;
class ArchiveStatusItem;

class HikvisionArchivePlayer : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString recorderIp READ recorderIp WRITE setRecorderIp NOTIFY recorderIpChanged)
    Q_PROPERTY(int channelId READ channelId WRITE setChannelId NOTIFY channelIdChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY usernameChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY passwordChanged)
    Q_PROPERTY(qint64 currentPlayheadMs READ currentPlayheadMs NOTIFY playheadChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY videoSizeChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY videoSizeChanged)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(QString playerStatusMessage READ playerStatusMessage WRITE setPlayerStatusMessage NOTIFY playerStatusMessageChanged)
    // Draws the camera's rule lines/zones and target boxes recorded in the stream (like iVMS-4200). On by default.
    // Only the drawing is switched; the smart data is always read so the boxes stay in step with the video.
    Q_PROPERTY(bool showVcaOverlay READ showVcaOverlay WRITE setShowVcaOverlay NOTIFY showVcaOverlayChanged)

public:
    explicit HikvisionArchivePlayer(QQuickItem *parent = nullptr);
    ~HikvisionArchivePlayer();

    QString recorderIp() const;
    void setRecorderIp(const QString &ip);

    int channelId() const;
    void setChannelId(int id);

    int port() const;
    void setPort(int port);

    QString username() const;
    void setUsername(const QString &username);

    QString password() const;
    void setPassword(const QString &password);

    qint64 currentPlayheadMs() const;
    bool isPlaying() const;
    int videoWidth() const;
    int videoHeight() const;
    int fps() const { return m_fps; }

    double volume() const { return m_volume; }
    void setVolume(double volume);

    bool muted() const { return m_muted; }
    void setMuted(bool muted);

    bool showVcaOverlay() const { return m_showVca.load(); }
    void setShowVcaOverlay(bool show) {
        if (m_showVca.load() != show) {
            m_showVca = show;
            emit showVcaOverlayChanged();
            update();
        }
    }

    QString playerStatusMessage() const { return m_playerStatusMessage; }
    void setPlayerStatusMessage(const QString &msg);

    Q_INVOKABLE void playAtTime(const QDateTime &dateTime);
    Q_INVOKABLE void setPlaybackSpeed(int speedMultiplier); // 1, 2, 4, 6, -1, -2, -4, -6
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stepFrame();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool hasActiveStream() const;
    Q_INVOKABLE bool hasReceivedFrames() const;
    Q_INVOKABLE bool saveCurrentFrame(const QString &path) const;
    // Camera/NVR timestamp (local wall clock, epoch ms) of the frame being displayed, or -1.
    Q_INVOKABLE qint64 currentFrameTimeMs() const;


signals:
    void recorderIpChanged();
    void channelIdChanged();
    void portChanged();
    void usernameChanged();
    void passwordChanged();
    void playheadChanged();
    void playingChanged();
    void videoSizeChanged();
    void fpsChanged();
    void volumeChanged();
    void mutedChanged();
    void playerStatusMessageChanged();
    void showVcaOverlayChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;
    void geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    // Smart data the camera writes into the recording (rule lines, target boxes, alarms).
    // Always fed, so the boxes stay in step when the overlay is switched on.
    std::atomic<bool> m_showVca{true};
    HikVcaDecoder m_vca;
    static void PlayDataCallBack(LONG lPlayHandle, DWORD dwDataType, BYTE *pBuffer, DWORD dwBufSize, void *pUser);
    static void DecCallBack(long nPort, char *pBuf, long nSize, FRAME_INFO *pFrameInfo, long nReserved1, long nReserved2);

    void cleanupPlayback();
    bool ensureLogin(const QString &ip, int port, const QString &user, const QString &pass);
    void applySdkChannel();
    void startPlaybackAt(const QDateTime &dateTime);
    void submitFrame(const std::shared_ptr<ArchivePicture> &frame);
    void deliverFrame();
    void clearPicture();
    std::shared_ptr<ArchivePicture> acquirePicture(int bytes);

    QString m_recorderIp;
    int m_channelId = 1;
    int m_port = 8000;
    QString m_username;
    QString m_password;

    std::atomic<LONG> m_lUserID{-1};
    std::atomic<LONG> m_lPlayHandle{-1};
    std::atomic<LONG> m_nPort{-1};
    DWORD m_realSdkChannel = 1;
    int m_analogCount = 0;
    int m_ipCount = 0;
    int m_analogStart = 1;
    int m_digitalStart = 1;

    bool m_isPlaying = false;
    qint64 m_currentPlayheadMs = 0;
    double m_volume = 0.1;
    bool m_muted = true;
    QString m_playerStatusMessage;
    int m_currentSpeedMultiplier = 1;
    // Set with the speed. The decode thread reads it and skips sound above 1×.
    std::atomic<bool> m_dropPlaybackSound{false};

    // The frame on screen and the newest one waiting to replace it. The pool keeps a few
    // buffers so a recording does not allocate a picture on every callback.
    std::shared_ptr<ArchivePicture> m_current;
    std::shared_ptr<ArchivePicture> m_incoming;
    std::vector<std::shared_ptr<ArchivePicture>> m_picturePool;
    mutable std::mutex m_frameMutex;
    std::mutex m_poolMutex;
    qint64 m_shownStampMs = -1;
    // Bumped when a seek is requested. A frame decoded under an older seek does
    // not publish its clock, so the picture from before the seek cannot move the line.
    std::atomic<uint64_t> m_clockEpoch{0};
    std::atomic<uint64_t> m_displayedClockEpoch{0};
    std::atomic<bool> m_presentQueued{false};
    ArchiveStatusItem *m_status = nullptr;

    mutable std::mutex m_stateMutex;

    std::atomic<int> m_guiPendingTasks{0};
    int m_lastProposedSampleRate = 0;
    int m_sampleRateConsecutiveCount = 0;
    std::atomic<bool> m_sysHeadReceived{false};
    std::atomic<bool> m_stepping{false};
    std::atomic<bool> m_refilling{false};

    // FPS counter members (accessed on GUI thread in deliverFrame)
    int m_fps = 0;
    int m_fpsCounter = 0;
    qint64 m_lastFpsTime = 0;

    QAudioOutput* m_audioOutput = nullptr;
    QIODevice* m_audioOutputDevice = nullptr;
    QAudioFormat m_audioFormat;
    mutable std::mutex m_audioMutex;
    std::atomic<long> m_lastAudioStamp{0};
    std::atomic<uint64_t> m_playbackSessionId{0};
    qint64 m_lastAudioInitTime = 0;

    QThread* m_workerThread = nullptr;
    QObject* m_worker = nullptr;

    Q_INVOKABLE void initAudioOutput(int sampleRate, int channels, uint64_t sessionId);
    void releasePlaybackSound();
    static void AudioCallBack(long nPort, char * pAudioBuf, long nSize, long nStamp, long nType, long nUser);
};

#endif // HIKVISIONARCHIVEPLAYER_H

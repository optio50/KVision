#ifndef HIKVISIONMANAGER_H
#define HIKVISIONMANAGER_H

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QHash>
#include <QSet>
#include <QList>
#include <QThread>
#include <functional>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <thread>
#include "hcnetsdk_compat.h"

class HikvisionManager : public QObject
{
    Q_OBJECT

public:
    explicit HikvisionManager(QObject *parent = nullptr);
    ~HikvisionManager() override;

    // Singleton provider
    static HikvisionManager* instance();

    // Login and discover channels for a specific recorder.
    // Blocking. Only the background worker calls this. QML uses discoverCamerasAsync.
    QVariantList discoverCameras(const QString &ip, int port, int httpPort, const QString &username, const QString &password);
    Q_INVOKABLE void discoverCamerasAsync(const QString &ip, int port, int httpPort, const QString &username, const QString &password, int rtspPort);

    // Logout from a recorder session
    Q_INVOKABLE void logout(const QString &ip);

    // Check if logged in to a recorder
    Q_INVOKABLE bool isLogged(const QString &ip);

    // One login before the other cameras on this recorder open.
    // 0 opens now, 1 waits, 2 leaves them closed. A timeout still opens.
    // The password is not written to the log.
    Q_INVOKABLE int layoutStreamGate(const QString &ip, int port, const QString &username, const QString &password);

    // PTZ zoom control
    Q_INVOKABLE bool ptzZoom(const QString &ip, int port, const QString &username, const QString &password, int channelId, int command, bool stop);

    // PTZ preset control (presets are stored on the camera itself).
    // command: SET_PRESET=8 (save current position), GOTO_PRESET=39 (recall), CLE_PRESET=9 (clear)
    Q_INVOKABLE bool ptzPreset(const QString &ip, int port, const QString &username, const QString &password, int channelId, int command, int presetIndex);

    // Current clock of the recorder/camera (local wall clock, epoch ms), or -1 on failure.
    // Blocking SDK call. The window uses cachedDeviceTimeMs and refreshDeviceTime.
    qint64 deviceTimeMs(const QString &ip, int port, const QString &username, const QString &password);
    // The last clock read for this address, moved forward by the time since that read, or -1
    // when no read has succeeded yet. Returns at once.
    Q_INVOKABLE qint64 cachedDeviceTimeMs(const QString &ip);
    // Reads the clock on a background thread when the cache is empty or older than a few
    // minutes. forSnapshot uses a shorter age, so a snapshot asks again without waiting on the call.
    Q_INVOKABLE void refreshDeviceTime(const QString &ip, int port, const QString &username, const QString &password, bool forSnapshot);

    // Saves the camera's own snapshot to path. A recorder channel asks the camera behind
    // it, not the recorder. The answer comes in mainPictureSaved(). A picture that is
    // not a JPEG is not written.
    Q_INVOKABLE void saveMainPictureAsync(const QString &ip, int httpPort, const QString &username, const QString &password,
                                          int channel, int streamId, const QString &path);

    // Queues an I-frame request and returns at once. One call is enough per stream open.
    // subStream asks for the sub stream. Otherwise the request is for the main stream.
    Q_INVOKABLE void forceIFrameAsync(const QString &ip, int port, const QString &username, const QString &password, int channelId, bool subStream);
    bool forceIFrame(const QString &ip, int port, const QString &username, const QString &password, int channelId, bool subStream);

    // Blocking HTTP read. The window uses fetchStreamingChannelsAsync.
    QString fetchStreamingChannels(const QString &ip, int httpPort, const QString &username, const QString &password);
    // Reads /ISAPI/Streaming/channels on a background thread. A second call for the same
    // address while one is running, or within 15 seconds of a failure, does nothing.
    // streamingChannelsReady follows. An address that already answered is delivered from memory.
    Q_INVOKABLE void fetchStreamingChannelsAsync(const QString &ip, int httpPort, const QString &username, const QString &password);
    // The camera behind a recorder channel (ip, channel, sdkPort) from the list already in memory.
    // A list that is not known yet is read on a background thread and this returns empty at once, so the window never waits.
    Q_INVOKABLE QVariantMap proxyCameraCached(const QString &nvrIp, int httpPort, const QString &username, const QString &password, int channelId);
    // The remembered answer only: never starts a read, empty when the recorder's camera list has not been read yet.
    Q_INVOKABLE QVariantMap proxyCameraIfCached(const QString &nvrIp, int channelId) const;
    // True once a recorder's camera list has been read (a channel with no camera of its own is still "known").
    Q_INVOKABLE bool proxyListKnown(const QString &nvrIp) const;
    // True while that list is being read on the background thread.
    Q_INVOKABLE bool proxyFetchPending(const QString &nvrIp) const;
    // True when the address is one of the cameras behind a recorder whose camera list is remembered (so it is already reachable through that recorder).
    Q_INVOKABLE bool isBehindKnownRecorder(const QString &cameraIp) const;
    // The recorder whose remembered camera list contains this address. Empty when that list has not been read yet.
    QString recorderForCamera(const QString &cameraIp) const;
    // Reads a recorder's camera list on a background thread (so the window never waits for an unreachable recorder) and
    // remembers it; proxyChannelsReady() follows. Does nothing when the list is already known or being read, and not more
    // often than every 15 seconds after a failure, so it can simply be called again until the recorder answers.
    Q_INVOKABLE void prefetchProxyChannels(const QString &nvrIp, int httpPort, const QString &username, const QString &password);
    // Same as proxyCameraCached(). Kept because hold-to-talk and the camera web page already call this name.
    Q_INVOKABLE QVariantMap proxyCamera(const QString &nvrIp, int httpPort, const QString &username, const QString &password, int channelId);

    // Every channel of a recorder with the camera behind it (channel -> {ip, channel, sdkPort}). Keeps no state,
    // so it is safe to call from any thread; it blocks while it talks to the recorder. Empty on failure.
    static QHash<int, QVariantMap> fetchProxyChannels(const QString &nvrIp, int httpPort, const QString &username, const QString &password);

    // Shared session management for playback players
    struct SharedSession {
        LONG lUserID = -1;
        NET_DVR_DEVICEINFO_V40 deviceInfo;
        int refCount = 0;
        int port = 0;
        QString username;
        QString password;
    };

    LONG loginShared(const QString &ip, int port, const QString &username, const QString &password, NET_DVR_DEVICEINFO_V40 &deviceInfo);
    void logoutShared(const QString &ip);
    void forceLogoutShared(const QString &ip);

    // Download logins are not the playback session. A logout here must not drop playback,
    // and a playback logout must not drop a download. holdsRef is set when the caller
    // must call releaseDownloadLogin, including a failed attempt.
    LONG acquireDownloadLogin(const QString &ip, int port, const QString &username, const QString &password,
                              NET_DVR_DEVICEINFO_V40 &deviceInfo, bool *holdsRef);
    void releaseDownloadLogin(const QString &ip);

    // Other workers (NVR status) call NET_DVR themselves. They take this first so
    // those calls cannot overlap this class's login and I-frame work.
    void withSdkLock(const std::function<void()> &fn);

    // userRetry tries a refused login once. Check now and the scheduled recheck set it.
    // A success drops that refusal.
    LONG getSession(const QString &ip, int port, const QString &username, const QString &password, bool userRetry = false);
    // A failed status read. Logs out the private login when that is the one that
    // failed, leaves a shared login in place, and opens a new private login.
    LONG openStatusRetryLogin(const QString &ip, int port, const QString &username, const QString &password, LONG failedUserId, bool userRetry = false);
    bool getDeviceInfo(const QString &ip, NET_DVR_DEVICEINFO_V40 &deviceInfo);

signals:
    void sessionStatusChanged(const QString &ip, bool loggedIn);
    void layoutLoginSettled(const QString &ip);
    void discoveryFinished(const QString &ip, const QVariantList &cameras, bool success, const QString &errorMsg);
    // saved is true when the camera list was found. warning is empty when the SDK, the web page, and RTSP all answered.
    void talkCheckFinished(const QString &ip, bool saved, const QString &warning);
    void proxyChannelsReady(const QString &nvrIp, bool ok);
    void streamingChannelsReady(const QString &ip, const QString &xml);
    void deviceTimeReady(const QString &ip, qint64 deviceMs);
    // ok is true when path now holds the camera's main-stream JPEG.
    void mainPictureSaved(const QString &path, bool ok);

private:
    // SDK login, one web-page read, and an RTSP hello. No picture is opened. A refused password is not sent again.
    QString talkWarningFor(const QString &ip, int sdkPort, int httpPort, int rtspPort,
                           const QString &username, const QString &password);

    struct SessionInfo {
        LONG lUserID = -1;
        NET_DVR_DEVICEINFO_V40 deviceInfo;
        int port = 0;
        QString username;
        QString password;
    };

    struct ClockSample {
        qint64 deviceMs = -1;
        qint64 localMs = 0;
    };

    bool isLoggedInternal(const QString &ip) const;

    static HikvisionManager* m_instance;
    QHash<QString, SessionInfo> m_sessions; // Maps IP to SessionInfo
    QHash<QString, QHash<int, QVariantMap>> m_proxyCache; // recorder ip -> channel -> camera
    QHash<QString, qint64> m_proxyAttemptAt;               // recorder ip -> ms since epoch of the last background read
    QSet<QString> m_proxyFetching;                         // recorders whose list is being read right now
    QHash<QString, qint64> m_proxyFailedAt;                // recorder ip -> ms since epoch of the last failed fetch
    QHash<QString, SharedSession> m_sharedSessions;
    std::mutex m_sharedSessionsMutex;

    struct DownloadSession {
        LONG lUserID = -1;
        NET_DVR_DEVICEINFO_V40 deviceInfo{};
        int refCount = 0;
        int port = 0;
        QString username;
        QString password;
        bool refusal = false;
    };
    QHash<QString, DownloadSession> m_downloadSessions;
    std::mutex m_downloadSessionsMutex;
    bool m_initialized;

    struct PtzCommand {
        QString ip;
        int port;
        QString username;
        QString password;
        int channelId;
        int command;
        bool stop;
        int presetIndex = 0; // > 0 for preset commands (SET/GOTO/CLE), 0 for movement commands
    };

    std::queue<PtzCommand> m_ptzQueue;
    std::mutex m_ptzMutex;
    std::condition_variable m_ptzCond;
    std::thread m_ptzWorker;
    bool m_ptzWorkerStop = false;

    void ptzWorkerLoop();
    void ensureInitialized() const;
    void startWorker(const std::function<void()> &fn);
    void logoutBlocking(const QString &ip);
    bool sessionMatches(const QString &host, int port, const QString &username, const QString &password);
    void startLayoutProbe(const QString &host, int port, const QString &username, const QString &password);
    static QString cleanHost(const QString &ip);

    // Serializes this class's NET_DVR calls. Archive, download and talk keep their own threads.
    // Recursive because a clock or I-frame call takes the lock and then logs in.
    std::recursive_mutex m_sdkMutex;

    mutable std::mutex m_initMutex;
    mutable std::condition_variable m_initCond;
    bool m_initCompleted = false;

    QList<QThread*> m_discoveryThreads;
    std::mutex m_discoveryMutex;

    QHash<QString, int> m_layoutProbe;
    std::mutex m_layoutProbeMutex;

    QHash<QString, QString> m_streamXml;
    QSet<QString> m_streamFetching;
    QHash<QString, qint64> m_streamFailedAt;
    std::mutex m_streamMutex;

    QHash<QString, ClockSample> m_clock;
    QSet<QString> m_clockFetching;
    std::mutex m_clockMutex;
};

#endif // HIKVISIONMANAGER_H

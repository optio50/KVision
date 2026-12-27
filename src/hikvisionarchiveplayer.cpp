#include "hikvisionarchiveplayer.h"

namespace {
int archiveSdkChannel(int logical, int analogCount, int ipCount, int analogStart, int digitalStart)
{
    if (analogCount == 0 && ipCount > 0)
        return logical + digitalStart - 1;
    if (analogCount > 0 && logical > analogCount)
        return digitalStart + (logical - analogCount) - 1;
    if (analogCount > 0 && logical <= analogCount)
        return logical + analogStart - 1;
    return logical;
}
}
#ifdef __linux__
#include <malloc.h>
#endif
#include "hikvisionmanager.h"
#include "qmlav/src/qmlavdemuxer.h"
#include "archiveframe.h"
#include "archivevideo.h"
#include <QPainter>
#include <QDebug>
#include <QCoreApplication>
#include <QQuickPaintedItem>
#include <QSGFlatColorMaterial>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGSimpleRectNode>
#include <iostream>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <QAudioDeviceInfo>
#include <dlfcn.h>
#include "archiveaudio.h"
#include "playctrlaudio.h"

namespace {
constexpr int kVcaHoldMs = 400; // a box with no newer report is not drawn

// PlayM4_Play skips audio unless PlaySound has run. PlaySound also opens one
// process-wide renderer, and SetVolume(0) does not silence it. The splitter
// skip bit is the part that lets PCM reach DecCallBack.
void warnPlaybackAudioOff(const char *reason)
{
    static bool logged = false;
    if (logged)
        return;
    logged = true;
    qWarning() << "[HikArchive] Playback audio is off." << reason;
}

void enableDecodedAudio(LONG port)
{
    if (port < 0)
        return;

    using PortToHandleFn = void* (*)(void*, int);
    using SetSkipFn = int (*)(void*, int, int);
    static auto *portToHandle = reinterpret_cast<PortToHandleFn>(
        dlsym(RTLD_DEFAULT, "_ZN13CPortToHandle12PortToHandleEi"));
    static auto *setSkip = reinterpret_cast<SetSkipFn>(
        dlsym(RTLD_DEFAULT, "_ZN9CSplitter11SetSkipTypeE14_MP_SKIP_TYPE_i"));
    static void *portMap = dlsym(RTLD_DEFAULT, "g_cPortToHandle");
    static const auto *managerSetSkip = reinterpret_cast<const unsigned char *>(
        dlsym(RTLD_DEFAULT, "_ZN10CMPManager11SetSkipTypeE14_MP_SKIP_TYPE_ii"));
    if (!portToHandle || !setSkip || !portMap || !managerSetSkip) {
        warnPlaybackAudioOff("PlayCtrl symbols are missing");
        return;
    }
    if (!playCtrlAudioSplitterLoadMatches(managerSetSkip, kPlayCtrlSetSkipScanBytes)) {
        warnPlaybackAudioOff("This PlayCtrl build does not match the audio-skip hook");
        return;
    }

    void *manager = portToHandle(portMap, static_cast<int>(port));
    if (!manager)
        return;
    void *splitter = *reinterpret_cast<void **>(static_cast<char *>(manager) + kPlayCtrlAudioSplitterOffset);
    if (!splitter)
        return;
    // Type 2 is audio. 0 means decode it. This does not open the SDK sound device.
    const int rc = setSkip(splitter, 2, 0);
    if (rc != 0)
        qWarning() << "[HikArchive] Playback audio decode was not enabled, code" << rc;
}
}

// Hikvision PlayM4 decoder constants (usually YV12)
#define T_YV12 3
#define T_AUDIO16 101
#define T_AUDIO8 100

static QByteArray resampleAudio(const char* inputBuf, int inputSize, int inputRate, int outputRate, int outputChannels)
{
    // Sane limits to prevent crash or massive allocations on corrupted/unexpected audio data
    if (inputSize <= 0 || inputSize > 1024 * 1024 || inputRate < 4000 || inputRate > 192000 
        || outputRate < 4000 || outputRate > 192000 || outputChannels <= 0 || outputChannels > 8) {
        return QByteArray();
    }

    const int16_t* inputSamples = reinterpret_cast<const int16_t*>(inputBuf);
    int inputSamplesCount = inputSize / 2;
    if (inputSamplesCount <= 0) {
        return QByteArray();
    }

    // Jeśli formaty są identyczne i wyjście to Mono, po prostu kopiujemy dane
    if (inputRate == outputRate && outputChannels == 1) {
        return QByteArray(inputBuf, inputSize);
    }

    int outputSamplesCount = static_cast<int>(static_cast<double>(inputSamplesCount) * outputRate / inputRate);
    if (outputSamplesCount <= 0) {
        return QByteArray();
    }

    QByteArray outputBuf;
    outputBuf.resize(outputSamplesCount * outputChannels * 2);
    int16_t* outputSamples = reinterpret_cast<int16_t*>(outputBuf.data());

    double ratio = static_cast<double>(inputRate) / outputRate;

    for (int i = 0; i < outputSamplesCount; ++i) {
        double srcIndex = i * ratio;
        int srcIndexFloor = static_cast<int>(srcIndex);
        double fraction = srcIndex - srcIndexFloor;

        int16_t sample = 0;
        if (srcIndexFloor >= inputSamplesCount - 1) {
            sample = inputSamples[inputSamplesCount - 1];
        } else {
            int16_t s1 = inputSamples[srcIndexFloor];
            int16_t s2 = inputSamples[srcIndexFloor + 1];
            sample = static_cast<int16_t>((1.0 - fraction) * s1 + fraction * s2);
        }

        for (int ch = 0; ch < outputChannels; ++ch) {
            outputSamples[i * outputChannels + ch] = sample;
        }
    }

    return outputBuf;
}

// The message shown before the first frame. It sits above the picture and is hidden
// once a frame is on screen, so it is not repainted for every frame of a recording.
class ArchiveStatusItem : public QQuickPaintedItem
{
public:
    explicit ArchiveStatusItem(QQuickItem *parent)
        : QQuickPaintedItem(parent)
    {
        setFillColor(Qt::transparent);
        setOpaquePainting(false);
        setAcceptedMouseButtons(Qt::NoButton);
        setZ(1);
    }

    void setText(const QString &text)
    {
        if (m_text == text)
            return;
        m_text = text;
        update();
    }

    void paint(QPainter *painter) override
    {
        QString msg = m_text;
        if (msg.isEmpty())
            msg = QCoreApplication::translate("HikvisionArchivePlayer", "Loading Hikvision archive...");

        const bool isError = msg.contains(QStringLiteral("Brak"), Qt::CaseInsensitive)
            || msg.contains(QStringLiteral("No SD card"), Qt::CaseInsensitive);
        const QColor themeColor = isError ? QColor("#e74c3c") : QColor("#00f5d4");
        const QString themeIcon = isError ? QStringLiteral("\u26A0") : QStringLiteral("\u21BB");

        painter->setRenderHint(QPainter::Antialiasing);

        QFont font = painter->font();
        font.setBold(true);
        font.setPixelSize(14);

        QFont iconFont = font;
        iconFont.setBold(false);
        iconFont.setPixelSize(18);

        const QFontMetrics fm(font);
        const QFontMetrics fmIcon(iconFont);
        const int iconWidth = fmIcon.horizontalAdvance(themeIcon);
        const int textWidth = fm.horizontalAdvance(msg);
        const int spacing = 8;
        const int rowWidth = iconWidth + spacing + textWidth;
        const int boxWidth = rowWidth + 30;
        const int boxHeight = qMax(fm.height(), fmIcon.height()) + 20;

        const QRectF rect(0, 0, width(), height());
        const QRectF boxRect(rect.center().x() - boxWidth / 2.0, rect.center().y() - boxHeight / 2.0, boxWidth, boxHeight);

        painter->setBrush(QColor(0, 0, 0, 204));
        painter->setPen(QPen(themeColor, 1));
        painter->drawRoundedRect(boxRect, 8, 8);

        painter->setPen(themeColor);
        const QRectF iconRect(boxRect.x() + 15, boxRect.y(), iconWidth, boxHeight);
        painter->setFont(iconFont);
        painter->drawText(iconRect, Qt::AlignVCenter | Qt::AlignLeft, themeIcon);

        const QRectF textRect(iconRect.right() + spacing, boxRect.y(), textWidth, boxHeight);
        painter->setFont(font);
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, msg);
    }

private:
    QString m_text;
};

namespace {
QSGGeometryNode *archiveFrameNode(const QVector<QPointF> &points, bool closed, qreal width, const QColor &color)
{
    const int n = points.size();
    const int segments = closed ? n : n - 1;
    if (segments < 1)
        return nullptr;
    auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), segments * 6);
    geometry->setDrawingMode(QSGGeometry::DrawTriangles);
    QSGGeometry::Point2D *v = geometry->vertexDataAsPoint2D();
    const qreal h = width / 2.0;
    for (int i = 0; i < segments; ++i) {
        const QPointF a = points[i];
        const QPointF b = points[(i + 1) % n];
        QPointF d = b - a;
        const qreal len = std::hypot(d.x(), d.y());
        if (len <= 0.0)
            d = QPointF(1, 0);
        else
            d /= len;
        const QPointF e = d * h;
        const QPointF nrm(-d.y() * h, d.x() * h);
        const QPointF p1 = a - e + nrm, p2 = a - e - nrm, p3 = b + e + nrm, p4 = b + e - nrm;
        v[i * 6 + 0].set(float(p1.x()), float(p1.y()));
        v[i * 6 + 1].set(float(p2.x()), float(p2.y()));
        v[i * 6 + 2].set(float(p3.x()), float(p3.y()));
        v[i * 6 + 3].set(float(p3.x()), float(p3.y()));
        v[i * 6 + 4].set(float(p2.x()), float(p2.y()));
        v[i * 6 + 5].set(float(p4.x()), float(p4.y()));
    }
    auto *node = new QSGGeometryNode;
    node->setGeometry(geometry);
    node->setFlag(QSGNode::OwnsGeometry);
    auto *material = new QSGFlatColorMaterial;
    material->setColor(color);
    node->setMaterial(material);
    node->setFlag(QSGNode::OwnsMaterial);
    return node;
}

// A plain container does not free its children. Qt deletes a child only when
// that child has OwnedByParent set. The picture node is different: it frees
// its own YUV and RGB children, so walking them here frees those textures twice
// and crashes while the archive window is closing.
void deleteSceneNode(QSGNode *node)
{
    if (!node)
        return;
    while (QSGNode *child = node->firstChild()) {
        node->removeChildNode(child);
        deleteSceneNode(child);
    }
    delete node;
}

class ArchiveScene : public QSGNode
{
public:
    ~ArchiveScene() override
    {
        delete m_black;
        m_black = nullptr;
        delete m_picture;
        m_picture = nullptr;
        deleteSceneNode(m_vca);
        m_vca = nullptr;
    }

    QSGSimpleRectNode *m_black = nullptr;
    QSGNode *m_picture = nullptr;
    QSGNode *m_vca = nullptr;
};
}

static std::mutex s_activePlayersMutex;
static std::set<HikvisionArchivePlayer*> s_activePlayers;

HikvisionArchivePlayer::HikvisionArchivePlayer(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    m_status = new ArchiveStatusItem(this);
    {
        std::lock_guard<std::mutex> lock(s_activePlayersMutex);
        s_activePlayers.insert(this);
    }
    m_currentSpeedMultiplier = 1;

    m_workerThread = new QThread(this);
    m_worker = new QObject();
    m_worker->moveToThread(m_workerThread);
    m_workerThread->start();

    // The Hikvision SDK (HCNetSDK) requires NET_DVR_Init(). 
    // HikvisionManager already calls it.
    qDebug() << "[HikArchive] Component created";
}

HikvisionArchivePlayer::~HikvisionArchivePlayer()
{
    qDebug() << "[HikArchive] ~HikvisionArchivePlayer() DESTRUCTOR CALLED!";
    
    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait();
    }

    cleanupPlayback();

    {
        std::lock_guard<std::mutex> lock(s_activePlayersMutex);
        s_activePlayers.erase(this);
    }

    if (m_lUserID >= 0) {
        if (HikvisionManager::instance()) {
            HikvisionManager::instance()->logoutShared(m_recorderIp);
        } else {
            NET_DVR_Logout(m_lUserID);
        }
        m_lUserID = -1;
    }

    if (m_worker) {
        delete m_worker;
        m_worker = nullptr;
    }
    if (m_workerThread) {
        delete m_workerThread;
        m_workerThread = nullptr;
    }

#ifdef __linux__
    malloc_trim(0);
#endif
}

std::mutex s_portMapMutex;
static std::map<LONG, HikvisionArchivePlayer*> s_portMap;

void HikvisionArchivePlayer::cleanupPlayback()
{
    m_playbackSessionId++;
    LONG playHandle = -1;
    LONG port = -1;
    bool streamOpened = false;
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        playHandle = m_lPlayHandle.exchange(-1);
        port = m_nPort.exchange(-1);
        streamOpened = m_sysHeadReceived.exchange(false);
    }

    m_lastAudioStamp = 0;
    m_lastProposedSampleRate = 0;
    m_sampleRateConsecutiveCount = 0;

    qDebug() << "[HikArchive] cleanupPlayback: playHandle=" << playHandle << "port=" << port << "m_lUserID=" << m_lUserID;

    if (playHandle >= 0) {
        if (!NET_DVR_StopPlayBack(playHandle)) {
            qWarning() << "[HikArchive] NET_DVR_StopPlayBack FAILED. Error:" << NET_DVR_GetLastError();
        } else {
            qDebug() << "[HikArchive] NET_DVR_StopPlayBack OK";
        }
        g_sdkStreams.fetch_sub(1, std::memory_order_relaxed);
    }

    // Clean up standard QAudioOutput safely and asynchronously on the GUI thread
    if (QThread::currentThread() != qApp->thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            std::lock_guard<std::mutex> lock(m_audioMutex);
            if (m_audioOutput) {
                m_audioOutput->stop();
                m_audioOutput->deleteLater();
                m_audioOutput = nullptr;
            }
            m_audioOutputDevice = nullptr;
        }, Qt::QueuedConnection);
    } else {
        std::lock_guard<std::mutex> lock(m_audioMutex);
        if (m_audioOutput) {
            m_audioOutput->stop();
            m_audioOutput->deleteLater();
            m_audioOutput = nullptr;
        }
        m_audioOutputDevice = nullptr;
    }

    if (port >= 0) {
        // Close either SDK sound mode. PlaySound is process-wide, so StopSoundShare alone leaves it open.
        PlayM4_StopSoundShare(port);
        PlayM4_StopSound();
        {
            std::lock_guard<std::mutex> lock(s_portMapMutex);
            s_portMap.erase(port);
        }
        if (streamOpened) {
            if (!PlayM4_Stop(port)) {
                qWarning() << "[HikArchive] PlayM4_Stop FAILED. Error:" << PlayM4_GetLastError(port);
            } else {
                qDebug() << "[HikArchive] PlayM4_Stop OK";
            }
            if (!PlayM4_CloseStream(port)) {
                qWarning() << "[HikArchive] PlayM4_CloseStream FAILED. Error:" << PlayM4_GetLastError(port);
            } else {
                qDebug() << "[HikArchive] PlayM4_CloseStream OK";
            }
        }
        if (!PlayM4_FreePort(port)) {
            qWarning() << "[HikArchive] PlayM4_FreePort FAILED. Error:" << PlayM4_GetLastError(port);
        } else {
            qDebug() << "[HikArchive] PlayM4_FreePort OK";
        }
    }
    
    clearPicture();
    m_vca.reset();
    
    if (QThread::currentThread() != qApp->thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            update();
            emit playingChanged();
        }, Qt::QueuedConnection);
    } else {
        update();
        emit playingChanged();
    }

    {
        std::lock_guard<std::mutex> lock(m_poolMutex);
        m_picturePool.clear();
    }

    m_isPlaying = false;

    if (m_fps != 0) {
        m_fps = 0;
        m_fpsCounter = 0;
        m_lastFpsTime = 0;
        if (QThread::currentThread() != qApp->thread()) {
            QMetaObject::invokeMethod(this, [this]() {
                emit fpsChanged();
            }, Qt::QueuedConnection);
        } else {
            emit fpsChanged();
        }
    }
}

QString HikvisionArchivePlayer::recorderIp() const { return m_recorderIp; }
void HikvisionArchivePlayer::setRecorderIp(const QString &ip) {
    if (m_recorderIp != ip) {
        QString oldIp = m_recorderIp;
        LONG oldUserId = m_lUserID.exchange(-1);
        m_recorderIp = ip;
        emit recorderIpChanged();

        QMetaObject::invokeMethod(m_worker, [this, oldIp, oldUserId]() {
            cleanupPlayback();
            if (oldUserId >= 0) {
                if (HikvisionManager::instance()) {
                    HikvisionManager::instance()->logoutShared(oldIp);
                } else {
                    NET_DVR_Logout(oldUserId);
                }
            }
        }, Qt::QueuedConnection);
    }
}

int HikvisionArchivePlayer::channelId() const { return m_channelId; }
void HikvisionArchivePlayer::setChannelId(int id) {
    if (m_channelId != id) {
        m_channelId = id;
        emit channelIdChanged();

        QMetaObject::invokeMethod(m_worker, [this]() {
            cleanupPlayback();
        }, Qt::QueuedConnection);
    }
}

int HikvisionArchivePlayer::port() const { return m_port; }
void HikvisionArchivePlayer::setPort(int p) {
    if (m_port != p) {
        QString oldIp = m_recorderIp;
        LONG oldUserId = m_lUserID.exchange(-1);
        m_port = p;
        emit portChanged();

        QMetaObject::invokeMethod(m_worker, [this, oldIp, oldUserId]() {
            cleanupPlayback();
            if (oldUserId >= 0) {
                if (HikvisionManager::instance()) {
                    HikvisionManager::instance()->logoutShared(oldIp);
                } else {
                    NET_DVR_Logout(oldUserId);
                }
            }
        }, Qt::QueuedConnection);
    }
}

QString HikvisionArchivePlayer::username() const { return m_username; }
void HikvisionArchivePlayer::setUsername(const QString &un) {
    if (m_username != un) {
        QString oldIp = m_recorderIp;
        LONG oldUserId = m_lUserID.exchange(-1);
        m_username = un;
        emit usernameChanged();

        QMetaObject::invokeMethod(m_worker, [this, oldIp, oldUserId]() {
            cleanupPlayback();
            if (oldUserId >= 0) {
                if (HikvisionManager::instance()) {
                    HikvisionManager::instance()->logoutShared(oldIp);
                } else {
                    NET_DVR_Logout(oldUserId);
                }
            }
        }, Qt::QueuedConnection);
    }
}

QString HikvisionArchivePlayer::password() const { return m_password; }
void HikvisionArchivePlayer::setPassword(const QString &pw) {
    if (m_password != pw) {
        QString oldIp = m_recorderIp;
        LONG oldUserId = m_lUserID.exchange(-1);
        m_password = pw;
        emit passwordChanged();

        QMetaObject::invokeMethod(m_worker, [this, oldIp, oldUserId]() {
            cleanupPlayback();
            if (oldUserId >= 0) {
                if (HikvisionManager::instance()) {
                    HikvisionManager::instance()->logoutShared(oldIp);
                } else {
                    NET_DVR_Logout(oldUserId);
                }
            }
        }, Qt::QueuedConnection);
    }
}

qint64 HikvisionArchivePlayer::currentPlayheadMs() const { return m_currentPlayheadMs; }
bool HikvisionArchivePlayer::isPlaying() const { return m_isPlaying; }

void HikvisionArchivePlayer::applySdkChannel()
{
    m_realSdkChannel = static_cast<DWORD>(archiveSdkChannel(
        m_channelId, m_analogCount, m_ipCount, m_analogStart, m_digitalStart));
}

bool HikvisionArchivePlayer::ensureLogin(const QString &ip, int port, const QString &user, const QString &pass)
{
    static bool s_sdkInit = false;
    if (!s_sdkInit) {
        NET_DVR_Init();
        s_sdkInit = true;
    }

    if (m_lUserID >= 0) {
        applySdkChannel();
        return true;
    }
    if (ip.isEmpty()) {
        qWarning() << "[HikArchive] ensureLogin: recorderIp is EMPTY, cannot login";
        return false;
    }

    NET_DVR_DEVICEINFO_V40 deviceInfo;
    std::memset(&deviceInfo, 0, sizeof(NET_DVR_DEVICEINFO_V40));

    HikvisionManager* mgr = HikvisionManager::instance();
    if (mgr) {
        m_lUserID = mgr->loginShared(ip, port, user, pass, deviceInfo);
    } else {
        qWarning() << "[HikArchive] HikvisionManager instance is null, falling back to direct login!";
        NET_DVR_USER_LOGIN_INFO loginInfo;
        std::memset(&loginInfo, 0, sizeof(NET_DVR_USER_LOGIN_INFO));
        std::strncpy(loginInfo.sDeviceAddress, ip.toUtf8().constData(), sizeof(loginInfo.sDeviceAddress) - 1);
        loginInfo.wPort = static_cast<WORD>(port);
        std::strncpy(loginInfo.sUserName, user.toUtf8().constData(), sizeof(loginInfo.sUserName) - 1);
        std::strncpy(loginInfo.sPassword, pass.toUtf8().constData(), sizeof(loginInfo.sPassword) - 1);
        loginInfo.bUseAsynLogin = FALSE;
        loginInfo.byLoginMode = 0;

        m_lUserID = NET_DVR_Login_V40(&loginInfo, &deviceInfo);
    }

    if (m_lUserID < 0) {
        DWORD err = NET_DVR_GetLastError();
        qWarning() << "[HikArchive] Login FAILED for IP:" << ip << "Error:" << err;
        return false;
    }
    
    // Remember how this recorder numbers its channels, then map the camera selected now.
    m_analogCount = deviceInfo.struDeviceV30.byChanNum;
    m_ipCount = deviceInfo.struDeviceV30.byIPChanNum;
    m_analogStart = deviceInfo.struDeviceV30.byStartChan;
    m_digitalStart = deviceInfo.struDeviceV30.byStartDChan;
    applySdkChannel();

    qDebug() << "[HikArchive] Login SUCCESS. UserID:" << m_lUserID.load()
             << "StartChan:" << deviceInfo.struDeviceV30.byStartChan
             << "ChanNum:" << deviceInfo.struDeviceV30.byChanNum
             << "IPChanNum:" << deviceInfo.struDeviceV30.byIPChanNum
             << "StartDChan:" << deviceInfo.struDeviceV30.byStartDChan
             << "Logical Chan:" << m_channelId << "-> Real SDK Chan:" << m_realSdkChannel;
    return true;
}

void HikvisionArchivePlayer::playAtTime(const QDateTime &dateTime)
{
    // Drop the clock of the picture that is still on screen before the worker
    // opens the new stream. The next decoded frame publishes its own clock.
    m_clockEpoch.fetch_add(1);
    qDebug() << "[HikArchive] playAtTime called with:" << dateTime
             << "recorderIp=" << m_recorderIp
             << "logical channelId=" << m_channelId
             << "username=" << m_username;

    QMetaObject::invokeMethod(m_worker, [this, dateTime]() {
        startPlaybackAt(dateTime);
    }, Qt::QueuedConnection);
}

void HikvisionArchivePlayer::startPlaybackAt(const QDateTime &dateTime)
{
    QString ip = m_recorderIp;
    int port = m_port;
    QString user = m_username;
    QString pass = m_password;
    int channelId = m_channelId;

    cleanupPlayback();

    if (!ensureLogin(ip, port, user, pass)) {
        qWarning() << "[HikArchive] Cannot play - login failed";
        return;
    }

    qDebug() << "[HikArchive] Requesting playback at" << dateTime
             << "on channel" << channelId;

    NET_DVR_TIME startTime;
    startTime.dwYear = dateTime.date().year();
    startTime.dwMonth = dateTime.date().month();
    startTime.dwDay = dateTime.date().day();
    startTime.dwHour = dateTime.time().hour();
    startTime.dwMinute = dateTime.time().minute();
    startTime.dwSecond = dateTime.time().second();

    // Default stop time = end of day
    NET_DVR_TIME stopTime = startTime;
    stopTime.dwHour = 23;
    stopTime.dwMinute = 59;
    stopTime.dwSecond = 59;

    qDebug() << "[HikArchive] Start:" << startTime.dwYear << "-" << startTime.dwMonth << "-" << startTime.dwDay
             << startTime.dwHour << ":" << startTime.dwMinute << ":" << startTime.dwSecond;
    qDebug() << "[HikArchive] Stop:" << stopTime.dwYear << "-" << stopTime.dwMonth << "-" << stopTime.dwDay
             << stopTime.dwHour << ":" << stopTime.dwMinute << ":" << stopTime.dwSecond;

    NET_DVR_VOD_PARA vodPara;
    std::memset(&vodPara, 0, sizeof(NET_DVR_VOD_PARA));
    vodPara.dwSize = sizeof(NET_DVR_VOD_PARA);
    vodPara.struIDInfo.dwChannel = m_realSdkChannel;
    vodPara.struBeginTime = startTime;
    vodPara.struEndTime = stopTime;
    vodPara.hWnd = 0;
    vodPara.byStreamType = 0; // 0-main stream
    vodPara.byDrawFrame = 0;

    LONG playHandle = NET_DVR_PlayBackByTime_V40(m_lUserID, &vodPara);
    if (playHandle < 0) {
        DWORD err = NET_DVR_GetLastError();
        qWarning() << "[HikArchive] PlayBackByTime FAILED. Error:" << err << "Channel used:" << m_realSdkChannel;
        
        // Auto-recovery: Force a shared logout, recreate session and retry
        qDebug() << "[HikArchive] Attempting to force shared relogin and retry playback...";
        LONG oldUserId = m_lUserID.exchange(-1);
        if (oldUserId >= 0) {
            if (HikvisionManager::instance()) {
                HikvisionManager::instance()->forceLogoutShared(ip);
            } else {
                NET_DVR_Logout(oldUserId);
            }
        }
        
        if (!ensureLogin(ip, port, user, pass)) {
            qWarning() << "[HikArchive] Retry login failed, aborting playback.";
            return;
        }

        vodPara.struIDInfo.dwChannel = m_realSdkChannel;
        qDebug() << "[HikArchive] Retry PlayBackByTime on new UserID:" << m_lUserID.load() << "and Channel:" << m_realSdkChannel;
        playHandle = NET_DVR_PlayBackByTime_V40(m_lUserID, &vodPara);
        if (playHandle < 0) {
            qWarning() << "[HikArchive] Retry PlayBackByTime FAILED. Error:" << NET_DVR_GetLastError();
            return;
        }
        qDebug() << "[HikArchive] Retry PlayBackByTime SUCCESS. Handle:" << playHandle;
    }
    qDebug() << "[HikArchive] PlayBackByTime SUCCESS. Handle:" << playHandle;

    // Allocate a free port for decoding
    LONG tempPort = -1;
    if (!PlayM4_GetPort(&tempPort)) {
        qWarning() << "[HikArchive] PlayM4_GetPort FAILED.";
        NET_DVR_StopPlayBack(playHandle);
        return;
    }
    qDebug() << "[HikArchive] PlayM4 port allocated:" << tempPort;

    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_lPlayHandle = playHandle;
        m_nPort = tempPort;
    }
    // The session is really open now; uncounted in cleanupPlayback().
    g_sdkStreams.fetch_add(1, std::memory_order_relaxed);

    if (!PlayM4_SetStreamOpenMode(tempPort, STREAME_FILE)) {
        qWarning() << "[HikArchive] PlayM4_SetStreamOpenMode FAILED.";
    }

    // Set network stream callback to pump data into the PlayM4 decoder
    if (!NET_DVR_SetPlayDataCallBack_V40(playHandle, PlayDataCallBack, this)) {
        DWORD err = NET_DVR_GetLastError();
        qWarning() << "[HikArchive] SetPlayDataCallBack_V40 FAILED. Error:" << err;
        cleanupPlayback();
        return;
    }
    qDebug() << "[HikArchive] PlayDataCallBack registered.";
    
    // Start playback control
    if (!NET_DVR_PlayBackControl_V40(playHandle, NET_DVR_PLAYSTART, nullptr, 0, nullptr, nullptr)) {
        DWORD err = NET_DVR_GetLastError();
        qWarning() << "[HikArchive] NET_DVR_PLAYSTART FAILED. Error:" << err;
        cleanupPlayback();
        return;
    }
    qDebug() << "[HikArchive] Playback STARTED successfully!";

    if (!NET_DVR_PlayBackControl_V40(playHandle, NET_DVR_PLAYSTARTAUDIO, nullptr, 0, nullptr, nullptr))
        qWarning() << "[HikArchive] NET_DVR_PLAYSTARTAUDIO FAILED. Error:" << NET_DVR_GetLastError();

    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_sysHeadReceived = false;
        m_isPlaying = true;
    }
    QMetaObject::invokeMethod(this, [this]() {
        emit playingChanged();
    }, Qt::QueuedConnection);
}

void HikvisionArchivePlayer::setPlaybackSpeed(int speedMultiplier)
{
    m_currentSpeedMultiplier = speedMultiplier;
    m_dropPlaybackSound.store(!archivePlaysSound(speedMultiplier));
    if (m_dropPlaybackSound.load())
        releasePlaybackSound();
    if (m_lPlayHandle < 0) return;

    QMetaObject::invokeMethod(m_worker, [this, speedMultiplier]() {
        LONG handle = m_lPlayHandle;
        LONG port = m_nPort;
        if (handle < 0) return;

        qDebug() << "[HikArchive] setPlaybackSpeed:" << speedMultiplier;

        // 1. Reset NVR speed to normal (always 1x first to clear any FAST/SLOW states)
        if (!NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYNORMAL, nullptr, 0, nullptr, nullptr)) {
            qWarning() << "[HikArchive] setPlaybackSpeed NORMAL failed:" << NET_DVR_GetLastError();
        }

        // 2. Reset PlayM4 speed to normal
        if (port != -1) {
            PlayM4_Play(port, 0);
        }

        // 3. Set the direction on the NVR stream and PlayM4 decoder
        if (speedMultiplier < 0) {
            if (!NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAY_REVERSE, nullptr, 0, nullptr, nullptr)) {
                qWarning() << "[HikArchive] NET_DVR_PLAY_REVERSE failed:" << NET_DVR_GetLastError();
            }
            // Keep decoding forward! The NVR will reverse and stream the frames sequentially.
            if (port != -1) {
                if (!PlayM4_Play(port, 0)) {
                    qWarning() << "[HikArchive] PlayM4_Play forward (for reverse) failed:" << PlayM4_GetLastError(port);
                }
            }
        } else {
            if (!NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAY_FORWARD, nullptr, 0, nullptr, nullptr)) {
                DWORD err = NET_DVR_GetLastError();
                if (err != 17) {
                    qWarning() << "[HikArchive] NET_DVR_PLAY_FORWARD failed:" << err;
                }
            }
            if (port != -1) {
                if (!PlayM4_Play(port, 0)) {
                    DWORD err = PlayM4_GetLastError(port);
                    if (err != 2) {
                        qWarning() << "[HikArchive] PlayM4_Play forward failed:" << err;
                    }
                }
            }
        }

        // 4. Apply step-by-step fast commands if speed multiplier is > 1
        int absSpeed = std::abs(speedMultiplier);
        // The recorder only doubles speed, and most stop at 4x. Extra steps
        // are applied to the local decoder so 6x and 8x stay distinct.
        int recorderSteps = 0;
        int decoderSteps = 0;
        if (absSpeed == 2) {
            recorderSteps = 1;
            decoderSteps = 1;
        } else if (absSpeed == 4) {
            recorderSteps = 2;
            decoderSteps = 2;
        } else if (absSpeed >= 6) {
            recorderSteps = 2;
            decoderSteps = 4;
        }
        for (int i = 0; i < recorderSteps; ++i) {
            if (!NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYFAST, nullptr, 0, nullptr, nullptr)) {
                DWORD err = NET_DVR_GetLastError();
                if (err != 17)
                    qWarning() << "[HikArchive] setPlaybackSpeed FAST step" << i << "failed:" << err;
            }
        }
        if (port != -1) {
            for (int i = 0; i < decoderSteps; ++i)
                PlayM4_Fast(port);
            // Play() above turns audio skipping back on. Turn decode back on.
            enableDecodedAudio(port);
        }
    }, Qt::QueuedConnection);
}

void HikvisionArchivePlayer::pause()
{
    if (m_lPlayHandle >= 0) {
        QMetaObject::invokeMethod(m_worker, [this]() {
            LONG handle = m_lPlayHandle;
            LONG port = m_nPort;
            if (handle >= 0) {
                if (port != -1) PlayM4_Pause(port, 1);
                NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYPAUSE, nullptr, 0, nullptr, nullptr);
                m_isPlaying = false;
                QMetaObject::invokeMethod(this, [this]() {
                    emit playingChanged();
                }, Qt::QueuedConnection);

                if (m_fps != 0) {
                    m_fps = 0;
                    m_fpsCounter = 0;
                    m_lastFpsTime = 0;
                    QMetaObject::invokeMethod(this, [this]() {
                        emit fpsChanged();
                    }, Qt::QueuedConnection);
                }
            }
        }, Qt::QueuedConnection);
    }
}

void HikvisionArchivePlayer::stepFrame()
{
    if (m_lPlayHandle < 0)
        return;

    QMetaObject::invokeMethod(m_worker, [this]() {
        LONG port = m_nPort;
        if (m_lPlayHandle < 0 && port == -1)
            return;

        if (m_isPlaying) {
            m_isPlaying = false;
            QMetaObject::invokeMethod(this, [this]() {
                emit playingChanged();
            }, Qt::QueuedConnection);
        }

        if (port == -1)
            return;

        if (m_refilling.load())
            return;

        if (PlayM4_OneByOne(port)) {
            m_stepping = true;
            return;
        }

        DWORD err = PlayM4_GetLastError(port);
        if (err == PLAYM4_NEED_MORE_DATA) {
            LONG handle = m_lPlayHandle;
            m_stepping = true;
            m_refilling = true;
            // Leave the decoder running until a real frame arrives. Stopping it
            // on the first callback drops that frame and makes the next click refill again.
            PlayM4_Play(port, 0);
            enableDecodedAudio(port);
            if (handle >= 0) {
                NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYRESTART, nullptr, 0, nullptr, nullptr);
                NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYNORMAL, nullptr, 0, nullptr, nullptr);
            }
            qWarning() << "[HikArchive] Frame step refilling from camera";
        } else {
            qWarning() << "[HikArchive] Frame step failed:" << err;
        }
    }, Qt::QueuedConnection);
}

void HikvisionArchivePlayer::resume()
{
    if (m_lPlayHandle >= 0) {
        const int speed = m_currentSpeedMultiplier == 0 ? 1 : m_currentSpeedMultiplier;
        QMetaObject::invokeMethod(m_worker, [this, speed]() {
            LONG handle = m_lPlayHandle;
            LONG port = m_nPort;
            if (handle >= 0) {
                if (port != -1) {
                    PlayM4_Pause(port, 0);
                    if (speed == 1)
                        PlayM4_Play(port, 0);
                    enableDecodedAudio(port);
                }
                NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYRESTART, nullptr, 0, nullptr, nullptr);
                if (speed == 1)
                    NET_DVR_PlayBackControl_V40(handle, NET_DVR_PLAYNORMAL, nullptr, 0, nullptr, nullptr);
                m_isPlaying = true;
                QMetaObject::invokeMethod(this, [this, speed]() {
                    emit playingChanged();
                    if (speed != 1)
                        setPlaybackSpeed(speed);
                }, Qt::QueuedConnection);
            }
        }, Qt::QueuedConnection);
    }
}

void HikvisionArchivePlayer::stop()
{
    qDebug() << "[HikArchive] stop() called from QML!";
    m_currentSpeedMultiplier = 1;
    m_dropPlaybackSound.store(false);
    QMetaObject::invokeMethod(m_worker, [this]() {
        cleanupPlayback();
    }, Qt::QueuedConnection);
}

void HikvisionArchivePlayer::setVolume(double volume)
{
    if (volume < 0.0) volume = 0.0;
    if (volume > 1.0) volume = 1.0;

    if (qFuzzyCompare(m_volume, volume)) return;

    m_volume = volume;
    emit volumeChanged();

    std::lock_guard<std::mutex> lock(m_audioMutex);
    if (m_audioOutput) {
        m_audioOutput->setVolume(m_muted ? 0.0 : m_volume);
    }
}

void HikvisionArchivePlayer::setMuted(bool muted)
{
    if (m_muted == muted) return;

    m_muted = muted;
    emit mutedChanged();

    std::lock_guard<std::mutex> lock(m_audioMutex);
    if (m_audioOutput) {
        m_audioOutput->setVolume(m_muted ? 0.0 : m_volume);
    }
}

bool HikvisionArchivePlayer::hasActiveStream() const
{
    return m_lPlayHandle >= 0;
}

bool HikvisionArchivePlayer::hasReceivedFrames() const
{
    std::lock_guard<std::mutex> lock(m_frameMutex);
    return m_current != nullptr;
}


static std::atomic<int> s_dataCallbackCount{0};
static std::atomic<int> s_decCallbackCount{0};

void HikvisionArchivePlayer::PlayDataCallBack(LONG lPlayHandle, DWORD dwDataType, BYTE *pBuffer, DWORD dwBufSize, void *pUser)
{
    g_networkBytesAccumulator.fetch_add(dwBufSize, std::memory_order_relaxed);

    HikvisionArchivePlayer* player = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_activePlayersMutex);
        if (s_activePlayers.find(static_cast<HikvisionArchivePlayer*>(pUser)) != s_activePlayers.end()) {
            player = static_cast<HikvisionArchivePlayer*>(pUser);
        }
    }

    if (!player) {
        return;
    }

    LONG activeHandle = -1;
    LONG activePort = -1;
    bool sysHeadReceived = false;
    bool isPlaying = false;
    uint64_t activeSessionId = 0;

    {
        std::lock_guard<std::mutex> lock(player->m_stateMutex);
        activeHandle = player->m_lPlayHandle.load();
        activePort = player->m_nPort.load();
        sysHeadReceived = player->m_sysHeadReceived.load();
        isPlaying = player->m_isPlaying;
        activeSessionId = player->m_playbackSessionId.load();
    }

    if (lPlayHandle != activeHandle || activeHandle < 0) {
        // Discard late data from a previously stopped session to prevent stream/decoder corruption
        return;
    }

    int count = ++s_dataCallbackCount;
    if (count <= 5 || count % 100 == 0) {
        qDebug() << "[HikArchive] PlayDataCallBack #" << count
                 << "type=" << dwDataType << "size=" << dwBufSize
                 << "port=" << activePort;
    }

    if (dwDataType == NET_DVR_SYSHEAD) {
        if (player->m_playbackSessionId.load() != activeSessionId) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(player->m_stateMutex);
            player->m_sysHeadReceived = true;
        }
        player->m_vca.reset(); // the decoder's frame stamps start again from 0 with a new stream
        qDebug() << "[HikArchive] Got SYSHEAD (stream header), size=" << dwBufSize;

        if (activePort < 0) {
            qWarning() << "[HikArchive] SYSHEAD received but activePort is invalid!";
            return;
        }

        if (sysHeadReceived) {
            // The next recording file begins with a new header, and the camera
            // sends that file at 1x. The decoder is still open from the file
            // before, so it has to be closed before this header can be opened
            // and the selected speed put back.
            PlayM4_Stop(activePort);
            if (!PlayM4_CloseStream(activePort)) {
                qWarning() << "[HikArchive] PlayM4_CloseStream before the next file failed:"
                           << PlayM4_GetLastError(activePort);
            }
            if (!PlayM4_SetStreamOpenMode(activePort, STREAME_FILE)) {
                qWarning() << "[HikArchive] PlayM4_SetStreamOpenMode before the next file failed:"
                           << PlayM4_GetLastError(activePort);
            }
        }

        if (!PlayM4_OpenStream(activePort, pBuffer, dwBufSize, 4 * 1024 * 1024)) {
            DWORD playErr = PlayM4_GetLastError(activePort);
            qWarning() << "[HikArchive] PlayM4_OpenStream FAILED. PlayM4 error:" << playErr;
            return;
        }
        qDebug() << "[HikArchive] PlayM4_OpenStream OK";

        if (!PlayM4_SetDisplayBuf(activePort, 15)) {
            qWarning() << "[HikArchive] PlayM4_SetDisplayBuf FAILED. PlayM4 error:" << PlayM4_GetLastError(activePort);
        } else {
            qDebug() << "[HikArchive] PlayM4_SetDisplayBuf (15 frames) OK";
        }
        
        // Register this instance in port map
        {
            std::lock_guard<std::mutex> lock(s_portMapMutex);
            s_portMap[activePort] = player;
        }

        if (!PlayM4_SetDecCallBack(activePort, DecCallBack)) {
            DWORD playErr = PlayM4_GetLastError(activePort);
            qWarning() << "[HikArchive] PlayM4_SetDecCallBack FAILED. PlayM4 error:" << playErr;
        } else {
            qDebug() << "[HikArchive] PlayM4_SetDecCallBack OK";
        }
        
        if (!PlayM4_Play(activePort, 0)) {
            DWORD playErr = PlayM4_GetLastError(activePort);
            qWarning() << "[HikArchive] PlayM4_Play FAILED. PlayM4 error:" << playErr;
        } else {
            qDebug() << "[HikArchive] PlayM4_Play OK - decoder started!";

            // Restore playback speed if it's not 1x
            if (player->m_currentSpeedMultiplier != 1) {
                qDebug() << "[HikArchive] Restoring playback speed to:" << player->m_currentSpeedMultiplier;
                player->setPlaybackSpeed(player->m_currentSpeedMultiplier);
            }
            
            // Decoded PCM is played by QAudioOutput, which follows mute and volume.
            // Do not call PlayM4_PlaySound: it opens one process-wide device that
            // SetVolume(0) does not silence. Play() has just told the demuxer to
            // skip audio; enableDecodedAudio turns that skip off without the device.
            enableDecodedAudio(activePort);
            bool audioCallbackRegistered = PlayM4_SetAudioCallBack(activePort, AudioCallBack, reinterpret_cast<long>(player));

            if (audioCallbackRegistered) {
                qDebug() << "[HikArchive] PlayM4_SetAudioCallBack registered OK on port" << activePort;
            } else {
                qDebug() << "[HikArchive] PlayM4_SetAudioCallBack failed with error" << PlayM4_GetLastError(activePort)
                         << "- audio will be intercepted and decoded via DecCallBack instead.";
            }
        }
    } else if (dwDataType == NET_DVR_STREAMDATA) {
        if (!sysHeadReceived) {
            return; // Ignore late data from a previous stopped playback session
        }
        if (activePort < 0) {
            return;
        }
        // Always read the smart data, even while the overlay is hidden: the box timing is taken from the
        // first video frame of the stream, so skipping data here would leave the boxes out of step
        // (and never shown) after the overlay is switched back on.
        player->m_vca.feed(pBuffer, static_cast<int>(dwBufSize));
        int retryCount = 0;
        while (!PlayM4_InputData(activePort, pBuffer, dwBufSize)) {
            LONG currentHandle = -1;
            LONG currentPort = -1;
            bool currentIsPlaying = false;
            uint64_t currentSessionId = 0;
            {
                std::lock_guard<std::mutex> lock(player->m_stateMutex);
                currentHandle = player->m_lPlayHandle.load();
                currentPort = player->m_nPort.load();
                currentIsPlaying = player->m_isPlaying;
                currentSessionId = player->m_playbackSessionId.load();
            }
        if (currentHandle != activeHandle || currentPort != activePort || currentSessionId != activeSessionId) {
                break;
            }
            DWORD playErr = PlayM4_GetLastError(activePort);
            if (playErr == 11) { // PLAYM4_BUF_OVER
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                retryCount++;
                if (retryCount % 200 == 0) {
                    qDebug() << "[HikArchive] PlayM4_InputData buffer full, retrying..." << retryCount;
                }
                continue;
            }
            if (count <= 5 || count % 500 == 0) {
                qDebug() << "[HikArchive] PlayM4_InputData failed at #" << count << "PlayM4 error:" << playErr << "Retries:" << retryCount;
            }
            break;
        }
    } else {
        qDebug() << "[HikArchive] PlayDataCallBack unknown type:" << dwDataType;
    }
}

// In Linux 64-bit GCC, 'long' is 64-bit, but Hikvision SDK was compiled with 32-bit fields!
// We must read it as an array of 32-bit ints.
struct FRAME_INFO_32 {
    int32_t nWidth;
    int32_t nHeight;
    int32_t nStamp;
    int32_t nType;
    int32_t nFrameRate;
    uint32_t dwFrameNum;
};

void HikvisionArchivePlayer::DecCallBack(long nPort, char *pBuf, long nSize, FRAME_INFO *pFrameInfo, long nReserved1, long nReserved2)
{
    Q_UNUSED(nReserved1);
    Q_UNUSED(nReserved2);

    HikvisionArchivePlayer* player = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_portMapMutex);
        auto it = s_portMap.find(nPort);
        if (it != s_portMap.end()) {
            player = it->second;
        }
    }

    if (player) {
        std::lock_guard<std::mutex> lock(s_activePlayersMutex);
        if (s_activePlayers.find(player) == s_activePlayers.end()) {
            player = nullptr;
        }
    }

    if (!player || !pFrameInfo) return;

    FRAME_INFO_32* info = reinterpret_cast<FRAME_INFO_32*>(pFrameInfo);

    int count = ++s_decCallbackCount;
    if (count <= 3 || count % 100 == 0) {
        qDebug() << "[HikArchive] DecCallBack #" << count
                 << "type=" << info->nType
                 << "size=" << nSize
                 << "w=" << info->nWidth
                 << "h=" << info->nHeight
                 << "rate=" << info->nFrameRate;
    }

    uint64_t activeSessionId = player->m_playbackSessionId.load();
    const uint64_t clockEpoch = player->m_clockEpoch.load();

    if (info->nType == T_YV12) {

        int width = info->nWidth;
        int height = info->nHeight;
        const ArchiveYv12Layout layout = archiveYv12Layout(width, height, int(nSize));
        if (!layout.ok) {
            qWarning() << "[HikArchive] DecCallBack: invalid frame dimensions w=" << width << "h=" << height << "size=" << nSize;
            return;
        }

        if (player->m_stepping.load()) {
            const bool refilled = player->m_refilling.load();
            player->m_stepping = false;
            player->m_refilling = false;
            // The refill started the stream so one frame could arrive. Stop there.
            if (refilled) {
                QMetaObject::invokeMethod(player, [player]() {
                    player->pause();
                }, Qt::QueuedConnection);
            }
        }

        // Keep the packed frame. The picture is drawn from these bytes, so they are not
        // walked into a color image on the processor.
        const int need = layout.yBytes + layout.chromaBytes * 2;
        std::shared_ptr<ArchivePicture> frame = player->acquirePicture(need);
        if (!frame)
            return;
        std::memcpy(frame->yv12.data(), pBuf, size_t(need));
        frame->width = width;
        frame->height = height;
        frame->stampMs = info->nStamp;
        frame->session = activeSessionId;
        frame->clockEpoch = clockEpoch;
        player->submitFrame(frame);
    }
    else if (info->nType == T_AUDIO16) {
        if (nSize <= 0 || nSize > 1024 * 1024) {
            return; // Safety guard against invalid/corrupt audio frames
        }
        if (player->m_guiPendingTasks.load() >= 15) {
            return; // Drop audio frames if GUI is frozen to prevent memory expansion
        }

        const ArchiveAudioDecision decision = archiveAudioDecision(
            static_cast<int>(info->nFrameRate), static_cast<int>(info->nWidth), static_cast<int>(nSize),
            true, info->nStamp, player->m_lastAudioStamp.load());
        if (decision.readStamp)
            player->m_lastAudioStamp.exchange(info->nStamp);
        const int sampleRate = decision.sampleRate;

        if (sampleRate <= 0) {
            return; // Ignore unrecognized or highly jittery/unstable rates
        }
        if (player->m_dropPlaybackSound.load())
            return;

        QByteArray rawData(pBuf, nSize);
        QPointer<HikvisionArchivePlayer> pPlayer = player;
        QMetaObject::invokeMethod(player, [pPlayer, rawData, sampleRate, activeSessionId]() {
            if (!pPlayer) return;
            if (pPlayer->m_playbackSessionId.load() != activeSessionId) return;
            if (pPlayer->m_dropPlaybackSound.load())
                return;

            pPlayer->initAudioOutput(sampleRate, 1, activeSessionId);

            std::lock_guard<std::mutex> lock(pPlayer->m_audioMutex);
            if (pPlayer->m_audioOutputDevice && !pPlayer->m_muted) {
                int outRate = pPlayer->m_audioFormat.sampleRate();
                int outChannels = pPlayer->m_audioFormat.channelCount();

                QByteArray resampled = resampleAudio(rawData.constData(), rawData.size(), sampleRate, outRate, outChannels);
                if (!resampled.isEmpty()) {
                    pPlayer->m_audioOutputDevice->write(resampled);
                }
            }
        }, Qt::QueuedConnection);
    }
    else if (info->nType == T_AUDIO8) {
        if (nSize <= 0 || nSize > 1024 * 1024) {
            return; // Safety guard against invalid/corrupt audio frames
        }
        if (player->m_guiPendingTasks.load() >= 15) {
            return; // Drop audio frames if GUI is frozen to prevent memory expansion
        }

        const ArchiveAudioDecision decision = archiveAudioDecision(
            static_cast<int>(info->nFrameRate), static_cast<int>(info->nWidth), static_cast<int>(nSize),
            false, info->nStamp, player->m_lastAudioStamp.load());
        if (decision.readStamp)
            player->m_lastAudioStamp.exchange(info->nStamp);
        const int sampleRate = decision.sampleRate;

        if (sampleRate <= 0) {
            return; // Ignore unrecognized or highly jittery/unstable rates
        }
        if (player->m_dropPlaybackSound.load())
            return;

        QByteArray rawData;
        rawData.resize(nSize * 2);
        int16_t* dst = reinterpret_cast<int16_t*>(rawData.data());
        const uint8_t* src = reinterpret_cast<const uint8_t*>(pBuf);
        for (int i = 0; i < nSize; ++i) {
            dst[i] = static_cast<int16_t>((static_cast<int>(src[i]) - 128) * 256);
        }

        QPointer<HikvisionArchivePlayer> pPlayer = player;
        QMetaObject::invokeMethod(player, [pPlayer, rawData, sampleRate, activeSessionId]() {
            if (!pPlayer) return;
            if (pPlayer->m_playbackSessionId.load() != activeSessionId) return;
            if (pPlayer->m_dropPlaybackSound.load())
                return;

            pPlayer->initAudioOutput(sampleRate, 1, activeSessionId);

            std::lock_guard<std::mutex> lock(pPlayer->m_audioMutex);
            if (pPlayer->m_audioOutputDevice && !pPlayer->m_muted) {
                int outRate = pPlayer->m_audioFormat.sampleRate();
                int outChannels = pPlayer->m_audioFormat.channelCount();

                QByteArray resampled = resampleAudio(rawData.constData(), rawData.size(), sampleRate, outRate, outChannels);
                if (!resampled.isEmpty()) {
                    pPlayer->m_audioOutputDevice->write(resampled);
                }
            }
        }, Qt::QueuedConnection);
    }
}

void HikvisionArchivePlayer::setPlayerStatusMessage(const QString &msg)
{
    if (m_playerStatusMessage == msg)
        return;
    m_playerStatusMessage = msg;
    if (m_status)
        static_cast<ArchiveStatusItem *>(m_status)->setText(msg);
    emit playerStatusMessageChanged();
}

std::shared_ptr<ArchivePicture> HikvisionArchivePlayer::acquirePicture(int bytes)
{
    std::lock_guard<std::mutex> lock(m_poolMutex);
    for (const std::shared_ptr<ArchivePicture> &picture : m_picturePool) {
        if (picture.use_count() == 1) {
            picture->yv12.resize(bytes);
            return picture;
        }
    }
    // The frame on screen, the one waiting, and the one the graphics chip is still
    // reading account for three buffers. A fourth lets the callback keep the newest.
    if (m_picturePool.size() >= 4)
        return {};
    auto picture = std::make_shared<ArchivePicture>();
    picture->yv12.resize(bytes);
    m_picturePool.push_back(picture);
    return picture;
}

void HikvisionArchivePlayer::submitFrame(const std::shared_ptr<ArchivePicture> &frame)
{
    if (!frame || frame->session != m_playbackSessionId.load())
        return;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_incoming = frame;
    }
    if (!m_presentQueued.exchange(true)) {
        QMetaObject::invokeMethod(this, [this]() { deliverFrame(); }, Qt::QueuedConnection);
    }
}

void HikvisionArchivePlayer::deliverFrame()
{
    m_presentQueued.store(false);
    std::shared_ptr<ArchivePicture> frame;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        frame = std::move(m_incoming);
    }
    if (!frame || frame->session != m_playbackSessionId.load())
        return;

    bool sizeChanged = false;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        if (!archiveFrameShouldShow(m_currentSpeedMultiplier, m_shownStampMs, frame->stampMs))
            return;
        sizeChanged = !m_current || m_current->width != frame->width || m_current->height != frame->height;
        m_current = frame;
        m_shownStampMs = frame->stampMs;
        if (frame->clockEpoch == m_clockEpoch.load())
            m_displayedClockEpoch.store(frame->clockEpoch);
    }
    if (m_status)
        m_status->setVisible(false);
    if (sizeChanged)
        emit videoSizeChanged();

    m_fpsCounter++;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (m_lastFpsTime == 0)
        m_lastFpsTime = nowMs;
    const qint64 elapsedMs = nowMs - m_lastFpsTime;
    if (elapsedMs >= 1000) {
        const int calculatedFps = qRound(m_fpsCounter * 1000.0 / elapsedMs);
        if (m_fps != calculatedFps) {
            m_fps = calculatedFps;
            emit fpsChanged();
        }
        m_fpsCounter = 0;
        m_lastFpsTime = nowMs;
    }
    update();
}

void HikvisionArchivePlayer::clearPicture()
{
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_current.reset();
        m_incoming.reset();
        m_shownStampMs = -1;
    }
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            if (m_status)
                m_status->setVisible(true);
            update();
        }, Qt::QueuedConnection);
        return;
    }
    if (m_status)
        m_status->setVisible(true);
    update();
}

void HikvisionArchivePlayer::geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChanged(newGeometry, oldGeometry);
    if (m_status)
        m_status->setSize(newGeometry.size());
    update();
}

QSGNode *HikvisionArchivePlayer::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *scene = dynamic_cast<ArchiveScene *>(oldNode);
    if (!scene) {
        delete oldNode;
        scene = new ArchiveScene;
    }
    const QRectF itemRect(0, 0, width(), height());
    if (!scene->m_black) {
        scene->m_black = new QSGSimpleRectNode(itemRect, Qt::black);
        scene->appendChildNode(scene->m_black);
    } else {
        scene->m_black->setRect(itemRect);
    }

    std::shared_ptr<ArchivePicture> frame;
    qint64 stampMs = -1;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        frame = m_current;
        stampMs = m_shownStampMs;
    }
    ArchiveVideoRect placed;
    if (frame)
        placed = archiveVideoRect(itemRect.width(), itemRect.height(), frame->width, frame->height);
    const QRectF videoRect(placed.x, placed.y, placed.width, placed.height);

    if (scene->m_picture)
        scene->removeChildNode(scene->m_picture);
    scene->m_picture = updateArchivePictureNode(scene->m_picture, window(), this, videoRect, frame);
    if (scene->m_picture)
        scene->appendChildNode(scene->m_picture);

    if (scene->m_vca) {
        scene->removeChildNode(scene->m_vca);
        deleteSceneNode(scene->m_vca);
        scene->m_vca = nullptr;
    }
    if (frame && m_showVca.load() && videoRect.width() >= 1.0 && videoRect.height() >= 1.0) {
        HikVcaDecoder::Sample sample;
        const bool have = m_vca.sampleAt(stampMs, kVcaHoldMs, &sample);
        const QVector<HikVcaDecoder::Rule> rules = m_vca.rules();
        const QVector<HikVcaDecoder::Target> targets = have ? sample.targets : QVector<HikVcaDecoder::Target>();
        const QVector<quint32> alarmRules = have ? sample.alarmRules : QVector<quint32>();
        if (!rules.isEmpty() || !targets.isEmpty()) {
            auto toView = [&videoRect](const QPointF &pt) {
                return QPointF(videoRect.x() + pt.x() * videoRect.width(), videoRect.y() + pt.y() * videoRect.height());
            };
            const qreal lineWidth = std::max<qreal>(1.0, videoRect.height() / 540.0);
            auto *vca = new QSGNode;
            for (int pass = 0; pass < 2; ++pass) {
                const bool alarmPass = pass == 1;
                for (const HikVcaDecoder::Rule &rule : rules) {
                    if (alarmRules.contains(rule.id) != alarmPass)
                        continue;
                    QVector<QPointF> points;
                    for (const QPointF &pt : rule.points)
                        points.append(toView(pt));
                    if (QSGGeometryNode *outline = archiveFrameNode(points, rule.polygon && points.size() >= 3, lineWidth,
                            alarmPass ? QColor(255, 0, 0) : QColor(0, 0, 255)))
                        vca->appendChildNode(outline);
                }
            }
            for (const HikVcaDecoder::Target &target : targets) {
                const QRectF box(toView(target.rect.topLeft()), toView(target.rect.bottomRight()));
                const QVector<QPointF> corners = { box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft() };
                const QColor ink = target.alarm ? QColor(255, 0, 0) : QColor(0, 255, 0);
                if (QSGGeometryNode *outline = archiveFrameNode(corners, true, lineWidth, ink))
                    vca->appendChildNode(outline);
                if (QSGNode *name = vcaTargetNameNode(window(), target.type, ink, box, videoRect.height()))
                    vca->appendChildNode(name);
            }
            if (vca->childCount() == 0) {
                delete vca;
            } else {
                scene->m_vca = vca;
                scene->appendChildNode(scene->m_vca);
            }
        }
    }
    return scene;
}

int HikvisionArchivePlayer::videoWidth() const
{
    std::lock_guard<std::mutex> lock(m_frameMutex);
    return m_current ? m_current->width : 0;
}

int HikvisionArchivePlayer::videoHeight() const
{
    std::lock_guard<std::mutex> lock(m_frameMutex);
    return m_current ? m_current->height : 0;
}

bool HikvisionArchivePlayer::saveCurrentFrame(const QString &path) const
{
    QByteArray yv12;
    int width = 0;
    int height = 0;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        if (!m_current)
            return false;
        yv12 = m_current->yv12;
        width = m_current->width;
        height = m_current->height;
    }
    const QImage image = archiveYuvToRgb(yv12, width, height);
    if (image.isNull())
        return false;
    return image.save(path, "JPG", 98);
}

qint64 HikvisionArchivePlayer::currentFrameTimeMs() const
{
    // No picture from the seek that is in progress yet. The decoder may still
    // be showing the previous one, and that time is not the playhead.
    if (m_displayedClockEpoch.load() != m_clockEpoch.load())
        return -1;
    LONG port = m_nPort.load();
    if (port < 0) {
        return -1;
    }
    PLAYM4_SYSTEM_TIME t;
    std::memset(&t, 0, sizeof(t));
    if (!PlayM4_GetSystemTime(port, &t) || t.dwYear < 2000) {
        return -1;
    }
    QDateTime dt(QDate(static_cast<int>(t.dwYear), static_cast<int>(t.dwMon), static_cast<int>(t.dwDay)),
                 QTime(static_cast<int>(t.dwHour), static_cast<int>(t.dwMin), static_cast<int>(t.dwSec), static_cast<int>(t.dwMs)),
                 Qt::LocalTime);
    return dt.isValid() ? dt.toMSecsSinceEpoch() : -1;
}

void HikvisionArchivePlayer::releasePlaybackSound()
{
    if (QThread::currentThread() != qApp->thread()) {
        QMetaObject::invokeMethod(this, [this]() {
            releasePlaybackSound();
        }, Qt::QueuedConnection);
        return;
    }

    std::lock_guard<std::mutex> lock(m_audioMutex);
    if (!m_audioOutput)
        return;
    m_audioOutput->stop();
    m_audioOutput->deleteLater();
    m_audioOutput = nullptr;
    m_audioOutputDevice = nullptr;
}

void HikvisionArchivePlayer::initAudioOutput(int sampleRate, int channels, uint64_t sessionId)
{
    if (QThread::currentThread() != qApp->thread()) {
        QMetaObject::invokeMethod(this, [this, sampleRate, channels, sessionId]() {
            this->initAudioOutput(sampleRate, channels, sessionId);
        }, Qt::QueuedConnection);
        return;
    }

    if (m_playbackSessionId.load() != sessionId) {
        return;
    }

    // Sanity checks: reject invalid audio parameters from corrupted cameras to prevent crashes
    if (sampleRate < 4000 || sampleRate > 192000 || channels <= 0 || channels > 8) {
        qWarning() << "[HikArchive] initAudioOutput: Rejected unsupported audio parameters, sampleRate=" 
                   << sampleRate << "channels=" << channels;
        return;
    }

    if (sampleRate == m_lastProposedSampleRate) {
        m_sampleRateConsecutiveCount++;
    } else {
        m_lastProposedSampleRate = sampleRate;
        m_sampleRateConsecutiveCount = 1;
    }

    if (m_sampleRateConsecutiveCount < 5) {
        return; // Wait for stable rate estimate
    }

    std::lock_guard<std::mutex> lock(m_audioMutex);
    if (m_audioOutput) {
        const bool sameRate = m_audioFormat.sampleRate() == sampleRate
            && m_audioFormat.channelCount() == channels;
        const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_lastAudioInitTime;
        // An open device at this rate stays. A failed start, or a rate change, waits out the gap.
        if (!retryArchiveAudioStart(true, m_audioOutputDevice != nullptr, sameRate, elapsed))
            return;

        m_audioOutput->stop();
        m_audioOutput->deleteLater();
        m_audioOutput = nullptr;
        m_audioOutputDevice = nullptr;
    }

    m_lastAudioInitTime = QDateTime::currentMSecsSinceEpoch();

    m_audioFormat.setSampleRate(sampleRate);
    m_audioFormat.setChannelCount(channels);
    m_audioFormat.setSampleSize(16);
    m_audioFormat.setCodec("audio/pcm");
    m_audioFormat.setByteOrder(QAudioFormat::LittleEndian);
    m_audioFormat.setSampleType(QAudioFormat::SignedInt);

    QAudioDeviceInfo defaultDeviceInfo = QAudioDeviceInfo::defaultOutputDevice();
    if (defaultDeviceInfo.isNull()) {
        qWarning() << "[HikArchive] No default audio output device found! Audio will be muted.";
        return;
    }

    qDebug() << "[HikArchive] Default audio device:" << defaultDeviceInfo.deviceName();
    if (!defaultDeviceInfo.isFormatSupported(m_audioFormat)) {
        qWarning() << "[HikArchive] Requested audio format not supported, using nearest format.";
        m_audioFormat = defaultDeviceInfo.nearestFormat(m_audioFormat);
        qDebug() << "[HikArchive] Nearest format chosen: sampleRate=" << m_audioFormat.sampleRate()
                 << "channels=" << m_audioFormat.channelCount()
                 << "sampleSize=" << m_audioFormat.sampleSize()
                 << "codec=" << m_audioFormat.codec();
    }

    m_audioOutput = new QAudioOutput(defaultDeviceInfo, m_audioFormat, nullptr);
    m_audioOutput->setBufferSize(64000); // 64KB buffer to handle network jitter
    m_audioOutput->setVolume(m_muted ? 0.0 : m_volume);

    connect(m_audioOutput, &QAudioOutput::stateChanged, this, [this](QAudio::State state) {
        if (m_audioOutput) {
            qDebug() << "[HikArchive] QAudioOutput state changed to:" << state << "Error:" << m_audioOutput->error();
        }
    });

    m_audioOutputDevice = m_audioOutput->start();
    if (!m_audioOutputDevice) {
        if (m_audioOutput) {
            qWarning() << "[HikArchive] Failed to start QAudioOutput! Error:" << m_audioOutput->error();
        }
    } else {
        qDebug() << "[HikArchive] QAudioOutput started successfully with state:" << m_audioOutput->state()
                 << "bufferSize=" << m_audioOutput->bufferSize();
    }
}

void HikvisionArchivePlayer::AudioCallBack(long nPort, char * pAudioBuf, long nSize, long nStamp, long nType, long nUser)
{
    Q_UNUSED(nPort); Q_UNUSED(nStamp);
    HikvisionArchivePlayer* player = reinterpret_cast<HikvisionArchivePlayer*>(nUser);
    if (!player) return;

    {
        std::lock_guard<std::mutex> lock(s_activePlayersMutex);
        if (s_activePlayers.find(player) == s_activePlayers.end()) return;
    }

    if (player->m_nPort.load() != nPort) return;

    // G.722.1 (0x7001) uses 16000Hz, other codecs typically use 8000Hz (G.711, G.726, etc)
    int sampleRate = (nType == 0x7001) ? 16000 : 8000;
    uint64_t activeSessionId = player->m_playbackSessionId.load();
    if (player->m_dropPlaybackSound.load())
        return;

    QByteArray rawData(pAudioBuf, nSize);
    QPointer<HikvisionArchivePlayer> pPlayer = player;

    QMetaObject::invokeMethod(player, [pPlayer, rawData, sampleRate, activeSessionId]() {
        if (!pPlayer) return;
        if (pPlayer->m_playbackSessionId.load() != activeSessionId) return;
        if (pPlayer->m_dropPlaybackSound.load())
            return;

        pPlayer->initAudioOutput(sampleRate, 1, activeSessionId);

        std::lock_guard<std::mutex> lock(pPlayer->m_audioMutex);
        if (pPlayer->m_audioOutputDevice && !pPlayer->m_muted) {
            int outRate = pPlayer->m_audioFormat.sampleRate();
            int outChannels = pPlayer->m_audioFormat.channelCount();

            QByteArray resampled = resampleAudio(rawData.constData(), rawData.size(), sampleRate, outRate, outChannels);
            if (!resampled.isEmpty()) {
                pPlayer->m_audioOutputDevice->write(resampled);
            }
        }
    }, Qt::QueuedConnection);
}

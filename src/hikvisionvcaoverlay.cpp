#include "hikvisionvcaoverlay.h"
#include "hikvisionmanager.h"
#include "loginguard.h"

#include <QSGGeometryNode>
#include <QSGFlatColorMaterial>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QAuthenticator>
#include <QUrl>
#include <cmath>
#include <QPointer>
#include <QThread>
#include <QCoreApplication>
#include <QDebug>
#include <thread>

extern std::atomic<int> g_sdkStreams; // defined in qmlavdemuxer.cpp: open SDK sessions, for the statistics panel
extern std::atomic<qint64> g_networkBytesAccumulator; // network statistics

namespace {
constexpr int kLiveHoldMs = 1200;   // a box with no newer report fades out after this (live reports are ~4/s)
constexpr int kRetryMs = 15000;     // after a failed connection
constexpr int kStreamSub = 1;       // the sub-stream carries the same smart data at a fraction of the bytes
constexpr int kPageTimeoutMs = 8000;
// The same pages the event reader uses. One channel, and one page at a time.
const char *const kSavedRulePaths[] = {
    "/ISAPI/Smart/FieldDetection/%1",
    "/ISAPI/Smart/LineDetection/%1",
    "/ISAPI/Smart/regionEntrance/%1",
    "/ISAPI/Smart/regionExit/%1",
    "/ISAPI/Smart/RegionExiting/%1",
};
constexpr int kSavedRulePages = int(sizeof(kSavedRulePaths) / sizeof(kSavedRulePaths[0]));
}

// One SDK live connection. The SDK's data callback holds a raw pointer to it, so it is kept alive (and
// told it is closed) until NET_DVR_StopRealPlay has returned; only then is the last reference dropped.
struct HikvisionVcaOverlay::Link : std::enable_shared_from_this<HikvisionVcaOverlay::Link> {
    HikVcaDecoder decoder;
    std::atomic<bool> closed{false};
    std::atomic<bool> notifyPending{false};
    std::mutex ownerMutex;               // owner is cleared on the GUI thread and read in the SDK callback
    QPointer<HikvisionVcaOverlay> owner;
    QString ip;
    std::atomic<LONG> userId{-1};
    std::atomic<LONG> handle{-1};
    std::mutex stopMutex; // the connect and stop threads both may close the connection; only one does
};

HikvisionVcaOverlay::HikvisionVcaOverlay(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(QQuickItem::ItemHasContents, true);
    setAcceptedMouseButtons(Qt::NoButton);
    m_retry.setSingleShot(true);
    m_retry.setInterval(kRetryMs);
    connect(&m_retry, &QTimer::timeout, this, [this]() { if (m_active && !m_link && needLive()) start(); });
    m_refresh.setInterval(30000);
    connect(&m_refresh, &QTimer::timeout, this, [this]() { fetchSaved(); });
    m_net = new QNetworkAccessManager(this);
    connect(m_net, &QNetworkAccessManager::authenticationRequired, this,
            [](QNetworkReply *reply, QAuthenticator *auth) {
        if (reply->property("authTried").toBool()) {
            reply->setProperty("vcaRefused", true);
            reply->abort();
            return;
        }
        reply->setProperty("authTried", true);
        auth->setUser(reply->property("vcaUser").toString());
        auth->setPassword(reply->property("vcaPass").toString());
    });
    m_frame.setInterval(40);
    m_follow.setInterval(250);
    connect(&m_follow, &QTimer::timeout, this, [this]() {
        if (!m_showTargets || !m_link)
            return;
        const qint64 before = m_lastReportMs;
        syncReportClock();
        if (m_lastReportMs != before)
            update();
    });
    connect(&m_frame, &QTimer::timeout, this, [this]() {
        update();
        // The box only moves while it glides to the newest report. Once it has arrived, nothing
        // changes until the next report, or until the hold ends and the box is dropped.
        if (!m_link || m_sinceReport.elapsed() > m_reportGapMs) {
            m_frame.stop();
            scheduleFade();
        }
    });
}

bool HikvisionVcaOverlay::targetIsMoving() const
{
    if (!m_link || m_lastReportMs < 0)
        return false;
    const QVector<HikVcaDecoder::Track> list = m_link->decoder.tracks(m_lastReportMs, kLiveHoldMs, nullptr);
    for (const HikVcaDecoder::Track &tr : list) {
        if (tr.previousMs >= 0 && tr.lastMs > tr.previousMs && tr.previous != tr.target.rect)
            return true;
    }
    return false;
}

void HikvisionVcaOverlay::scheduleFade()
{
    if (!m_link || !m_sinceReport.isValid())
        return;
    const int left = kLiveHoldMs - int(m_sinceReport.elapsed());
    if (left > 0)
        QTimer::singleShot(left + 20, this, [this]() { update(); });
}

HikvisionVcaOverlay::~HikvisionVcaOverlay()
{
    stop();
}

void HikvisionVcaOverlay::setRecorderIp(const QString &v) { if (m_ip != v) { m_ip = v; emit settingsChanged(); restart(); } }
void HikvisionVcaOverlay::setPort(int v) { if (m_port != v) { m_port = v; emit settingsChanged(); restart(); } }
void HikvisionVcaOverlay::setUsername(const QString &v) { if (m_user != v) { m_user = v; emit settingsChanged(); restart(); } }
void HikvisionVcaOverlay::setPassword(const QString &v) { if (m_pass != v) { m_pass = v; emit settingsChanged(); restart(); } }
void HikvisionVcaOverlay::setChannelId(int v) { if (m_channel != v) { m_channel = v; emit settingsChanged(); restart(); } }

void HikvisionVcaOverlay::setActive(bool v)
{
    if (m_active == v)
        return;
    m_active = v;
    emit activeChanged();
    restart();
    update();
}

void HikvisionVcaOverlay::setShowRules(bool v)
{
    if (m_showRules == v)
        return;
    m_showRules = v;
    emit drawChanged();
    syncLive();
    update();
}

bool HikvisionVcaOverlay::needLive() const
{
    return m_showTargets || (m_showRules && !m_rulesFromRecorder);
}

void HikvisionVcaOverlay::syncLive()
{
    if (!m_active)
        return;
    if (m_link && !needLive())
        stop();
    else if (!m_link && needLive())
        start();
}

void HikvisionVcaOverlay::setRulesFromRecorder(bool v)
{
    if (m_rulesFromRecorder == v)
        return;
    m_rulesFromRecorder = v;
    if (!v) {
        ++m_fetchGen;
        m_fetchLeft = 0;
        m_fetchBodies.clear();
        m_saved.clear();
        m_refresh.stop();
    }
    syncLive();
    if (m_rulesFromRecorder && m_active)
        fetchSaved();
    emit drawChanged();
    update();
}

void HikvisionVcaOverlay::setHttpPort(int v)
{
    const int port = v > 0 ? v : 80;
    if (m_httpPort == port)
        return;
    m_httpPort = port;
    emit settingsChanged();
    if (!(m_rulesFromRecorder && m_active))
        return;
    // Drop a read that already left, so the new port is the one that is drawn.
    ++m_fetchGen;
    m_fetchLeft = 0;
    m_fetchBodies.clear();
    fetchSaved();
}
void HikvisionVcaOverlay::setShowTargets(bool v)
{
    if (m_showTargets == v)
        return;
    m_showTargets = v;
    emit drawChanged();
    if (v && m_link)
        m_follow.start();
    else if (!v)
        m_follow.stop();
    syncLive();
    update();
}
void HikvisionVcaOverlay::setVideoRect(const QRectF &r) { if (m_videoRect != r) { m_videoRect = r; emit drawChanged(); update(); } }

void HikvisionVcaOverlay::setStatus(const QString &s)
{
    if (m_status != s) {
        m_status = s;
        emit statusChanged();
    }
}

void HikvisionVcaOverlay::restart()
{
    stop();
    m_retry.stop();
    ++m_fetchGen;
    m_fetchLeft = 0;
    m_fetchBodies.clear();
    m_saved.clear();
    if (!m_active) {
        m_refresh.stop();
        return;
    }
    if (needLive())
        start();
    if (m_rulesFromRecorder)
        fetchSaved();
}

void HikvisionVcaOverlay::closeLink(const std::shared_ptr<Link> &link)
{
    std::lock_guard<std::mutex> lock(link->stopMutex);
    const LONG handle = link->handle.exchange(-1);
    if (handle >= 0) {
        NET_DVR_StopRealPlay(handle); // waits for a callback that is running
        g_sdkStreams.fetch_sub(1, std::memory_order_relaxed);
    }
    if (link->userId.exchange(-1) >= 0) {
        if (HikvisionManager *mgr = HikvisionManager::instance())
            mgr->logoutShared(link->ip);
    }
}

void HikvisionVcaOverlay::start()
{
    // Saved recorder lines are read over HTTP. They do not open the SDK connection.
    if (!needLive())
        return;
    // A blank password counts as a failed login and can lock a camera, so it is never sent.
    if (m_link || m_ip.isEmpty())
        return;
    if (m_user.isEmpty() || m_pass.isEmpty()) {
        qInfo() << "[VcaLive]" << m_ip << "no saved login for target boxes";
        setStatus(QStringLiteral("error"));
        return;
    }
    qInfo() << "[VcaLive]" << m_ip << "channel" << m_channel << "connecting for target boxes";
    auto link = std::make_shared<Link>();
    link->owner = this;
    link->ip = m_ip;
    m_link = link;
    m_lastReportMs = -1;
    setStatus(QStringLiteral("connecting"));

    // Login and NET_DVR_RealPlay_V40 can take seconds; they run off the GUI thread.
    const QString ip = m_ip, user = m_user, pass = m_pass;
    const int port = m_port > 0 ? m_port : 8000;
    const int channel = m_channel;
    std::thread([link, ip, port, user, pass, channel]() {
        NET_DVR_DEVICEINFO_V40 info;
        std::memset(&info, 0, sizeof(info));
        HikvisionManager *mgr = HikvisionManager::instance();
        bool ok = false;
        const LONG userId = mgr ? mgr->loginShared(ip, port, user, pass, info) : -1;
        if (userId >= 0) {
            link->userId = userId;
            // The logical channel to the SDK channel, as the archive player does.
            int sdkChannel = channel;
            const auto &d = info.struDeviceV30;
            if (d.byChanNum == 0 && d.byIPChanNum > 0)
                sdkChannel = channel + d.byStartDChan - 1;
            else if (d.byChanNum > 0 && channel > d.byChanNum)
                sdkChannel = d.byStartDChan + (channel - d.byChanNum) - 1;
            else if (d.byChanNum > 0)
                sdkChannel = channel + d.byStartChan - 1;
            if (!link->closed.load()) {
                NET_DVR_PREVIEWINFO preview;
                std::memset(&preview, 0, sizeof(preview));
                preview.lChannel = sdkChannel;
                preview.dwStreamType = kStreamSub;
                preview.dwLinkMode = 0; // TCP
                preview.hPlayWnd = 0;
                preview.bBlocked = FALSE;
                const LONG handle = NET_DVR_RealPlay_V40(userId, &preview, &HikvisionVcaOverlay::dataCallBack, link.get());
                if (handle >= 0) {
                    g_sdkStreams.fetch_add(1, std::memory_order_relaxed);
                    link->handle = handle;
                    ok = true;
                } else {
                    qWarning() << "[VcaLive]" << ip << "live smart data failed, SDK error" << NET_DVR_GetLastError();
                }
            }
        } else {
            qWarning() << "[VcaLive]" << ip << "login failed for live smart data";
        }
        if (!ok || link->closed.load())
            closeLink(link); // failed, or switched off while connecting
        QPointer<HikvisionVcaOverlay> owner;
        {
            std::lock_guard<std::mutex> lock(link->ownerMutex);
            owner = link->owner;
        }
        if (!owner)
            return;
        QMetaObject::invokeMethod(owner.data(), [owner, link, ok]() {
            HikvisionVcaOverlay *self = owner.data();
            if (!self || self->m_link != link)
                return;
            if (ok) {
                qInfo() << "[VcaLive]" << self->m_ip << "channel" << self->m_channel << "target boxes connected";
                self->setStatus(QStringLiteral("on"));
                if (self->m_showTargets)
                    self->m_follow.start();
            } else {
                self->m_link.reset();
                self->setStatus(QStringLiteral("error"));
                if (self->m_active)
                    self->m_retry.start();
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void HikvisionVcaOverlay::stop()
{
    m_frame.stop();
    m_follow.stop();
    if (!m_link)
        return;
    std::shared_ptr<Link> link = std::move(m_link);
    m_link.reset();
    link->closed = true;
    {
        std::lock_guard<std::mutex> lock(link->ownerMutex);
        link->owner = nullptr;
    }
    setStatus(QString());
    // NET_DVR_StopRealPlay waits for a running callback, so it is done off the GUI thread. If the connect
    // thread is still connecting, it closes the connection itself when it sees `closed`.
    std::thread([link]() { closeLink(link); }).detach();
    update();
}

void CALLBACK HikvisionVcaOverlay::dataCallBack(LONG handle, DWORD type, BYTE *buffer, DWORD size, void *user)
{
    Q_UNUSED(handle);
    auto *link = static_cast<Link *>(user);
    if (!link || link->closed.load())
        return;
    g_networkBytesAccumulator.fetch_add(size, std::memory_order_relaxed);
    if (type == NET_DVR_SYSHEAD) {
        link->decoder.reset();
        return;
    }
    if (type != NET_DVR_STREAMDATA || !buffer || size == 0)
        return;
    const qint64 before = link->decoder.latestMs();
    const quint64 rulesBefore = link->decoder.rulesSerial();
    link->decoder.feed(buffer, static_cast<int>(size));
    // Target reports move latestMs(). Rule lines do not, so a tile with lines on and boxes off
    // would never paint until something else (a stream change) forced a redraw.
    if (link->decoder.latestMs() == before && link->decoder.rulesSerial() == rulesBefore)
        return;
    // Only one repaint request is in flight at a time. The flag is always cleared once the GUI thread
    // has seen the request, including when the overlay has since moved on to another connection.
    if (link->notifyPending.exchange(true))
        return;
    // The callback cannot outlive the link: stop() keeps it until NET_DVR_StopRealPlay has returned. The
    // repaint request is queued on the overlay itself (dropped by Qt if the overlay is gone), and it only
    // touches the link while it is still the overlay's current one, which the overlay keeps alive.
    QPointer<HikvisionVcaOverlay> owner;
    {
        std::lock_guard<std::mutex> lock(link->ownerMutex);
        owner = link->owner;
    }
    // A layout change can free this connection before the GUI thread runs the queued update. Hold a
    // reference for that update. The overlay's own pointer is only read on the GUI thread.
    std::shared_ptr<Link> keep = link->shared_from_this();
    if (!owner) {
        keep->notifyPending = false;
        return;
    }
    const bool queued = QMetaObject::invokeMethod(owner.data(), [owner, keep]() {
        keep->notifyPending = false;
        if (owner && owner->m_link == keep)
            owner->onData();
    }, Qt::QueuedConnection);
    if (!queued)
        keep->notifyPending = false;
}

void HikvisionVcaOverlay::syncReportClock()
{
    if (!m_link)
        return;
    const qint64 newest = m_link->decoder.latestMs();
    // Equal means the clock already matches. A newer report moves it forward. A report older than the
    // clock means the clock ran ahead (one bad stamp, then the camera continued); follow the camera.
    if (newest < 0 || newest == m_lastReportMs)
        return;
    if (m_lastReportMs >= 0 && newest > m_lastReportMs)
        m_reportGapMs = qBound<qint64>(60, newest - m_lastReportMs, 1000);
    m_lastReportMs = newest;
    m_sinceReport.restart();
    // A box that stayed put is already drawn by the update that delivered this report.
    // Glide, and keep repainting, only while a box is on its way to a new place.
    if (targetIsMoving()) {
        if (!m_frame.isActive())
            m_frame.start();
    } else {
        m_frame.stop();
        scheduleFade();
    }
}

void HikvisionVcaOverlay::onData()
{
    if (!m_link)
        return;
    syncReportClock();
    update();
}

// Builds one outline per box (and per rule, if drawn) as GPU line geometry. A box is a closed
// strip of thin quads (a rectangle frame), coloured with a flat-colour material.
namespace {
QSGGeometryNode *frameNode(const QVector<QPointF> &points, bool closed, qreal width, const QColor &color)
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
        // extend each segment by half the width so the corners close, and offset to both sides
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
}

QSGNode *HikvisionVcaOverlay::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    // The node tree is small (a few outlines), so it is rebuilt on every update.
    delete oldNode;
    if (!m_active || (!m_showRules && !m_showTargets && !m_rulesFromRecorder))
        return nullptr;
    if (!m_link && !m_rulesFromRecorder)
        return nullptr;
    const QRectF video = m_videoRect.isValid() ? m_videoRect : boundingRect();
    QVector<HikVcaDecoder::Target> targets;
    QVector<quint32> alarmRules;
    if (m_link && m_showTargets && m_lastReportMs >= 0 && m_sinceReport.isValid()) {
        // Stream time now: the newest report's time plus the wall time since it arrived.
        const qint64 now = m_lastReportMs + m_sinceReport.elapsed();
        const auto list = m_link->decoder.tracks(now, kLiveHoldMs, &alarmRules);
        for (const HikVcaDecoder::Track &tr : list) {
            HikVcaDecoder::Target target = tr.target;
            // Glide from the target's previous box to its newest one over the time between its own reports.
            if (tr.previousMs >= 0 && tr.lastMs > tr.previousMs) {
                const qreal gap = qreal(qBound<qint64>(40, tr.lastMs - tr.previousMs, 1000));
                const qreal t = qBound<qreal>(0.0, qreal(now - tr.lastMs) / gap, 1.0);
                const QRectF a = tr.previous;
                const QRectF b = tr.target.rect;
                target.rect = QRectF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t,
                                     a.width() + (b.width() - a.width()) * t, a.height() + (b.height() - a.height()) * t);
            }
            targets.append(target);
        }
    }
    auto toView = [&video](const QPointF &pt) {
        return QPointF(video.x() + pt.x() * video.width(), video.y() + pt.y() * video.height());
    };
    const qreal lineWidth = std::max<qreal>(1.5, video.height() / 540.0);
    auto *root = new QSGNode;
    if (m_rulesFromRecorder) {
        for (const SavedVcaShape &shape : m_saved) {
            QVector<QPointF> pts;
            for (const QPointF &pt : shape.points)
                pts << toView(pt);
            const bool closed = shape.polygon && pts.size() >= 3;
            if (QSGGeometryNode *n = frameNode(pts, closed, lineWidth, QColor(0, 0, 255)))
                root->appendChildNode(n);
        }
    } else if (m_showRules && m_link) {
        for (const HikVcaDecoder::Rule &rule : m_link->decoder.rules()) {
            QVector<QPointF> pts;
            for (const QPointF &pt : rule.points)
                pts << toView(pt);
            const bool red = alarmRules.contains(rule.id);
            if (QSGGeometryNode *n = frameNode(pts, rule.polygon && pts.size() >= 3, lineWidth, red ? QColor(255, 0, 0) : QColor(0, 0, 255)))
                root->appendChildNode(n);
        }
    }
    for (const HikVcaDecoder::Target &t : targets) {
        const QRectF r(toView(t.rect.topLeft()), toView(t.rect.bottomRight()));
        const QVector<QPointF> corners = { r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft() };
        const QColor ink = t.alarm ? QColor(255, 0, 0) : QColor(0, 255, 0);
        if (QSGGeometryNode *n = frameNode(corners, true, lineWidth, ink))
            root->appendChildNode(n);
        if (QSGNode *name = vcaTargetNameNode(window(), t.type, ink, r, video.height()))
            root->appendChildNode(name);
    }
    if (!root->childCount()) {
        delete root;
        return nullptr;
    }
    return root;
}

void HikvisionVcaOverlay::fetchSaved()
{
    if (!m_rulesFromRecorder || !m_active)
        return;
    if (m_ip.isEmpty() || m_user.isEmpty() || m_pass.isEmpty())
        return;
    // A password this recorder already refused is not sent again.
    if (LoginGuard::instance().isRefused(m_ip, m_user, m_pass))
        return;
    if (m_fetchLeft > 0)
        return;
    ++m_fetchGen;
    m_fetchBodies.clear();
    m_fetchLeft = kSavedRulePages;
    // Start the refresh once. Starting it again would push the next read another 30 seconds out.
    if (!m_refresh.isActive())
        m_refresh.start();
    sendSavedPage(m_fetchGen, 0);
}

void HikvisionVcaOverlay::sendSavedPage(int generation, int index)
{
    if (generation != m_fetchGen || index < 0 || index >= kSavedRulePages)
        return;
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_ip);
    url.setPort(m_httpPort > 0 ? m_httpPort : 80);
    url.setPath(QString::fromLatin1(kSavedRulePaths[index]).arg(m_channel));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVision"));
    QNetworkReply *reply = m_net->get(req);
    reply->setProperty("vcaUser", m_user);
    reply->setProperty("vcaPass", m_pass);
    QTimer::singleShot(kPageTimeoutMs, reply, [reply]() {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, index]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool refused = reply->property("vcaRefused").toBool()
            || reply->error() == QNetworkReply::AuthenticationRequiredError
            || status == 401;
        const QString body = (!refused && status == 200) ? QString::fromUtf8(reply->readAll()) : QString();
        reply->deleteLater();
        savedPageDone(generation, index, refused ? 401 : status, body);
    });
}

void HikvisionVcaOverlay::savedPageDone(int generation, int index, int status, const QString &body)
{
    if (generation != m_fetchGen)
        return;
    if (status == 401) {
        LoginGuard::instance().refuse(m_ip, m_user, m_pass);
        m_saved.clear();
        m_fetchBodies.clear();
        m_fetchLeft = 0;
        m_refresh.stop();
        ++m_fetchGen; // a page that is still out is ignored, and it does not send the password again
        update();
        qInfo() << "[VcaLive]" << m_ip << "channel" << m_channel << "recorder rules refused";
        return;
    }
    // 403 and 404 mean this recorder has no such page. They are not a bad password.
    if (status == 200 && !body.isEmpty())
        m_fetchBodies.append(body);
    if (index + 1 < kSavedRulePages) {
        sendSavedPage(generation, index + 1);
        return;
    }
    m_fetchLeft = 0;
    const int before = m_saved.size();
    m_saved = savedVcaShapes(m_fetchBodies);
    if (m_saved.size() != before)
        qInfo() << "[VcaLive]" << m_ip << "channel" << m_channel << "recorder rules" << m_saved.size();
    update();
}

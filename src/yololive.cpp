#include "yololive.h"

#include "curlconfig.h"
#include "loginguard.h"
#include "snapshotpicture.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryFile>
#include <QThread>

#include <csignal>
#include <sys/types.h>

namespace {
const int kGapMs = 500;
const int kFailGapMs = 2000;
const int kFetchTimeoutSec = 4;

struct LiveFiles {
    QString python;
    QString script;
    QString ready = QString();
};

LiveFiles liveFiles()
{
    LiveFiles files;
    const QString home = yoloLiveShareHome();
    files.python = home + QStringLiteral("/venv/bin/python");
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString parent = QFileInfo(appDir + QStringLiteral("/../tools/yolo_live.py")).absoluteFilePath();
    if (QFileInfo::exists(parent))
        files.script = parent;
    else {
        const QString beside = QDir(appDir).filePath(QStringLiteral("yolo_live.py"));
        if (QFileInfo::exists(beside))
            files.script = beside;
    }
    const bool model = yoloLiveInstalledAt(files.python,
                                            home + QStringLiteral("/models/yolo26n.ncnn.param"),
                                            home + QStringLiteral("/models/yolo26n.ncnn.bin"));
    if (model && QFileInfo::exists(files.script))
        files.ready = home;
    return files;
}

QString problemForCode(const QString &code)
{
    if (code == QLatin1String("no-model"))
        return QObject::tr("The YOLO26n live model is not installed.");
    if (code == QLatin1String("no-card") || code == QLatin1String("no-amd"))
        return QObject::tr("No AMD or NVIDIA graphics card was found for these boxes.");
    return QObject::tr("YOLO26n boxes did not start.");
}

struct Fetch {
    QString path;
    bool refused = false;
    bool useMain = false;
};

Fetch fetchPicture(const QString &host, int httpPort, const QString &user, const QString &password, int channel,
                   bool useMain, const std::atomic<bool> &stop)
{
    Fetch out;
    out.useMain = useMain;
    if (host.isEmpty() || user.isEmpty() || password.isEmpty())
        return out;
    if (LoginGuard::instance().isRefused(host, user, password)) {
        out.refused = true;
        return out;
    }
    const int port = httpPort > 0 ? httpPort : 80;
    for (int attempt = 0; attempt < 2 && !stop.load(); ++attempt) {
        const bool main = attempt == 0 ? useMain : !useMain;
        const int id = yoloLivePictureChannel(channel, main);
        const QString url = QStringLiteral("http://%1:%2/ISAPI/Streaming/channels/%3/picture")
                                    .arg(host)
                                    .arg(port)
                                    .arg(id);
        QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/kvision-yolo-XXXXXX.jpg"));
        temp.setAutoRemove(false);
        if (!temp.open())
            continue;
        const QString path = temp.fileName();
        temp.close();
        const CurlConfigRequest request = planCurlConfig(user, password, url, QString(),
                                                         kFetchTimeoutSec, QString(), QByteArray(), QString(), path,
                                                         QString());
        const CurlConfigResult got = curlAuthExchange(host, user, password, request,
                                                      (kFetchTimeoutSec + 1) * 1000,
                                                      [&stop]() { return stop.load(); });
        if (LoginGuard::isHttpAuthRefusal(got.status)) {
            QFile::remove(path);
            out.refused = true;
            return out;
        }
        QFile file(path);
        QByteArray body;
        if (file.open(QIODevice::ReadOnly))
            body = file.readAll();
        file.close();
        if (snapshotPictureIsJpeg(body)) {
            out.path = path;
            out.useMain = main;
            return out;
        }
        QFile::remove(path);
    }
    return out;
}

QByteArray readJsonLine(QProcess *proc, QByteArray &pending, int timeoutMs, const std::atomic<bool> &stop)
{
    int waited = 0;
    while (!stop.load() && waited < timeoutMs) {
        int nl = pending.indexOf('\n');
        while (nl >= 0) {
            const QByteArray line = pending.left(nl).trimmed();
            pending.remove(0, nl + 1);
            if (line.startsWith('{'))
                return line;
            nl = pending.indexOf('\n');
        }
        if (!proc || (proc->state() == QProcess::NotRunning && proc->bytesAvailable() == 0))
            return QByteArray();
        if (!proc->waitForReadyRead(200)) {
            waited += 200;
            pending += proc->readAllStandardOutput();
            continue;
        }
        pending += proc->readAllStandardOutput();
    }
    return QByteArray();
}

QVariantList boxesFromAnswer(const QByteArray &answer, double floor)
{
    floor = yoloLiveFloor(floor);
    QVariantList boxes;
    const QJsonObject obj = QJsonDocument::fromJson(answer).object();
    if (!obj.value(QStringLiteral("ok")).toBool())
        return boxes;
    const QJsonArray dets = obj.value(QStringLiteral("detections")).toArray();
    for (const QJsonValue &value : dets) {
        const QJsonObject det = value.toObject();
        const QString label = det.value(QStringLiteral("label")).toString().trimmed();
        const double score = det.value(QStringLiteral("confidence")).toDouble();
        const double x = det.value(QStringLiteral("x")).toDouble();
        const double y = det.value(QStringLiteral("y")).toDouble();
        const double w = det.value(QStringLiteral("w")).toDouble();
        const double h = det.value(QStringLiteral("h")).toDouble();
        if (label.isEmpty() || score < floor || w < 0.005 || h < 0.005)
            continue;
        QVariantMap box;
        box.insert(QStringLiteral("label"), label);
        box.insert(QStringLiteral("x"), qBound(0.0, x, 1.0));
        box.insert(QStringLiteral("y"), qBound(0.0, y, 1.0));
        box.insert(QStringLiteral("w"), qBound(0.0, w, 1.0));
        box.insert(QStringLiteral("h"), qBound(0.0, h, 1.0));
        boxes.append(box);
        if (boxes.size() >= 12)
            break;
    }
    return boxes;
}
}

YoloLive::YoloLive(QObject *parent)
    : QObject(parent)
{
    refreshInstalled();
}

bool YoloLive::installed() const
{
    return m_installed;
}

void YoloLive::refreshInstalled()
{
    const QString home = yoloLiveShareHome();
    const bool now = yoloLiveInstalledAt(home + QStringLiteral("/venv/bin/python"),
                                          home + QStringLiteral("/models/yolo26n.ncnn.param"),
                                          home + QStringLiteral("/models/yolo26n.ncnn.bin"));
    if (now == m_installed)
        return;
    m_installed = now;
    emit installedChanged();
}

YoloLive::~YoloLive()
{
    m_stop.store(true);
    {
        QMutexLocker lock(&m_mu);
        m_wait.wakeAll();
    }
    if (!m_thread)
        return;
    if (!m_thread->wait(6000)) {
        const qint64 pid = m_pid.load();
        if (pid > 0)
            ::kill(static_cast<pid_t>(pid), SIGKILL);
        m_thread->wait(2000);
    }
    delete m_thread;
    m_thread = nullptr;
}

QString YoloLive::problem() const
{
    QMutexLocker lock(&m_mu);
    return m_problem;
}

QVariantMap YoloLive::toggle(const QString &camerasJson, const QString &key) const
{
    const YoloLiveToggle result = yoloLiveToggle(yoloLiveListFromJson(camerasJson), key);
    QVariantMap map;
    map.insert(QStringLiteral("cameras"), yoloLiveListToJson(result.cameras));
    map.insert(QStringLiteral("on"), result.turnedOn);
    map.insert(QStringLiteral("dropped"), result.dropped);
    return map;
}

void YoloLive::setProblem(const QString &text)
{
    {
        QMutexLocker lock(&m_mu);
        if (m_problem == text)
            return;
        m_problem = text;
    }
    QMetaObject::invokeMethod(this, [this]() {
        if (!m_stop.load())
            emit problemChanged();
    }, Qt::QueuedConnection);
}

void YoloLive::publish(const QString &key, const QVariantList &boxes)
{
    {
        QMutexLocker lock(&m_mu);
        m_boxes.insert(key, boxes);
    }
    QMetaObject::invokeMethod(this, [this, key]() {
        if (!m_stop.load())
            emit boxesChanged(key);
    }, Qt::QueuedConnection);
}

void YoloLive::setFloors(const QString &floorsJson)
{
    QMutexLocker lock(&m_mu);
    m_floorsJson = floorsJson;
}

void YoloLive::setCameras(const QString &camerasJson)
{
    const QStringList next = yoloLiveListFromJson(camerasJson);
    QStringList dropped;
    {
        QMutexLocker lock(&m_mu);
        for (const QString &old : m_cameras) {
            if (!next.contains(old))
                dropped.append(old);
        }
        m_cameras = next;
        for (const QString &key : dropped)
            m_boxes.remove(key);
    }
    for (const QString &key : dropped)
        publish(key, {});
    if (!next.isEmpty() && liveFiles().ready.isEmpty())
        setProblem(QObject::tr("The YOLO26n live model is not installed."));
    if (!next.isEmpty())
        ensureThread();
    m_wait.wakeAll();
}

void YoloLive::attach(const QString &key, const QString &owner, const QString &host, int httpPort,
                      const QString &user, const QString &password, int channel)
{
    const QString camera = key.trimmed();
    const QString who = owner.trimmed();
    const QString address = host.trimmed();
    if (camera.isEmpty() || who.isEmpty() || address.isEmpty() || user.isEmpty() || password.isEmpty())
        return;
    bool first = false;
    int loggedChannel = channel;
    {
        QMutexLocker lock(&m_mu);
        if (!m_cameras.contains(camera))
            return;
        Source &source = m_sources[camera];
        first = source.owners.isEmpty();
        source.host = address;
        source.httpPort = httpPort > 0 ? httpPort : 80;
        source.user = user;
        source.password = password;
        source.channel = channel > 0 ? channel : 1;
        loggedChannel = source.channel;
        if (!source.owners.contains(who))
            source.owners.append(who);
    }
    if (first)
        qInfo().noquote() << "[YoloLive]" << address << "channel" << loggedChannel;
    ensureThread();
    m_wait.wakeAll();
}

void YoloLive::detach(const QString &key, const QString &owner)
{
    const QString camera = key.trimmed();
    const QString who = owner.trimmed();
    bool cleared = false;
    {
        QMutexLocker lock(&m_mu);
        const auto it = m_sources.find(camera);
        if (it == m_sources.end())
            return;
        it->owners.removeAll(who);
        if (!it->owners.isEmpty())
            return;
        m_sources.erase(it);
        m_boxes.remove(camera);
        cleared = true;
    }
    if (cleared)
        publish(camera, {});
    m_wait.wakeAll();
}

QVariantList YoloLive::boxesFor(const QString &key) const
{
    QMutexLocker lock(&m_mu);
    return m_boxes.value(key.trimmed());
}

void YoloLive::ensureThread()
{
    if (m_stop.load() || m_thread)
        return;
    m_thread = QThread::create([this]() { run(); });
    m_thread->start();
}

void YoloLive::run()
{
    QProcess *proc = nullptr;
    QByteArray pending;
    auto stopProc = [this, &proc, &pending]() {
        m_pid.store(0);
        pending.clear();
        if (!proc)
            return;
        proc->kill();
        proc->waitForFinished(2000);
        delete proc;
        proc = nullptr;
    };
    QString lastKey;
    qint64 idleSince = 0;
    while (!m_stop.load()) {
        QString key;
        Source source;
        bool idle = true;
        {
            QMutexLocker lock(&m_mu);
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            qint64 soonest = now + 1000;
            QStringList due;
            for (const QString &one : m_cameras) {
                const auto it = m_sources.constFind(one);
                if (it == m_sources.constEnd() || it->owners.isEmpty() || it->refused)
                    continue;
                idle = false;
                if (it->notBefore <= now)
                    due.append(one);
                else
                    soonest = qMin(soonest, it->notBefore);
            }
            // A look can take longer than the gap. Always picking the first due camera
            // would leave the second one waiting. Take the next due camera after the last one.
            if (!due.isEmpty()) {
                key = due.first();
                if (!lastKey.isEmpty() && due.size() > 1) {
                    const int at = due.indexOf(lastKey);
                    if (at >= 0)
                        key = due.at((at + 1) % due.size());
                    else {
                        bool passed = false;
                        for (const QString &one : m_cameras) {
                            if (one == lastKey) {
                                passed = true;
                                continue;
                            }
                            if (passed && due.contains(one)) {
                                key = one;
                                break;
                            }
                        }
                    }
                }
                lastKey = key;
                m_sources[key].notBefore = now + kGapMs;
                source = m_sources.value(key);
            } else {
                const int ms = int(qBound(qint64(50), soonest - now, qint64(1000)));
                m_wait.wait(&m_mu, ms);
            }
        }
        if (m_stop.load())
            break;
        if (key.isEmpty()) {
            // A tile can drop its camera for a moment while the stream reconnects.
            // Keep the helper through that gap so it does not start, and print, again.
            if (idle && proc) {
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                if (idleSince == 0)
                    idleSince = now;
                if (now - idleSince >= 3000)
                    stopProc();
            } else {
                idleSince = 0;
            }
            continue;
        }
        idleSince = 0;

        const LiveFiles files = liveFiles();
        if (files.ready.isEmpty()) {
            setProblem(QObject::tr("The YOLO26n live model is not installed."));
            QMutexLocker lock(&m_mu);
            m_wait.wait(&m_mu, kFailGapMs);
            continue;
        }
        if (!proc) {
            proc = new QProcess;
            proc->setProcessChannelMode(QProcess::ForwardedErrorChannel);
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.remove(QStringLiteral("CUDA_VISIBLE_DEVICES"));
            env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
            env.insert(QStringLiteral("YOLO_LIVE_HOME"), files.ready);
            proc->setProcessEnvironment(env);
            proc->start(files.python, {files.script});
            if (!proc->waitForStarted(5000)) {
                setProblem(QObject::tr("YOLO26n boxes did not start."));
                stopProc();
                QMutexLocker lock(&m_mu);
                m_wait.wait(&m_mu, kFailGapMs);
                continue;
            }
            m_pid.store(proc->processId());
            const QByteArray ready = readJsonLine(proc, pending, 90000, m_stop);
            const QJsonObject obj = QJsonDocument::fromJson(ready).object();
            if (!obj.value(QStringLiteral("ok")).toBool()) {
                const QString code = obj.value(QStringLiteral("error")).toString();
                setProblem(problemForCode(code));
                stopProc();
                QMutexLocker lock(&m_mu);
                const bool noCard = code == QLatin1String("no-card") || code == QLatin1String("no-amd");
                m_wait.wait(&m_mu, noCard ? 15000 : kFailGapMs);
                continue;
            }
            setProblem(QString());
            const QString device = obj.value(QStringLiteral("device")).toString();
            if (!device.isEmpty())
                qInfo().noquote() << "[YoloLive]" << device;
        }

        const Fetch fetch = fetchPicture(source.host, source.httpPort, source.user, source.password, source.channel,
                                         source.useMain, m_stop);
        if (m_stop.load()) {
            if (!fetch.path.isEmpty())
                QFile::remove(fetch.path);
            break;
        }
        {
            QMutexLocker lock(&m_mu);
            const auto it = m_sources.find(key);
            if (it == m_sources.end() || it->owners.isEmpty()) {
                if (!fetch.path.isEmpty())
                    QFile::remove(fetch.path);
                continue;
            }
            if (fetch.refused) {
                it->refused = true;
                qWarning().noquote() << "[YoloLive]" << it->host << "picture was refused";
            } else if (!fetch.path.isEmpty()) {
                it->useMain = fetch.useMain;
            } else {
                it->notBefore = QDateTime::currentMSecsSinceEpoch() + kFailGapMs;
            }
        }
        if (fetch.refused) {
            publish(key, {});
            continue;
        }
        if (fetch.path.isEmpty())
            continue;

        double floor = 0.20;
        {
            QMutexLocker lock(&m_mu);
            floor = yoloLiveFloorFor(m_floorsJson, key);
        }
        QJsonObject req;
        req.insert(QStringLiteral("path"), fetch.path);
        req.insert(QStringLiteral("floor"), floor);
        const QByteArray line = QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n';
        const bool wrote = proc && proc->state() != QProcess::NotRunning && proc->write(line) == line.size()
                && proc->waitForBytesWritten(5000);
        if (!wrote) {
            QFile::remove(fetch.path);
            stopProc();
            QMutexLocker lock(&m_mu);
            m_wait.wait(&m_mu, 1000);
            continue;
        }
        const QByteArray answer = readJsonLine(proc, pending, 20000, m_stop);
        QFile::remove(fetch.path);
        if (answer.isEmpty() || m_stop.load()) {
            stopProc();
            if (!m_stop.load()) {
                QMutexLocker lock(&m_mu);
                m_wait.wait(&m_mu, 1000);
            }
            continue;
        }
        bool still = false;
        {
            QMutexLocker lock(&m_mu);
            const auto it = m_sources.constFind(key);
            still = m_cameras.contains(key) && it != m_sources.constEnd() && !it->owners.isEmpty();
        }
        if (still)
            publish(key, boxesFromAnswer(answer, floor));
    }
    stopProc();
}

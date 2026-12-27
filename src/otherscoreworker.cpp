#include "otherscoreworker.h"

#include "otherscore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryFile>
#include <QThread>

#include <csignal>
#include <sys/types.h>

namespace {
QString otherScoreScriptPath()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString parent = QFileInfo(appDir + QStringLiteral("/../tools/other_score.py")).absoluteFilePath();
    if (QFileInfo(parent).isFile())
        return parent;
    const QString beside = QDir(appDir).filePath(QStringLiteral("other_score.py"));
    if (QFileInfo(beside).isFile())
        return beside;
    return QString();
}

struct ScoreRead {
    bool failed = false;
    QVector<OtherScoreHit> hits;
};

ScoreRead readScore(QProcess *proc, const QString &path, const std::atomic<bool> &stop)
{
    ScoreRead read;
    if (!proc || path.isEmpty()) {
        read.failed = true;
        return read;
    }
    QJsonObject req;
    req.insert(QStringLiteral("path"), path);
    const QByteArray line = QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n';
    if (proc->write(line) != line.size() || !proc->waitForBytesWritten(5000)) {
        read.failed = true;
        return read;
    }
    QByteArray buf;
    int waited = 0;
    while (!buf.contains('\n') && !stop.load() && waited < 90000) {
        if (proc->state() == QProcess::NotRunning) {
            read.failed = true;
            return read;
        }
        if (!proc->waitForReadyRead(200)) {
            waited += 200;
            continue;
        }
        buf += proc->readAllStandardOutput();
    }
    if (stop.load() || !buf.contains('\n')) {
        read.failed = !stop.load();
        return read;
    }
    const QByteArray one = buf.left(buf.indexOf('\n'));
    const QJsonObject obj = QJsonDocument::fromJson(one).object();
    if (!obj.value(QStringLiteral("ok")).toBool())
        return read;
    const QJsonArray dets = obj.value(QStringLiteral("detections")).toArray();
    read.hits.reserve(dets.size());
    for (int i = 0; i < dets.size(); ++i) {
        const QJsonObject det = dets.at(i).toObject();
        OtherScoreHit hit;
        hit.label = det.value(QStringLiteral("label")).toString();
        hit.confidence = det.value(QStringLiteral("confidence")).toDouble();
        read.hits.append(hit);
    }
    return read;
}

QString cropForScore(const QString &path, bool hasRect, const QRectF &rect, QTemporaryFile *temp)
{
    if (!hasRect || !temp)
        return path;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (!size.isValid())
        return path;
    const QRect box = otherScoreBoxToScore(size, rect.x(), rect.y(), rect.width(), rect.height());
    if (!box.isValid())
        return path;
    QImage image(path);
    if (image.isNull())
        return path;
    const QImage cut = otherScoreStripFrame(image.copy(box));
    if (cut.isNull())
        return path;
    if (!temp->open())
        return path;
    const QString name = temp->fileName();
    temp->close();
    if (!cut.save(name, "JPEG", 90))
        return path;
    return name;
}
}

OtherPictureScore::OtherPictureScore(QObject *parent)
    : QObject(parent)
{
}

OtherPictureScore::~OtherPictureScore()
{
    m_stop.store(true);
    QThread *thread = nullptr;
    {
        QMutexLocker lock(&m_mu);
        m_wait.wakeAll();
        thread = m_thread;
    }
    if (!thread)
        return;
    if (!thread->wait(3000)) {
        const qint64 pid = m_pid.load();
        if (pid > 0)
            ::kill(static_cast<pid_t>(pid), SIGKILL);
        thread->wait(2000);
    }
    delete thread;
    m_thread = nullptr;
}

bool OtherPictureScore::installed() const
{
    return otherScoreInstalledAt(otherScorePythonPath(), otherScoreReadyPath(), otherScoreScriptPath());
}

bool OtherPictureScore::submit(int id, const QString &path, bool hasRect, const QRectF &rect, const QString &lockPath)
{
    if (m_stop.load() || id <= 0 || path.isEmpty())
        return false;
    QMutexLocker lock(&m_mu);
    if (m_queue.size() >= otherScoreQueueCap())
        return false;
    Job job;
    job.id = id;
    job.path = path;
    job.hasRect = hasRect;
    job.rect = rect;
    job.lockPath = lockPath;
    m_queue.append(job);
    if (!m_thread) {
        m_thread = QThread::create([this]() { run(); });
        m_thread->start();
    }
    m_wait.wakeOne();
    return true;
}

void OtherPictureScore::deliver(int id, const QString &target)
{
    if (m_stop.load())
        return;
    const QString word = target.isEmpty() ? QStringLiteral("other") : target;
    QMetaObject::invokeMethod(this, [this, id, word]() {
        if (!m_stop.load())
            emit scoreReady(id, word);
    }, Qt::QueuedConnection);
}

void OtherPictureScore::run()
{
    QProcess *proc = nullptr;
    auto stopProc = [this, &proc]() {
        m_pid.store(0);
        if (!proc)
            return;
        proc->kill();
        proc->waitForFinished(2000);
        delete proc;
        proc = nullptr;
    };
    while (!m_stop.load()) {
        Job job;
        {
            QMutexLocker lock(&m_mu);
            while (m_queue.isEmpty() && !m_stop.load())
                m_wait.wait(&m_mu);
            if (m_queue.isEmpty())
                break;
            job = m_queue.takeFirst();
        }
        if (m_stop.load()) {
            deliver(job.id, QStringLiteral("other"));
            break;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (m_failUntil > now) {
            deliver(job.id, QStringLiteral("other"));
            continue;
        }
        const QString target = scoreJob(job, proc);
        if (target.isEmpty()) {
            stopProc();
            m_failUntil = QDateTime::currentMSecsSinceEpoch() + 60000;
            deliver(job.id, QStringLiteral("other"));
            continue;
        }
        deliver(job.id, target);
    }
    stopProc();
}

QString OtherPictureScore::scoreJob(const Job &job, QProcess *&proc)
{
    if (!job.lockPath.isEmpty()) {
        QLockFile lock(job.lockPath);
        lock.setStaleLockTime(0);
        while (!m_stop.load() && !lock.tryLock(200)) {
        }
        if (m_stop.load())
            return QStringLiteral("other");
    }
    if (!proc) {
        const QString python = otherScorePythonPath();
        const QString script = otherScoreScriptPath();
        if (!otherScoreInstalledAt(python, otherScoreReadyPath(), script))
            return QString();
        proc = new QProcess;
        proc->setProgram(python);
        proc->setArguments({script});
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("SPARROW_ENGINE_DEVICE"), QStringLiteral("cpu"));
        env.insert(QStringLiteral("SPARROW_ENGINE_MODEL_DIR"), otherScoreModelDir());
        env.insert(QStringLiteral("PYTHONNOUSERSITE"), QStringLiteral("1"));
        proc->setProcessEnvironment(env);
        proc->setStandardErrorFile(QProcess::nullDevice());
        proc->start();
        if (!proc->waitForStarted(8000) || proc->state() == QProcess::NotRunning) {
            delete proc;
            proc = nullptr;
            return QString();
        }
        m_pid.store(static_cast<qint64>(proc->processId()));
    }
    QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/kvision-other-XXXXXX.jpg"));
    temp.setAutoRemove(true);
    const QString send = cropForScore(job.path, job.hasRect, job.rect, &temp);
    const bool usedCrop = send != job.path;
    const ScoreRead first = readScore(proc, send, m_stop);
    if (m_stop.load())
        return QStringLiteral("other");
    if (first.failed)
        return QString();
    const QString cropTag = otherScoreTarget(first.hits);
    const bool retry = otherScoreRetryFull(usedCrop, cropTag);
    const bool humanCheck = usedCrop && cropTag == QLatin1String("human");
    if (!retry && !humanCheck)
        return cropTag;
    const ScoreRead second = readScore(proc, job.path, m_stop);
    if (m_stop.load())
        return QStringLiteral("other");
    if (second.failed)
        return QString();
    if (humanCheck)
        return otherScoreKeepHuman(second.hits);
    return otherScoreTarget(second.hits);
}

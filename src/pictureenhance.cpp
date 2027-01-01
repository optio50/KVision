#include "pictureenhance.h"

#include <QMutexLocker>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRunnable>
#include <QStandardPaths>
#include <QThreadPool>

#include <functional>

namespace {

bool destAllowed(const QString &dest)
{
    return upscaylEnhancedName(dest);
}

struct EnhanceOutcome {
    bool ok = false;
    QString reason;
};

struct UpscaylRun {
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    QProcess::ExitStatus status = QProcess::CrashExit;
};

void noteUpscaylLine(const QByteArray &raw, int *last, const std::function<void(int)> &onProgress)
{
    if (!last)
        return;
    QByteArray line = raw;
    if (line.endsWith('\r'))
        line.chop(1);
    const int percent = upscaylProgressPercent(QString::fromUtf8(line));
    if (percent < 0 || percent == *last)
        return;
    *last = percent;
    if (onProgress)
        onProgress(percent);
}

void drainUpscayl(QProcess *proc, QByteArray *pending, int *last, const std::function<void(int)> &onProgress, bool flush)
{
    if (!proc || !pending)
        return;
    proc->readAllStandardOutput();
    *pending += proc->readAllStandardError();
    while (true) {
        const int nl = pending->indexOf('\n');
        if (nl < 0)
            break;
        const QByteArray line = pending->left(nl);
        pending->remove(0, nl + 1);
        noteUpscaylLine(line, last, onProgress);
    }
    if (flush && !pending->isEmpty()) {
        noteUpscaylLine(*pending, last, onProgress);
        pending->clear();
    }
}

UpscaylRun runUpscayl(const UpscaylCommand &cmd, const std::function<void(int)> &onProgress)
{
    UpscaylRun run;
    QProcess proc;
    proc.start(cmd.binary, cmd.arguments);
    if (!proc.waitForStarted(15000))
        return run;
    run.started = true;
    QByteArray pending;
    int last = -1;
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000;
    while (!proc.waitForFinished(200)) {
        drainUpscayl(&proc, &pending, &last, onProgress, false);
        if (QDateTime::currentMSecsSinceEpoch() >= deadline) {
            proc.kill();
            proc.waitForFinished(5000);
            run.timedOut = true;
            return run;
        }
    }
    drainUpscayl(&proc, &pending, &last, onProgress, true);
    run.exitCode = proc.exitCode();
    run.status = proc.exitStatus();
    return run;
}

EnhanceOutcome writeEnhanced(const QString &srcPath, double x, double y, double w, double h, const QString &destPath,
                             const QString &modelName, const std::function<void(int)> &onProgress)
{
    EnhanceOutcome out;
    auto fail = [&out](const QString &reason) {
        out.ok = false;
        out.reason = reason;
        return out;
    };
    // The camera's box is not used. Cutting the picture down to that box made a small target look worse.
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(w);
    Q_UNUSED(h);
    if (!destAllowed(destPath))
        return fail(QStringLiteral("The picture could not be enhanced."));
    const QFileInfo srcInfo(srcPath);
    const QFileInfo destInfo(destPath);
    if (!srcInfo.exists() || !srcInfo.isFile())
        return fail(QStringLiteral("The picture could not be enhanced."));
    if (srcInfo.absoluteFilePath() == destInfo.absoluteFilePath())
        return fail(QStringLiteral("The picture could not be enhanced."));
    const UpscaylCommand cmd = upscaylCommand(
        srcInfo.absoluteFilePath(), destInfo.absoluteFilePath(),
        QStandardPaths::findExecutable(QStringLiteral("upscayl-bin")),
        QCoreApplication::applicationDirPath(), QDir::homePath(), modelName);
    if (!cmd.ok())
        return fail(cmd.reason);
    if (!QDir().mkpath(destInfo.absolutePath()))
        return fail(QStringLiteral("The picture could not be enhanced."));

    const UpscaylRun run = runUpscayl(cmd, onProgress);
    if (!run.started)
        return fail(upscaylMissingToolReason());
    if (run.timedOut) {
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    if (run.status != QProcess::NormalExit || run.exitCode != 0) {
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    const QFileInfo written(destInfo.absoluteFilePath());
    if (!written.isFile() || written.size() < 32)
        return fail(QStringLiteral("The picture could not be enhanced."));
    out.ok = true;
    return out;
}

EnhanceOutcome writeViewEnhanced(const QString &srcPath, double x, double y, double w, double h,
                                 int askedW, int askedH, const QString &destPath, const QString &modelName,
                                 const std::function<void(int)> &onProgress)
{
    EnhanceOutcome out;
    auto fail = [&out](const QString &reason) {
        out.ok = false;
        out.reason = reason;
        return out;
    };
    Q_UNUSED(askedW);
    Q_UNUSED(askedH);
    if (!destAllowed(destPath))
        return fail(QStringLiteral("The picture could not be enhanced."));
    const QFileInfo srcInfo(srcPath);
    const QFileInfo destInfo(destPath);
    if (!srcInfo.exists() || !srcInfo.isFile())
        return fail(QStringLiteral("The picture could not be enhanced."));
    if (srcInfo.absoluteFilePath() == destInfo.absoluteFilePath())
        return fail(QStringLiteral("The picture could not be enhanced."));
    const QImage image(srcInfo.absoluteFilePath());
    if (image.isNull())
        return fail(QStringLiteral("The picture could not be enhanced."));
    const EnhanceCrop crop = viewCrop(image.width(), image.height(), x, y, w, h);
    if (!crop.ok)
        return fail(QStringLiteral("The picture could not be enhanced."));
    const QImage cut = image.copy(crop.x, crop.y, crop.w, crop.h);
    const QString cropPath = destInfo.absolutePath() + QLatin1Char('/')
            + destInfo.completeBaseName() + QStringLiteral("_src.jpg");
    if (cut.isNull() || !cut.save(cropPath, "JPEG", 95))
        return fail(QStringLiteral("The picture could not be enhanced."));
    const UpscaylCommand cmd = upscaylCommand(
        cropPath, destInfo.absoluteFilePath(),
        QStandardPaths::findExecutable(QStringLiteral("upscayl-bin")),
        QCoreApplication::applicationDirPath(), QDir::homePath(), modelName);
    if (!cmd.ok()) {
        QFile::remove(cropPath);
        return fail(cmd.reason);
    }
    if (!QDir().mkpath(destInfo.absolutePath())) {
        QFile::remove(cropPath);
        return fail(QStringLiteral("The picture could not be enhanced."));
    }

    const UpscaylRun run = runUpscayl(cmd, onProgress);
    QFile::remove(cropPath);
    if (!run.started)
        return fail(upscaylMissingToolReason());
    if (run.timedOut) {
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    if (run.status != QProcess::NormalExit || run.exitCode != 0) {
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    const QImage enlarged(destInfo.absoluteFilePath());
    int keptW = 0;
    int keptH = 0;
    if (enlarged.isNull() || !enhancedViewSize(enlarged.width(), enlarged.height(), &keptW, &keptH)) {
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    if (keptW != enlarged.width() || keptH != enlarged.height()) {
        const QImage fitted = enlarged.scaled(keptW, keptH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (fitted.isNull() || !fitted.save(destInfo.absoluteFilePath(), "JPEG", 95)) {
            QFile::remove(destInfo.absoluteFilePath());
            return fail(QStringLiteral("The picture could not be enhanced."));
        }
    }
    const QFileInfo written(destInfo.absoluteFilePath());
    if (!written.isFile() || written.size() < 32)
        return fail(QStringLiteral("The picture could not be enhanced."));
    out.ok = true;
    return out;
}

class EnhanceJob : public QRunnable
{
public:
    QPointer<PictureEnhance> owner;
    QString src;
    QString dest;
    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;
    int outW = 0;
    int outH = 0;
    bool view = false;
    int token = 0;
    QString model;

    void run() override
    {
        const QPointer<PictureEnhance> self = owner;
        const int tok = token;
        const QString destPath = dest;
        const std::function<void(int)> onProgress = [self, tok, destPath](int percent) {
            if (!self)
                return;
            QMetaObject::invokeMethod(self.data(), [self, tok, destPath, percent]() {
                if (self)
                    emit self->progress(tok, destPath, percent);
            }, Qt::QueuedConnection);
        };
        const EnhanceOutcome outcome = view
                ? writeViewEnhanced(src, x, y, w, h, outW, outH, dest, model, onProgress)
                : writeEnhanced(src, x, y, w, h, dest, model, onProgress);
        if (!owner)
            return;
        const QString path = dest;
        const bool ok = outcome.ok;
        const QString reason = outcome.reason;
        QMetaObject::invokeMethod(owner.data(), [self, ok, path, tok, reason]() {
            if (!self)
                return;
            if (ok) {
                if (!self->acceptResult(path))
                    return;
                emit self->finished(tok, path);
            } else
                emit self->failed(tok, reason);
        }, Qt::QueuedConnection);
    }
};

}

PictureEnhance::PictureEnhance(QObject *parent)
    : QObject(parent)
{
}

bool PictureEnhance::saveCrop(const QString &srcPath, const QString &destPath,
                              double x, double y, double w, double h)
{
    return savePictureCrop(srcPath, destPath, x, y, w, h);
}

bool PictureEnhance::discard(const QString &path)
{
    return discardEnhancedFile(path);
}

void PictureEnhance::cancel(const QString &path)
{
    if (!upscaylEnhancedName(path))
        return;
    QMutexLocker lock(&m_cancelLock);
    m_cancelled.insert(path);
    lock.unlock();
    discardEnhancedFile(path);
}

bool PictureEnhance::acceptResult(const QString &path)
{
    QMutexLocker lock(&m_cancelLock);
    if (!m_cancelled.remove(path))
        return true;
    lock.unlock();
    discardEnhancedFile(path);
    return false;
}

void PictureEnhance::start(const QString &srcPath, double x, double y, double w, double h,
                           const QString &destPath, int token, const QString &modelName)
{
    auto *job = new EnhanceJob;
    job->owner = this;
    job->src = srcPath;
    job->dest = destPath;
    job->model = modelName;
    job->x = x;
    job->y = y;
    job->w = w;
    job->h = h;
    job->token = token;
    job->setAutoDelete(true);
    QThreadPool::globalInstance()->start(job);
}

void PictureEnhance::startView(const QString &srcPath, double x, double y, double w, double h,
                               int outW, int outH, const QString &destPath, int token, const QString &modelName)
{
    auto *job = new EnhanceJob;
    job->owner = this;
    job->src = srcPath;
    job->dest = destPath;
    job->model = modelName;
    job->x = x;
    job->y = y;
    job->w = w;
    job->h = h;
    job->outW = outW;
    job->outH = outH;
    job->view = true;
    job->token = token;
    job->setAutoDelete(true);
    QThreadPool::globalInstance()->start(job);
}

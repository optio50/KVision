#include "pictureenhance.h"

#include <QMutexLocker>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRunnable>
#include <QStandardPaths>
#include <QThreadPool>

namespace {

bool destAllowed(const QString &dest)
{
    return upscaylEnhancedName(dest);
}

struct EnhanceOutcome {
    bool ok = false;
    QString reason;
};

EnhanceOutcome writeEnhanced(const QString &srcPath, double x, double y, double w, double h, const QString &destPath,
                             const QString &modelName)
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

    QProcess proc;
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start(cmd.binary, cmd.arguments);
    if (!proc.waitForStarted(15000))
        return fail(upscaylMissingToolReason());
    if (!proc.waitForFinished(5 * 60 * 1000)) {
        proc.kill();
        proc.waitForFinished(5000);
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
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
    int token = 0;
    QString model;

    void run() override
    {
        const EnhanceOutcome outcome = writeEnhanced(src, x, y, w, h, dest, model);
        if (!owner)
            return;
        const QString path = dest;
        const int tok = token;
        const bool ok = outcome.ok;
        const QString reason = outcome.reason;
        const QPointer<PictureEnhance> self = owner;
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

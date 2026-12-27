#include "pictureenhance.h"

#include <QMutexLocker>

#include <QCoreApplication>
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

EnhanceOutcome writeViewEnhanced(const QString &srcPath, double x, double y, double w, double h,
                                 int askedW, int askedH, const QString &destPath, const QString &modelName)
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

    QProcess proc;
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start(cmd.binary, cmd.arguments);
    if (!proc.waitForStarted(15000)) {
        QFile::remove(cropPath);
        return fail(upscaylMissingToolReason());
    }
    if (!proc.waitForFinished(5 * 60 * 1000)) {
        proc.kill();
        proc.waitForFinished(5000);
        QFile::remove(cropPath);
        QFile::remove(destInfo.absoluteFilePath());
        return fail(QStringLiteral("The picture could not be enhanced."));
    }
    QFile::remove(cropPath);
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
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
        const EnhanceOutcome outcome = view
                ? writeViewEnhanced(src, x, y, w, h, outW, outH, dest, model)
                : writeEnhanced(src, x, y, w, h, dest, model);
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

#ifndef PICTUREENHANCE_H
#define PICTUREENHANCE_H

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Enhance runs the Upscayl command on the whole frame at scale 4.
// Standard is the everyday photo model. High fidelity keeps more detail.
// Fast is the lighter model. The camera file is not written.
// Enhance view crops to the part in the window and runs the same scale 4 model.
// The enhanced picture is kept at that size. It is not shrunk to the window.
// The long side stops at 4096.

inline QString upscaylStandardModel()
{
    return QStringLiteral("upscayl-standard-4x");
}

inline QString upscaylFidelityModel()
{
    return QStringLiteral("high-fidelity-4x");
}

inline QString upscaylFastModel()
{
    return QStringLiteral("upscayl-lite-4x");
}

inline QString upscaylModelName()
{
    return upscaylStandardModel();
}

inline bool upscaylKnownModel(const QString &name)
{
    return name == upscaylStandardModel() || name == upscaylFidelityModel() || name == upscaylFastModel();
}

inline QString upscaylMissingToolReason()
{
    return QStringLiteral("Upscayl is not installed.");
}

inline QString upscaylMissingModelReason()
{
    return QStringLiteral("The Upscayl photo model is not installed.");
}

inline QString upscaylMissingReasonFor(const QString &name)
{
    if (name == upscaylFidelityModel())
        return QStringLiteral("High fidelity is not installed.");
    if (name == upscaylFastModel())
        return QStringLiteral("Fast is not installed.");
    return upscaylMissingModelReason();
}

inline bool upscaylModelReady(const QString &dir, const QString &name)
{
    if (dir.isEmpty() || !upscaylKnownModel(name))
        return false;
    const QDir folder(dir);
    return QFileInfo(folder.filePath(name + QStringLiteral(".param"))).isFile()
        && QFileInfo(folder.filePath(name + QStringLiteral(".bin"))).isFile();
}

// Search order: the program path, beside KVision, then the user data folder.
inline QStringList upscaylBinaryCandidates(const QString &fromPath, const QString &appDir, const QString &homeDir)
{
    QStringList paths;
    if (!fromPath.isEmpty())
        paths << fromPath;
    if (!appDir.isEmpty())
        paths << QDir(appDir).filePath(QStringLiteral("upscayl-bin"));
    if (!homeDir.isEmpty())
        paths << QDir(homeDir).filePath(QStringLiteral(".local/share/kvision/upscayl/upscayl-bin"));
    return paths;
}

inline QString upscaylPickBinary(const QStringList &candidates)
{
    for (const QString &path : candidates) {
        const QFileInfo info(path);
        if (info.isFile() && info.isExecutable())
            return info.absoluteFilePath();
    }
    return QString();
}

inline QStringList upscaylModelDirCandidates(const QString &binaryPath, const QString &appDir, const QString &homeDir)
{
    QStringList dirs;
    if (!binaryPath.isEmpty()) {
        const QString parent = QFileInfo(binaryPath).absolutePath();
        dirs << QDir(parent).filePath(QStringLiteral("models"));
        dirs << parent;
    }
    if (!homeDir.isEmpty())
        dirs << QDir(homeDir).filePath(QStringLiteral(".local/share/kvision/upscayl/models"));
    if (!appDir.isEmpty())
        dirs << QDir(appDir).filePath(QStringLiteral("models"));
    return dirs;
}

inline QString upscaylPickModels(const QStringList &dirs, const QString &name)
{
    for (const QString &dir : dirs) {
        if (upscaylModelReady(dir, name))
            return QFileInfo(dir).absoluteFilePath();
    }
    return QString();
}

inline QStringList upscaylArguments(const QString &src, const QString &dest, const QString &modelsDir,
                                    const QString &modelName)
{
    return QStringList()
        << QStringLiteral("-i") << src
        << QStringLiteral("-o") << dest
        << QStringLiteral("-m") << modelsDir
        << QStringLiteral("-n") << modelName
        << QStringLiteral("-s") << QStringLiteral("4")
        << QStringLiteral("-f") << QStringLiteral("jpg");
}

// A tile line from Upscayl is "12.50%". Anything else is -1.
inline int upscaylProgressPercent(const QString &line)
{
    const QString text = line.trimmed();
    if (text.size() < 2 || !text.endsWith(QLatin1Char('%')))
        return -1;
    bool ok = false;
    const double value = text.left(text.size() - 1).trimmed().toDouble(&ok);
    if (!ok || value < 0.0 || value > 100.0)
        return -1;
    return qRound(value);
}

// Only an enhanced copy may be deleted. The camera file does not use this name.
inline bool upscaylEnhancedName(const QString &path)
{
    const QFileInfo info(path);
    if (!info.fileName().endsWith(QLatin1String("_enhanced.jpg")))
        return false;
    if (path.contains(QLatin1String("..")))
        return false;
    return !info.fileName().isEmpty();
}

inline bool discardEnhancedFile(const QString &path)
{
    if (!upscaylEnhancedName(path))
        return false;
    const QFileInfo info(path);
    if (!info.exists())
        return true;
    if (!info.isFile())
        return false;
    return QFile::remove(info.absoluteFilePath());
}

struct UpscaylCommand {
    QString binary;
    QStringList arguments;
    QString reason;
    bool ok() const { return reason.isEmpty(); }
};

inline UpscaylCommand upscaylCommand(const QString &src, const QString &dest,
                                     const QString &fromPath, const QString &appDir, const QString &homeDir,
                                     const QString &modelName = QString())
{
    UpscaylCommand cmd;
    const QString name = modelName.isEmpty() ? upscaylModelName() : modelName;
    if (!upscaylKnownModel(name)) {
        cmd.reason = upscaylMissingModelReason();
        return cmd;
    }
    cmd.binary = upscaylPickBinary(upscaylBinaryCandidates(fromPath, appDir, homeDir));
    if (cmd.binary.isEmpty()) {
        cmd.reason = upscaylMissingToolReason();
        return cmd;
    }
    const QString models = upscaylPickModels(upscaylModelDirCandidates(cmd.binary, appDir, homeDir), name);
    if (models.isEmpty()) {
        cmd.binary.clear();
        cmd.reason = upscaylMissingReasonFor(name);
        return cmd;
    }
    cmd.arguments = upscaylArguments(src, dest, models, name);
    return cmd;
}

struct EnhanceCrop {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool ok = false;
};

inline bool enhanceFinite(double v)
{
    return std::isfinite(v);
}

// box is x, y, width, height as fractions of the picture. The crop grows by a
// little of the box, stays inside the picture, and is at least 16 pixels on a
// side when the picture is that large.
inline EnhanceCrop enhanceCrop(int imageW, int imageH, double x, double y, double w, double h)
{
    EnhanceCrop crop;
    if (imageW < 1 || imageH < 1 || !enhanceFinite(x) || !enhanceFinite(y) || !enhanceFinite(w) || !enhanceFinite(h))
        return crop;
    if (!(w > 0.0) || !(h > 0.0))
        return crop;
    const double padX = w * 0.15;
    const double padY = h * 0.15;
    double x0 = x - padX;
    double y0 = y - padY;
    double x1 = x + w + padX;
    double y1 = y + h + padY;
    if (x0 < 0.0)
        x0 = 0.0;
    if (y0 < 0.0)
        y0 = 0.0;
    if (x1 > 1.0)
        x1 = 1.0;
    if (y1 > 1.0)
        y1 = 1.0;
    if (!(x1 > x0) || !(y1 > y0))
        return crop;
    int ix = static_cast<int>(std::floor(x0 * imageW));
    int iy = static_cast<int>(std::floor(y0 * imageH));
    int ix1 = static_cast<int>(std::ceil(x1 * imageW));
    int iy1 = static_cast<int>(std::ceil(y1 * imageH));
    ix = std::max(0, std::min(ix, imageW - 1));
    iy = std::max(0, std::min(iy, imageH - 1));
    ix1 = std::max(ix + 1, std::min(ix1, imageW));
    iy1 = std::max(iy + 1, std::min(iy1, imageH));
    if (ix1 - ix < 16 && imageW >= 16) {
        const int need = 16 - (ix1 - ix);
        ix = std::max(0, ix - need / 2);
        ix1 = std::min(imageW, ix + 16);
        ix = std::max(0, ix1 - 16);
    }
    if (iy1 - iy < 16 && imageH >= 16) {
        const int need = 16 - (iy1 - iy);
        iy = std::max(0, iy - need / 2);
        iy1 = std::min(imageH, iy + 16);
        iy = std::max(0, iy1 - 16);
    }
    crop.x = ix;
    crop.y = iy;
    crop.w = ix1 - ix;
    crop.h = iy1 - iy;
    crop.ok = crop.w > 0 && crop.h > 0;
    return crop;
}

// The visible window as fractions of the picture. No padding, and the rectangle
// is not grown to a minimum size.
inline EnhanceCrop viewCrop(int imageW, int imageH, double x, double y, double w, double h)
{
    EnhanceCrop crop;
    if (imageW < 1 || imageH < 1 || !enhanceFinite(x) || !enhanceFinite(y) || !enhanceFinite(w) || !enhanceFinite(h))
        return crop;
    if (!(w > 0.0) || !(h > 0.0))
        return crop;
    double x0 = x;
    double y0 = y;
    double x1 = x + w;
    double y1 = y + h;
    if (x0 < 0.0)
        x0 = 0.0;
    if (y0 < 0.0)
        y0 = 0.0;
    if (x1 > 1.0)
        x1 = 1.0;
    if (y1 > 1.0)
        y1 = 1.0;
    if (!(x1 > x0) || !(y1 > y0))
        return crop;
    int ix = static_cast<int>(std::floor(x0 * imageW));
    int iy = static_cast<int>(std::floor(y0 * imageH));
    int ix1 = static_cast<int>(std::ceil(x1 * imageW));
    int iy1 = static_cast<int>(std::ceil(y1 * imageH));
    ix = std::max(0, std::min(ix, imageW - 1));
    iy = std::max(0, std::min(iy, imageH - 1));
    ix1 = std::max(ix + 1, std::min(ix1, imageW));
    iy1 = std::max(iy + 1, std::min(iy1, imageH));
    crop.x = ix;
    crop.y = iy;
    crop.w = ix1 - ix;
    crop.h = iy1 - iy;
    crop.ok = crop.w > 0 && crop.h > 0;
    return crop;
}

// The enhanced view is kept at the size on screen, and never larger than 4096
// on a side. A zero size is refused.
inline bool viewOutputSize(int outW, int outH, int *w, int *h)
{
    if (!w || !h || outW < 1 || outH < 1)
        return false;
    *w = std::min(outW, 4096);
    *h = std::min(outH, 4096);
    return true;
}

// The size of an enhanced crop. The picture Upscayl wrote is kept.
// A window size is not applied. The long side stops at 4096.
inline bool enhancedViewSize(int enlargedW, int enlargedH, int *w, int *h)
{
    if (!w || !h || enlargedW < 1 || enlargedH < 1)
        return false;
    const int longSide = std::max(enlargedW, enlargedH);
    if (longSide <= 4096) {
        *w = enlargedW;
        *h = enlargedH;
        return true;
    }
    const double scale = 4096.0 / static_cast<double>(longSide);
    *w = std::max(1, static_cast<int>(std::lround(enlargedW * scale)));
    *h = std::max(1, static_cast<int>(std::lround(enlargedH * scale)));
    return true;
}

inline QImage cropPicture(const QImage &image, double x, double y, double w, double h)
{
    if (image.isNull())
        return QImage();
    const EnhanceCrop crop = viewCrop(image.width(), image.height(), x, y, w, h);
    if (!crop.ok)
        return QImage();
    return image.copy(crop.x, crop.y, crop.w, crop.h);
}

inline bool savePictureCrop(const QString &srcPath, const QString &destPath,
                            double x, double y, double w, double h)
{
    const QImage cut = cropPicture(QImage(srcPath), x, y, w, h);
    if (cut.isNull() || destPath.isEmpty())
        return false;
    const QFileInfo dest(destPath);
    if (dest.absolutePath().isEmpty() || !QDir().mkpath(dest.absolutePath()))
        return false;
    return cut.save(dest.absoluteFilePath(), "JPEG", 95);
}

inline QImage scaleToView(const QImage &image, int outW, int outH)
{
    int w = 0;
    int h = 0;
    if (image.isNull() || !viewOutputSize(outW, outH, &w, &h))
        return QImage();
    if (image.width() == w && image.height() == h)
        return image;
    return image.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

inline float enhanceClamp(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float enhanceSmooth(float e0, float e1, float x)
{
    const float t = enhanceClamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

inline float enhanceLuma(float r, float g, float b)
{
    return 0.299f * r + 0.587f * g + 0.114f * b;
}

inline void enhanceWideBlur(const std::vector<float> &pix, std::vector<float> &blur, int w, int h)
{
    const int n = w * h;
    blur.assign(static_cast<size_t>(n * 3), 0.f);
    if (w < 3 || h < 3) {
        blur = pix;
        return;
    }
    const int bw = std::max(1, w / 2);
    const int bh = std::max(1, h / 2);
    std::vector<float> small(static_cast<size_t>(bw * bh * 3));
    std::vector<float> tmp(static_cast<size_t>(bw * bh * 3));
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const int x0 = x * 2;
            const int y0 = y * 2;
            const int x1 = std::min(w - 1, x0 + 1);
            const int y1 = std::min(h - 1, y0 + 1);
            for (int c = 0; c < 3; ++c) {
                const float s = pix[static_cast<size_t>((y0 * w + x0) * 3 + c)]
                    + pix[static_cast<size_t>((y0 * w + x1) * 3 + c)]
                    + pix[static_cast<size_t>((y1 * w + x0) * 3 + c)]
                    + pix[static_cast<size_t>((y1 * w + x1) * 3 + c)];
                small[static_cast<size_t>((y * bw + x) * 3 + c)] = s * 0.25f;
            }
        }
    }
    const float k[7] = {0.0540541f, 0.1216216f, 0.1945946f, 0.227027f, 0.1945946f, 0.1216216f, 0.0540541f};
    float kn = 0.f;
    for (float v : k)
        kn += v;
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            for (int c = 0; c < 3; ++c) {
                float s = 0.f;
                for (int t = -3; t <= 3; ++t) {
                    int xx = x + t;
                    if (xx < 0)
                        xx = 0;
                    if (xx >= bw)
                        xx = bw - 1;
                    s += small[static_cast<size_t>((y * bw + xx) * 3 + c)] * k[t + 3];
                }
                tmp[static_cast<size_t>((y * bw + x) * 3 + c)] = s / kn;
            }
        }
    }
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            for (int c = 0; c < 3; ++c) {
                float s = 0.f;
                for (int t = -3; t <= 3; ++t) {
                    int yy = y + t;
                    if (yy < 0)
                        yy = 0;
                    if (yy >= bh)
                        yy = bh - 1;
                    s += tmp[static_cast<size_t>((yy * bw + x) * 3 + c)] * k[t + 3];
                }
                small[static_cast<size_t>((y * bw + x) * 3 + c)] = s / kn;
            }
        }
    }
    for (int y = 0; y < h; ++y) {
        const int sy = std::min(bh - 1, y / 2);
        for (int x = 0; x < w; ++x) {
            const int sx = std::min(bw - 1, x / 2);
            for (int c = 0; c < 3; ++c)
                blur[static_cast<size_t>((y * w + x) * 3 + c)] = small[static_cast<size_t>((sy * bw + sx) * 3 + c)];
        }
    }
}

// src and dst are packed RGB, w * h pixels. dst may be src.
inline void enhanceRgb(const uint8_t *src, uint8_t *dst, int w, int h)
{
    if (!src || !dst || w < 1 || h < 1)
        return;
    const int n = w * h;
    std::vector<float> pix(static_cast<size_t>(n * 3));
    for (int i = 0; i < n; ++i) {
        pix[static_cast<size_t>(i * 3)] = src[i * 3] / 255.f;
        pix[static_cast<size_t>(i * 3 + 1)] = src[i * 3 + 1] / 255.f;
        pix[static_cast<size_t>(i * 3 + 2)] = src[i * 3 + 2] / 255.f;
    }
    std::vector<float> blur;
    enhanceWideBlur(pix, blur, w, h);
    auto at = [&](int x, int y, int c) {
        if (x < 0)
            x = 0;
        if (y < 0)
            y = 0;
        if (x >= w)
            x = w - 1;
        if (y >= h)
            y = h - 1;
        return pix[static_cast<size_t>((y * w + x) * 3 + c)];
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>((y * w + x) * 3);
            float r = pix[i];
            float g = pix[i + 1];
            float b = pix[i + 2];
            const float br = blur[i];
            const float bg = blur[i + 1];
            const float bb = blur[i + 2];
            const float nr = (at(x + 1, y, 0) + at(x - 1, y, 0) + at(x, y + 1, 0) + at(x, y - 1, 0)) * 0.25f;
            const float ng = (at(x + 1, y, 1) + at(x - 1, y, 1) + at(x, y + 1, 1) + at(x, y - 1, 1)) * 0.25f;
            const float nb = (at(x + 1, y, 2) + at(x - 1, y, 2) + at(x, y + 1, 2) + at(x, y - 1, 2)) * 0.25f;
            const float dr = r - nr;
            const float dg = g - ng;
            const float db = b - nb;
            const float edge = enhanceSmooth(0.04f, 0.12f, std::sqrt(dr * dr + dg * dg + db * db));
            const float denoise = 0.45f;
            r = (r + (nr - r) * denoise) * (1.f - edge) + r * edge;
            g = (g + (ng - g) * denoise) * (1.f - edge) + g * edge;
            b = (b + (nb - b) * denoise) * (1.f - edge) + b * edge;
            // The same lightness change is added to every channel, so a night
            // picture is not pushed toward green.
            const float yv = enhanceLuma(r, g, b);
            const float yb = enhanceLuma(br, bg, bb);
            const float dy = yv - yb;
            const float gain = enhanceClamp(1.f - std::fabs(yb - 0.5f) * 0.5f, 0.55f, 1.f);
            const float sedge = enhanceSmooth(0.015f, 0.06f, std::fabs(dy));
            const float add = dy * (1.15f * gain + 0.9f * sedge);
            r += add;
            g += add;
            b += add;
            auto byte = [](float v) {
                return static_cast<uint8_t>(enhanceClamp(v, 0.f, 1.f) * 255.f + 0.5f);
            };
            dst[i] = byte(r);
            dst[i + 1] = byte(g);
            dst[i + 2] = byte(b);
        }
    }
}

class PictureEnhance : public QObject
{
    Q_OBJECT
public:
    explicit PictureEnhance(QObject *parent = nullptr);

    // Writes a JPEG whose name ends in _enhanced.jpg. The source file is not changed.
    Q_INVOKABLE void start(const QString &srcPath, double x, double y, double w, double h,
                           const QString &destPath, int token, const QString &modelName);
    // Crops to the given fraction of the picture and enhances it. The JPEG is the
    // enhanced size. outW and outH are not used. The source file is not changed.
    Q_INVOKABLE void startView(const QString &srcPath, double x, double y, double w, double h,
                               int outW, int outH, const QString &destPath, int token, const QString &modelName);
    // Writes the given fraction of srcPath into destPath. The source file is not changed.
    Q_INVOKABLE bool saveCrop(const QString &srcPath, const QString &destPath,
                              double x, double y, double w, double h);
    Q_INVOKABLE bool discard(const QString &path);
    // The copy is deleted when it arrives, and finished is not signaled.
    Q_INVOKABLE void cancel(const QString &path);
    bool acceptResult(const QString &path);

signals:
    void finished(int token, const QString &path);
    void failed(int token, const QString &reason);
    // percent is 0 to 100, from the percentage Upscayl prints for each tile.
    void progress(int token, const QString &path, int percent);

private:
    QMutex m_cancelLock;
    QSet<QString> m_cancelled;
};

#endif

#ifndef OTHERSCORE_H
#define OTHERSCORE_H

#include "smartsearch.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QSize>
#include <QVector>

// A picture the camera called Other can be sorted after the still is saved.
// The program keeps the highest score. The lists below are the words that
// become Human, Vehicle, or Animal. Anything else stays Other.
// A score under the floor stays Other.

struct OtherScoreHit
{
    QString label;
    double confidence = 0;
};

inline int otherScoreCropSide()
{
    return 150;
}

inline double otherScoreFloor()
{
    return 0.20;
}

inline int otherScoreQueueCap()
{
    return 30;
}

inline int otherScorePictureWaitMs()
{
    return 30000;
}

// A tracking line asks for this many snapshots, one second apart.
inline int otherScoreTrackingShots()
{
    return 4;
}

// The half-box expansion. Both sides at least 150 use the 8 px crop.
// A smaller expansion uses a wider piece of the original picture.
inline bool otherScoreUsesCrop(const QSize &crop)
{
    const int side = otherScoreCropSide();
    return crop.width() >= side && crop.height() >= side;
}

// The camera's own target rectangle, clipped to the picture. A recorder box may be 0..1 or 0..10000.
inline QRect otherScoreCameraRect(const QSize &size, double x, double y, double w, double h)
{
    if (!(w > 0.0 && h > 0.0) || size.isEmpty())
        return QRect();
    double sx = x, sy = y, sw = w, sh = h;
    if (sx > 1.5 || sy > 1.5 || sw > 1.5 || sh > 1.5) {
        sx /= 10000.0;
        sy /= 10000.0;
        sw /= 10000.0;
        sh /= 10000.0;
    }
    const QRect raw(int(sx * size.width()), int(sy * size.height()),
                    qMax(1, int(sw * size.width())), qMax(1, int(sh * size.height())));
    const QRect fitted = raw.intersected(QRect(QPoint(0, 0), size));
    if (fitted.width() < 8 || fitted.height() < 8)
        return QRect();
    return fitted;
}

// Extra picture kept around a box that is already large enough. A wider margin scored worse.
inline int otherScoreBoxMargin()
{
    return 8;
}

// Original picture kept around a target that is too small for the 8 px crop.
// The tiny rectangle itself is not sent.
inline int otherScoreSmallBoxPad()
{
    return 120;
}

// Empty means score the whole picture. A large enough box is the camera's rectangle
// plus 8 pixels on each side. A smaller box is a wider piece of the original picture
// around that rectangle. The half-box expansion is only the size check. A wider
// piece that stays Other is scored again on the whole picture.
inline QRect otherScoreBoxToScore(const QSize &size, double x, double y, double w, double h)
{
    const QRect raw = otherScoreCameraRect(size, x, y, w, h);
    if (!raw.isValid())
        return QRect();
    const QRect frame(QPoint(0, 0), size);
    const QRect expanded = smartFittedTarget(size, x, y, w, h);
    const int margin = otherScoreUsesCrop(expanded.size()) ? otherScoreBoxMargin()
                                                           : otherScoreSmallBoxPad();
    const QRect padded(raw.x() - margin, raw.y() - margin,
                       raw.width() + margin * 2, raw.height() + margin * 2);
    const QRect clipped = padded.intersected(frame);
    if (!clipped.isValid() || clipped == frame)
        return QRect();
    return clipped;
}

// The red the camera draws around its target.
inline bool otherScoreFrameRed(QRgb p)
{
    const int r = qRed(p);
    const int g = qGreen(p);
    const int b = qBlue(p);
    return r > 150 && r - g > 90 && r - b > 90;
}

// The camera's red stroke is covered with a flat gray. Filling those pixels from
// the picture beside them left the box under the floor.
inline QImage otherScoreStripFrame(const QImage &source)
{
    if (source.isNull())
        return source;
    QImage out = source.convertToFormat(QImage::Format_RGB32);
    const int w = out.width();
    const int h = out.height();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (otherScoreFrameRed(out.pixel(x, y)))
                out.setPixel(x, y, qRgb(140, 140, 140));
        }
    }
    return out;
}

// A crop that stays Other is scored again on the whole picture, and that score
// replaces the crop. A vehicle or animal tag from the crop is kept.
inline bool otherScoreRetryFull(bool usedCrop, const QString &target)
{
    return usedCrop && target == QLatin1String("other");
}

inline QString otherScoreMapLabel(const QString &label)
{
    const QString word = label.trimmed().toLower();
    static const QStringList human = {
        QStringLiteral("person"), QStringLiteral("human")
    };
    static const QStringList vehicle = {
        QStringLiteral("bicycle"), QStringLiteral("car"), QStringLiteral("motorcycle"),
        QStringLiteral("airplane"), QStringLiteral("bus"), QStringLiteral("train"),
        QStringLiteral("truck"), QStringLiteral("boat"), QStringLiteral("vehicle")
    };
    static const QStringList animal = {
        QStringLiteral("bird"), QStringLiteral("cat"), QStringLiteral("dog"),
        QStringLiteral("horse"), QStringLiteral("sheep"), QStringLiteral("cow"),
        QStringLiteral("elephant"), QStringLiteral("bear"), QStringLiteral("zebra"),
        QStringLiteral("giraffe"), QStringLiteral("animal")
    };
    if (human.contains(word))
        return QStringLiteral("human");
    if (vehicle.contains(word))
        return QStringLiteral("vehicle");
    if (animal.contains(word))
        return QStringLiteral("animal");
    return QString();
}

// The crop said human. The whole picture keeps that tag when it contains a
// person, a vehicle, or an animal. A score under the floor still counts.
// None of those three leaves the picture Other.
inline QString otherScoreKeepHuman(const QVector<OtherScoreHit> &wholeHits)
{
    for (const OtherScoreHit &hit : wholeHits) {
        if (!otherScoreMapLabel(hit.label).isEmpty())
            return QStringLiteral("human");
    }
    return QStringLiteral("other");
}

// The stored tag, and the score that chose it. Equal scores keep the earlier detection.
// Below the floor, Other, and chosen stays -1.
inline QString otherScoreTarget(const QVector<OtherScoreHit> &hits, double *chosen = nullptr)
{
    if (chosen)
        *chosen = -1;
    QString best;
    double score = -1;
    for (const OtherScoreHit &hit : hits) {
        const QString mapped = otherScoreMapLabel(hit.label);
        if (mapped.isEmpty())
            continue;
        if (hit.confidence > score) {
            score = hit.confidence;
            best = mapped;
        }
    }
    if (!best.isEmpty() && score >= otherScoreFloor()) {
        if (chosen)
            *chosen = score;
        return best;
    }
    return QStringLiteral("other");
}

struct OtherScoreResult {
    QString target = QStringLiteral("other");
    double score = -1;
};

// The tag and the score that named it. A crop that stays Other is replaced by the
// whole picture. A human crop keeps its own score when the whole picture still
// contains a person, a vehicle, or an animal. That confirming score is not shown.
inline OtherScoreResult otherScoreFinish(bool usedCrop, const QVector<OtherScoreHit> &cropHits,
                                         bool haveWhole, const QVector<OtherScoreHit> &wholeHits)
{
    OtherScoreResult out;
    double cropScore = -1;
    const QString cropTag = otherScoreTarget(cropHits, &cropScore);
    const bool retry = otherScoreRetryFull(usedCrop, cropTag);
    const bool humanCheck = usedCrop && cropTag == QLatin1String("human");
    if (!retry && !humanCheck) {
        out.target = cropTag;
        out.score = cropScore;
        return out;
    }
    if (!haveWhole)
        return out;
    if (humanCheck) {
        out.target = otherScoreKeepHuman(wholeHits);
        if (out.target != QLatin1String("other"))
            out.score = cropScore;
        return out;
    }
    double wholeScore = -1;
    out.target = otherScoreTarget(wholeHits, &wholeScore);
    out.score = wholeScore;
    return out;
}

// Hold the log line only for an Other event that will have a picture, and only when the detector is installed.
inline bool otherScoreHoldsLog(const QString &target, bool pictureExpected, bool detectorInstalled)
{
    return detectorInstalled && pictureExpected
            && target.trimmed().compare(QLatin1String("other"), Qt::CaseInsensitive) == 0;
}

inline bool otherScoreNamedTarget(const QString &target)
{
    const QString word = target.trimmed().toLower();
    return word == QLatin1String("human") || word == QLatin1String("vehicle") || word == QLatin1String("animal");
}

// A tracking snapshot that was scored and has no target is removed once the visit has a picture
// that scored. The file is deleted so it does not count toward the picture limit. A snapshot that
// was not scored, or a visit with no scored picture, is kept.
inline bool otherScoreDropsEmpty(bool tracking, bool visitScored, bool looked, bool named)
{
    return tracking && visitScored && looked && !named;
}

inline bool otherEventBringsPicture(const QString &body)
{
    const QString open = QStringLiteral("<detectionPicturesNumber>");
    const QString close = QStringLiteral("</detectionPicturesNumber>");
    const int at = body.indexOf(open);
    if (at < 0)
        return false;
    const int from = at + open.size();
    const int end = body.indexOf(close, from);
    if (end < 0)
        return false;
    return body.mid(from, end - from).trimmed().toInt() >= 1;
}

// A tracking line is one line for the pictures taken over the next few seconds.
inline bool otherScorePictureMatches(const QString &holdAddress, int holdLens, qint64 holdSecs, bool trackingWindow,
                                     const QString &holdKind, const QString &fileAddress, int fileLens, qint64 fileSecs,
                                     const QString &fileKind)
{
    if (holdAddress.isEmpty() || holdAddress != fileAddress || holdLens != fileLens)
        return false;
    if (trackingWindow)
        return fileKind.isEmpty() && fileSecs >= holdSecs && fileSecs <= holdSecs + 3;
    return fileSecs == holdSecs && fileKind == holdKind;
}

inline bool otherScoreInstalledAt(const QString &pythonPath, const QString &readyPath, const QString &scriptPath)
{
    return QFileInfo(pythonPath).isExecutable() && QFileInfo(readyPath).isFile() && QFileInfo(scriptPath).isFile();
}

inline QString otherScoreHome()
{
    return QDir::homePath() + QStringLiteral("/.local/share/kvision/other-score");
}

inline QString otherScorePythonPath()
{
    return otherScoreHome() + QStringLiteral("/venv/bin/python");
}

inline QString otherScorePipPath()
{
    return otherScoreHome() + QStringLiteral("/venv/bin/pip");
}

inline QString otherScoreReadyPath()
{
    return otherScoreHome() + QStringLiteral("/ready");
}

inline QString otherScoreModelDir()
{
    return otherScoreHome() + QStringLiteral("/models");
}

#endif

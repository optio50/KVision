#ifndef OTHERSCORE_H
#define OTHERSCORE_H

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QSize>
#include <QVector>

// A picture the camera called Other can be sorted after the still is saved.
// The program keeps the highest score. The model label "car" is a vehicle.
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

// The shorter side of the expanded target box. A smaller box is scored on the whole picture.
inline bool otherScoreUsesCrop(const QSize &crop)
{
    const int side = otherScoreCropSide();
    return crop.width() >= side && crop.height() >= side;
}

// A crop that stays Other is scored again on the whole picture. A crop that already
// named human, vehicle, or animal is kept. The whole picture is not scored twice.
inline bool otherScoreRetryFull(bool usedCrop, const QString &target)
{
    return usedCrop && target == QLatin1String("other");
}

inline QString otherScoreMapLabel(const QString &label)
{
    const QString word = label.trimmed().toLower();
    if (word == QLatin1String("person") || word == QLatin1String("human"))
        return QStringLiteral("human");
    if (word == QLatin1String("car") || word == QLatin1String("vehicle"))
        return QStringLiteral("vehicle");
    if (word == QLatin1String("animal"))
        return QStringLiteral("animal");
    return QString();
}

// The stored tag. Equal scores keep the earlier detection. Below the floor, Other.
inline QString otherScoreTarget(const QVector<OtherScoreHit> &hits)
{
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
    if (!best.isEmpty() && score >= otherScoreFloor())
        return best;
    return QStringLiteral("other");
}

// Hold the log line only for an Other event that will have a picture, and only when the detector is installed.
inline bool otherScoreHoldsLog(const QString &target, bool pictureExpected, bool detectorInstalled)
{
    return detectorInstalled && pictureExpected
            && target.trimmed().compare(QLatin1String("other"), Qt::CaseInsensitive) == 0;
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

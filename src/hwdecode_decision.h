#ifndef HWDECODE_DECISION_H
#define HWDECODE_DECISION_H

#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QString>
#include <QVariantMap>

#include <cstdio>
#include <optional>
#include <utility>

// Which hardware keys a live tile should receive.
// An empty addition leaves the tile's own options as they were written.
// Only the exact setting "auto", with a successful probe, and with no hwaccel
// key already present, adds both keys. One key without the other is never added.
inline QVariantMap hwDecodeOptions(const QString &setting, bool probeAvailable, const QVariantMap &userOptions)
{
    if (userOptions.contains(QStringLiteral("hwaccel")))
        return userOptions;
    if (setting != QLatin1String("auto") || !probeAvailable)
        return userOptions;

    QVariantMap out = userOptions;
    out.insert(QStringLiteral("hwaccel"), QStringLiteral("vaapi"));
    out.insert(QStringLiteral("hwaccel_output"), QStringLiteral("glx"));
    return out;
}

// A failed handoff stays on the processor for this open. The next open may ask the chip again.
inline bool hardwareRejectedForOpen(bool alreadyRejected, bool openingAgain)
{
    if (openingAgain)
        return false;
    return alreadyRejected;
}

// Live video keeps the newest frame. Audio and file playback are delivered as they arrive.
inline bool coalesceLiveVideo(bool isVideo, bool realTime)
{
    return isVideo && realTime;
}

// The graphics surface stores each row wider than the picture when the width
// does not fill the driver's row. Copying that row into a window of the
// picture width draws horizontal lines. The processor draws the picture at
// its own width, so that picture stays there. A row that is already the
// picture wide stays on the chip. bytesPerPixel is 2 for a 10-bit row and
// 1 for an 8-bit row. An unknown format passes 0 and stays on the chip.
inline bool graphicsRowWiderThanPicture(int pictureWidth, int rowBytes, int bytesPerPixel)
{
    if (pictureWidth <= 0 || rowBytes <= 0 || bytesPerPixel <= 0)
        return false;
    return rowBytes > pictureWidth * bytesPerPixel;
}

// One line the first time this camera is seen. A later stream, reconnect, or
// layout that shows the same camera again returns empty. The key is the camera,
// not the stream and not the tile.
inline QString graphicsRowCameraLine(const QString &name, int width, int height)
{
    const QString who = name.trimmed();
    const QString size = QString::number(width) + QLatin1Char('x') + QString::number(height);
    if (who.isEmpty()) {
        return QStringLiteral("%1. A picture whose graphics row is wider than the picture stayed on the processor.")
            .arg(size);
    }
    return QStringLiteral("%1, %2. A picture whose graphics row is wider than the picture stayed on the processor.")
        .arg(who, size);
}

inline QString takeGraphicsRowAnnouncement(QSet<QString> *seen, const QString &cameraKey, const QString &name, int width, int height)
{
    if (!seen)
        return QString();
    QString key = cameraKey.trimmed();
    if (key.isEmpty())
        key = name.trimmed();
    if (key.isEmpty())
        return QString();
    if (seen->contains(key))
        return QString();
    seen->insert(key);
    return graphicsRowCameraLine(name, width, height);
}

// Prints that line once per camera. Safe to call from the player thread.
// The body stays in this header so the player tests link without the probe.
inline void announceGraphicsRowOnce(const QString &cameraKey, const QString &name, int width, int height)
{
    static QMutex mutex;
    static QSet<QString> seen;
    QString line;
    {
        QMutexLocker lock(&mutex);
        line = takeGraphicsRowAnnouncement(&seen, cameraKey, name, width, height);
    }
    if (line.isEmpty())
        return;
    fprintf(stderr, "%s\n", qPrintable(line));
    fflush(stderr);
}

// One slot. push() returns true only for the first frame of a batch, so the
// caller posts a single flush. take() returns the newest value stored since
// the previous take.
template<typename T>
class LatestHold
{
public:
    bool push(T value)
    {
        m_value = std::move(value);
        if (m_pending)
            return false;
        m_pending = true;
        return true;
    }

    std::optional<T> take()
    {
        m_pending = false;
        std::optional<T> out;
        out.swap(m_value);
        return out;
    }

private:
    std::optional<T> m_value;
    bool m_pending = false;
};

#endif

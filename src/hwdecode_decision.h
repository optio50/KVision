#ifndef HWDECODE_DECISION_H
#define HWDECODE_DECISION_H

#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QString>
#include <QVariantMap>

#include <cstring>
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

// A covered live camera keeps its socket and draws one picture in four.
// arrival counts covered live pictures that reached the window, starting at 0.
// A camera on screen, a recording, and sound are drawn every time.
inline bool presentCoveredLiveFrame(bool covered, bool isVideo, bool realTime, int arrival)
{
    if (!covered || !isVideo || !realTime)
        return true;
    if (arrival < 0)
        return true;
    return (arrival % 4) == 0;
}

// The tile hover's frame rate. It is the frames the stream delivered during this
// stretch of wall-clock time. A frame the window did not finish drawing still counts,
// so a large main picture does not make the number fall behind the bitrate beside it.
inline int streamFramesPerSecond(int frames, qint64 elapsedMs)
{
    if (frames <= 0 || elapsedMs <= 0)
        return 0;
    return qRound(static_cast<double>(frames) * 1000.0 / static_cast<double>(elapsedMs));
}

// The graphics surface stores each row wider than the picture when the width
// does not fill the driver's row. bytesPerPixel is 2 for a 10-bit row and
// 1 for an 8-bit row. An unknown format passes 0. That is a measurement of
// the row, not a choice of chip.
inline bool graphicsRowWiderThanPicture(int pictureWidth, int rowBytes, int bytesPerPixel)
{
    if (pictureWidth <= 0 || rowBytes <= 0 || bytesPerPixel <= 0)
        return false;
    return rowBytes > pictureWidth * bytesPerPixel;
}

// Bytes of one visible row. Padding past this is not part of the picture.
inline int visibleGraphicsRowBytes(int pictureWidth, int bytesPerPixel)
{
    if (pictureWidth <= 0 || bytesPerPixel <= 0)
        return 0;
    return pictureWidth * bytesPerPixel;
}

// Copies one visible row. A driver row may be wider; those extra bytes stay
// out of the window. A row shorter than the picture is refused.
inline bool copyVisibleGraphicsRow(const uint8_t *src, int rowBytes, uint8_t *dst, int pictureWidth, int bytesPerPixel)
{
    const int visible = visibleGraphicsRowBytes(pictureWidth, bytesPerPixel);
    if (!src || !dst || visible <= 0 || rowBytes < visible)
        return false;
    memcpy(dst, src, static_cast<size_t>(visible));
    return true;
}

// How a measured hardware picture is drawn. No chip is named.
// PutAsIs is the direct copy, used when the row already matches and when the
// format is unknown. CopyVisible keeps the decode on the chip and copies only
// the visible pixels of a wider row. LeaveOnProcessor is a row too short to
// hold the picture.
enum class GraphicsRowDraw {
    PutAsIs,
    CopyVisible,
    LeaveOnProcessor
};

inline GraphicsRowDraw graphicsRowDraw(int pictureWidth, int rowBytes, int bytesPerPixel, bool measured)
{
    if (!measured || bytesPerPixel <= 0)
        return GraphicsRowDraw::PutAsIs;
    const int visible = visibleGraphicsRowBytes(pictureWidth, bytesPerPixel);
    if (visible <= 0 || rowBytes < visible)
        return GraphicsRowDraw::LeaveOnProcessor;
    if (rowBytes > visible)
        return GraphicsRowDraw::CopyVisible;
    return GraphicsRowDraw::PutAsIs;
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

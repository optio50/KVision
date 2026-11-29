#ifndef HWDECODE_DECISION_H
#define HWDECODE_DECISION_H

#include <QString>
#include <QVariantMap>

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

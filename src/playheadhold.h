#ifndef PLAYHEADHOLD_H
#define PLAYHEADHOLD_H

#include <QObject>
#include <QtGlobal>

// A seek holds the playhead on the target. The picture from before the seek
// stays on screen for a few frames, and that clock must not move the playhead
// or the other tiles. A frame replaces the hold once it is within this long
// of the target.
constexpr qint64 kPlayheadArriveMs = 1000;

inline bool frameReachesPlayheadHold(qint64 frameMs, qint64 holdMs, qint64 arriveMs = kPlayheadArriveMs)
{
    if (holdMs <= 0)
        return true;
    if (frameMs <= 0)
        return false;
    const qint64 gap = frameMs > holdMs ? frameMs - holdMs : holdMs - frameMs;
    return gap <= arriveMs;
}

// QML calls this. The numbers are the same as frameReachesPlayheadHold.
class PlayheadHold : public QObject
{
    Q_OBJECT
public:
    explicit PlayheadHold(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE bool reached(double frameMs, double holdMs) const
    {
        return frameReachesPlayheadHold(static_cast<qint64>(frameMs), static_cast<qint64>(holdMs));
    }
};

#endif

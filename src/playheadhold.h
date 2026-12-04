#ifndef PLAYHEADHOLD_H
#define PLAYHEADHOLD_H

#include <QObject>
#include <QtGlobal>

// A seek holds the playhead on the target. The picture from before the seek
// stays on screen for a few frames, and that clock must not move the playhead
// or the other tiles. A frame replaces the hold once it is within this long
// of the target. A picture that belongs to this seek also replaces the hold
// when the camera started at another recording, which is what an event camera
// does when the target is a gap.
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

enum class PlayheadTick {
    Stay,   // a seek is waiting and this clock is not the new picture
    Follow, // the reported frame is the playhead
    Coast   // no seek is waiting and no frame clock is in, so the line steps on its own
};

inline PlayheadTick playheadTick(qint64 frameMs, qint64 holdMs, bool frameFromThisSeek)
{
    if (frameMs > 0 && (frameFromThisSeek || frameReachesPlayheadHold(frameMs, holdMs)))
        return PlayheadTick::Follow;
    if (holdMs > 0)
        return PlayheadTick::Stay;
    return PlayheadTick::Coast;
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

    // frameFromThisSeek is true when the player has a picture from the seek
    // that is in progress. That picture is followed even if it is not the time
    // that was requested.
    Q_INVOKABLE bool follow(double frameMs, double holdMs, bool frameFromThisSeek) const
    {
        return playheadTick(static_cast<qint64>(frameMs), static_cast<qint64>(holdMs), frameFromThisSeek)
            == PlayheadTick::Follow;
    }
};

#endif

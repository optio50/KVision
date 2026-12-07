#ifndef PTZSNAPSHOT_H
#define PTZSNAPSHOT_H

#include <QString>

// The moving lens of a dual-lens PTZ is still on its park preset. A still taken now is that view.
// A position newer than the last park, or the first few seconds after the park message, is the slew
// home or a move that has already started.
inline bool ptzLensIsParked(bool tracking, bool returnSlew, qint64 movedAt, qint64 parkedAt,
                            qint64 now, qint64 moveFreshMs)
{
    if (tracking)
        return false;
    if (movedAt > parkedAt && movedAt > 0 && now - movedAt <= moveFreshMs)
        return false;
    if (returnSlew && movedAt == 0 && parkedAt > 0 && now - parkedAt <= moveFreshMs)
        return false;
    return true;
}

// One parked still per stay. Another wide-lens report keeps the still already asked for, until that
// still is older than freshMs or the lens has been home again since it was asked for.
inline bool ptzWantParkedStill(bool parked, qint64 shotAt, qint64 parkedAt, qint64 now, qint64 freshMs)
{
    if (!parked)
        return false;
    if (shotAt <= 0)
        return true;
    if (parkedAt > shotAt)
        return true;
    return now - shotAt > freshMs;
}

// The parked still stands in for the first picture of a Tracking line written at `now`.
inline bool ptzParkedStillCoversFirst(qint64 shotAt, qint64 parkedAt, qint64 now, qint64 freshMs)
{
    if (shotAt <= 0 || now < shotAt)
        return false;
    if (parkedAt > shotAt)
        return false;
    return now - shotAt <= freshMs;
}

// On these cameras the moving lens is the lower channel and the wide lens is the higher one.
// A report from the wide lens is what asks for the parked still.
inline bool ptzChannelGetsParkedStill(int lensChannel, int eventChannel)
{
    return lensChannel > 0 && eventChannel > lensChannel;
}

inline bool ptzSnapshotKindIsParked(const QString &kind)
{
    return kind == QLatin1String("parked");
}

// How many picture downloads one camera is asked for at once.
constexpr int kMaxPictureDownloads = 2;

// A picture the recorder is already storing waits when a snapshot KVision asks for is still
// going out, or when that many downloads are already in progress. Waiting keeps the picture.
// It is fetched after the snapshot.
inline bool storedEventPictureWaits(bool snapshotWaiting, int downloadsInFlight, int maxDownloads)
{
    if (snapshotWaiting)
        return true;
    return downloadsInFlight >= maxDownloads;
}

// A snapshot of this moment. The parked still is one, because the lens is about to move.
// A picture a rule asked another camera for is the other: the visit is happening now.
// "Asked" is the file kind from pictureAskedKind().
inline bool kvisionSnapshotGoesFirst(const QString &kind)
{
    return ptzSnapshotKindIsParked(kind) || kind == QLatin1String("Asked");
}

// A snapshot KVision asks the camera for waits only for other snapshots. A picture the
// recorder is already storing does not hold it. A snapshot of this moment does not wait
// at all. The stored picture is fetched after that request has been sent.
inline bool kvisionSnapshotWaits(int snapshotsInFlight, int maxSnapshots, bool goesFirst)
{
    if (goesFirst)
        return false;
    return snapshotsInFlight >= maxSnapshots;
}

#endif

#ifndef EVENTSTREAM_H
#define EVENTSTREAM_H

// A canceled alert stream is left closed only when nothing still wants it.
// The stall watchdog cancels a quiet stream so the retry can reopen it.
// The detection log holds a camera with no tile, and that cancel must retry.
// A cancel with no tile and no log hold is a tile that left.
inline bool dropCanceledEventStream(bool canceled, int watchers, bool logHold)
{
    return canceled && watchers <= 0 && !logHold;
}

#endif

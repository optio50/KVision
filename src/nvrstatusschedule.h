#ifndef NVRSTATUSSCHEDULE_H
#define NVRSTATUSSCHEDULE_H

// How long to wait before the next recorder-status check.
// consecutiveErrors counts finished checks in a row that still show an error,
// including the one that just finished. Zero means that check was clean.
// A clean result waits five minutes. The first two error waits are 15 seconds,
// then the wait doubles until it is five minutes again.
inline int nvrStatusNextWaitMs(int consecutiveErrors)
{
    if (consecutiveErrors <= 0)
        return 300000;
    if (consecutiveErrors <= 2)
        return 15000;
    if (consecutiveErrors == 3)
        return 30000;
    if (consecutiveErrors == 4)
        return 60000;
    if (consecutiveErrors == 5)
        return 120000;
    return 300000;
}

#endif

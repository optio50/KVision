#ifndef WINDOWLOCK_H
#define WINDOWLOCK_H

// The new window may open the settings file only after it holds the life lock.
// Ten seconds of waiting does not count as the previous window being gone.
// Single-instance mode off, an auxiliary window, and the background logger do not wait.
inline bool windowMayOpenSettings(bool lifeLockHeld, bool singleApplication, bool auxiliary, bool headless)
{
    if (auxiliary || headless || !singleApplication)
        return true;
    return lifeLockHeld;
}

// A wait that ended without the lock is a give-up, however long it ran.
inline bool lifeLockWaitGaveUp(bool gotLock, int waitedMs)
{
    (void)waitedMs;
    return !gotLock;
}

#endif

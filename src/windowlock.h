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

// One hundred milliseconds without the event-stream lock is still a give-up.
inline bool eventLockWaitGaveUp(bool gotLock, int waitedMs)
{
    (void)waitedMs;
    return !gotLock;
}

// A normal window opens detection streams only after it holds the lock.
// An auxiliary window does not take this lock.
inline bool windowMayOpenEventStreams(bool eventLockHeld, bool auxiliary)
{
    if (auxiliary)
        return true;
    return eventLockHeld;
}

#endif

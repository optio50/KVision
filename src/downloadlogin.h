#ifndef DOWNLOADLOGIN_H
#define DOWNLOADLOGIN_H

// One download click shares one recorder login. The search thread, Stop, and
// the destructor each release that login at most once.
struct DownloadHold {
    long userId = -1;
    bool abandon = false;
    bool handedOff = false;
    bool released = false;
};

enum class DownloadHoldEnd { SearchReleases, DestructorReleases, LambdaReleases, GuiOwns };

inline DownloadHoldEnd downloadHoldOnSearchExit(DownloadHold *hold, bool stopRequested)
{
    if (!hold || hold->released)
        return DownloadHoldEnd::GuiOwns;
    if (hold->abandon || stopRequested) {
        hold->released = true;
        hold->userId = -1;
        return DownloadHoldEnd::SearchReleases;
    }
    hold->handedOff = true;
    return DownloadHoldEnd::GuiOwns;
}

// Stop while the dialog stays open. A handoff the GUI does not own yet is released here,
// because the queued lambda would otherwise see abandon and drop the login.
inline DownloadHoldEnd downloadHoldOnStop(DownloadHold *hold, bool guiOwns)
{
    if (!hold)
        return DownloadHoldEnd::GuiOwns;
    hold->abandon = true;
    if (guiOwns || hold->released)
        return DownloadHoldEnd::GuiOwns;
    if (hold->handedOff && hold->userId >= 0) {
        hold->released = true;
        hold->userId = -1;
        return DownloadHoldEnd::SearchReleases;
    }
    return DownloadHoldEnd::GuiOwns;
}

inline DownloadHoldEnd downloadHoldOnLambda(DownloadHold *hold)
{
    if (!hold || hold->released)
        return DownloadHoldEnd::GuiOwns;
    if (hold->abandon) {
        if (hold->userId >= 0) {
            hold->released = true;
            hold->userId = -1;
            return DownloadHoldEnd::LambdaReleases;
        }
        return DownloadHoldEnd::GuiOwns;
    }
    // The GUI owns the ref. Clearing userId stops the destructor from releasing it too.
    hold->userId = -1;
    hold->handedOff = true;
    return DownloadHoldEnd::GuiOwns;
}

inline DownloadHoldEnd downloadHoldOnDestroy(DownloadHold *hold)
{
    if (!hold)
        return DownloadHoldEnd::GuiOwns;
    hold->abandon = true;
    if (hold->released || hold->userId < 0)
        return DownloadHoldEnd::GuiOwns;
    hold->released = true;
    hold->userId = -1;
    return DownloadHoldEnd::DestructorReleases;
}

// Whether this row may call NET_DVR_Login_V40. A corrected password is allowed
// once the failed attempt has been released. A password the guard already refused is not.
struct DownloadAttempt {
    bool present = false;
    bool sameUser = false;
    bool samePassword = false;
    bool succeeded = false;
    int refCount = 0;
};

enum class DownloadAcquire { Login, Reuse, Blocked };

inline DownloadAcquire downloadAcquireDecision(bool guardRefused, const DownloadAttempt &attempt)
{
    if (guardRefused)
        return DownloadAcquire::Blocked;
    if (!attempt.present)
        return DownloadAcquire::Login;
    if (attempt.sameUser && attempt.samePassword && attempt.succeeded)
        return DownloadAcquire::Reuse;
    if (attempt.sameUser && attempt.samePassword)
        return DownloadAcquire::Blocked;
    if (attempt.succeeded || attempt.refCount > 0)
        return DownloadAcquire::Blocked;
    return DownloadAcquire::Login;
}

#endif

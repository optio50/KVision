#ifndef ZONEAUTH_H
#define ZONEAUTH_H

#include "loginguard.h"

// Zone rule pages wait until the detection stream has been accepted. They go
// out one at a time. A refused password stops the rest. HTTP 403 and 404 mean
// the page is not there, and the next page is still sent.

inline bool zoneStreamAccepted(int httpStatus)
{
    return httpStatus == 200;
}

// HTTP 401, or a challenge this reply already aborted, is a refused password.
inline bool zonePageIsRefusal(int httpStatus, bool challengeAborted)
{
    return challengeAborted || LoginGuard::isHttpAuthRefusal(httpStatus);
}

// The next page is sent only after the stream accepted the login and this
// password has not been refused.
inline bool zoneShouldSendPage(bool streamAccepted, bool alreadyRefused)
{
    return streamAccepted && !alreadyRefused;
}

#endif

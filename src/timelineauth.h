#ifndef TIMELINEAUTH_H
#define TIMELINEAUTH_H

// A timeline search that was refused does not fall through to the SDK login.
inline bool timelineStartsSdk(bool refused, int httpStatus)
{
    return !refused && httpStatus != 401;
}

// Channel 1 and below is a camera on its own. It uses the SDK search and does not post HTTP.
inline bool timelinePostsHttp(int channelId, bool refused)
{
    return channelId > 1 && !refused;
}

#endif

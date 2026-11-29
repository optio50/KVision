#ifndef SPANAUTH_H
#define SPANAUTH_H

// A refused recording-span login does not continue to the next channel.
inline bool spanAsksAnotherChannel(int httpStatus, bool alreadyRefused)
{
    return httpStatus != 401 && !alreadyRefused;
}

#endif

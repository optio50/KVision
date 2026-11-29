#ifndef TALKAUTH_H
#define TALKAUTH_H

#include "loginguard.h"

// A talk request sends the password once. A camera that asks again does not
// get a second answer, and a password this process already saw refused is
// not sent at all.
inline bool talkShouldSendPassword(bool alreadyRefused, bool alreadyTriedThisReply)
{
    return shouldSendPassword(alreadyRefused, alreadyTriedThisReply);
}

#endif

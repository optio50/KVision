#ifndef STATUSLOGIN_H
#define STATUSLOGIN_H

// What a failed recorder-status read does with the login it just used.
// The private login is the one getSession stores. The shared login is the one
// playback, smart search, and target boxes hold. Logging the shared one out
// would cut those off, so it stays and the retry opens a new private login.
struct StatusLoginRetry {
    bool logoutPrivate = false;
    bool logoutShared = false;
    bool openNewLogin = false;
};

// failedIsPrivate and failedIsShared say which cache holds the user id that
// just failed. When one id is in both caches it is the shared login.
inline StatusLoginRetry statusLoginRetry(bool failedIsPrivate, bool failedIsShared)
{
    StatusLoginRetry retry;
    retry.logoutPrivate = failedIsPrivate && !failedIsShared;
    retry.logoutShared = false;
    retry.openNewLogin = failedIsPrivate || failedIsShared;
    return retry;
}

// A check the user did not ask for does not send a password this process already saw refused.
// That includes the five-minute check and the shorter checks after an error.
// Check now is one more try. A successful try drops the refusal. A rejected try records it again.
inline bool statusMayLogin(bool userAsked, bool alreadyRefused)
{
    return userAsked || !alreadyRefused;
}

// Offline is decided from the read after the retry. A successful new login
// does not mark a multi-channel recorder offline. A one- or two-channel
// camera, and a device that does not support the read, stay off that alarm.
inline bool markRecorderOfflineAfterStatus(bool gotWorkState, bool standaloneCamera,
                                           bool notSupported, bool checkOffline)
{
    return checkOffline && !gotWorkState && !standaloneCamera && !notSupported;
}

#endif

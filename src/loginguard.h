#ifndef LOGINGUARD_H
#define LOGINGUARD_H

#include <QString>

// One refusal flag for the whole process.
// A wrong password is tried once. A different password is tried again.
// A username the recorder says is missing is not tried again with any password,
// until the saved username changes.
// A timeout, a dropped connection, a missing page, or HTTP 403 is not a refusal.
// HTTP 403 is how these cameras reject one address (the detection stream on a PTZ)
// while the same password still opens the live picture and the SDK login.
// Only HTTP 401, an SDK user/password error, or an unknown-username error records a refusal.
class LoginGuard
{
public:
    static LoginGuard &instance();

    // True when this host, user and password were refused earlier in this process.
    bool isRefused(const QString &host, const QString &user, const QString &password) const;

    void refuse(const QString &host, const QString &user, const QString &password);

    // SDK NET_DVR_GetLastError values that mean the password was rejected.
    static bool isSdkAuthFailure(unsigned long error);

    // NET_DVR_USERNOTEXIST (47) and NET_DVR_USERNAME_NOT_EXIST (152).
    static bool isSdkUnknownUser(unsigned long error);

    // Records a missing username, or a rejected password. Other errors do nothing.
    void noteSdkLoginError(unsigned long error, const QString &host, const QString &user, const QString &password);

    // Drops the refusal for this host and user. Other recorders stay refused.
    void forget(const QString &host, const QString &user);

    // HTTP 401 is a rejected password. HTTP 403 is not.
    static bool isHttpAuthRefusal(int status);

    void clear();

private:
    static QString hostKey(const QString &host);
    static QString mapKey(const QString &host, const QString &user);
    void refuseUser(const QString &host, const QString &user);
};

// A password this process already saw refused is not sent, and one challenge
// is answered once. Talk and the archive timeline both use this.
inline bool shouldSendPassword(bool alreadyRefused, bool alreadyTriedThisReply)
{
    return !alreadyRefused && !alreadyTriedThisReply;
}

#endif

#include "loginguard.h"

#include <QHash>
#include <QSet>
#include <mutex>

namespace {
struct Store {
    std::mutex mutex;
    // "host\nuser" -> the password that was refused. A new password does not match.
    QHash<QString, QString> refusedPassword;
    // "host\nuser" the recorder said does not exist. Any password stays refused.
    QSet<QString> refusedUsers;
};

Store &store()
{
    static Store s;
    return s;
}
}

LoginGuard &LoginGuard::instance()
{
    static LoginGuard guard;
    return guard;
}

QString LoginGuard::hostKey(const QString &host)
{
    QString h = host.trimmed();
    if (h.startsWith(QLatin1String("http://"), Qt::CaseInsensitive))
        h = h.mid(7);
    if (h.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))
        h = h.mid(8);
    const int slash = h.indexOf(QLatin1Char('/'));
    if (slash >= 0)
        h = h.left(slash);
    const int colon = h.indexOf(QLatin1Char(':'));
    if (colon >= 0)
        h = h.left(colon);
    return h;
}

QString LoginGuard::mapKey(const QString &host, const QString &user)
{
    return hostKey(host) + QLatin1Char('\n') + user.trimmed();
}

bool LoginGuard::isRefused(const QString &host, const QString &user, const QString &password) const
{
    if (hostKey(host).isEmpty() || user.trimmed().isEmpty() || password.isEmpty())
        return false;
    std::lock_guard<std::mutex> lock(store().mutex);
    const QString key = mapKey(host, user);
    if (store().refusedUsers.contains(key))
        return true;
    const auto it = store().refusedPassword.constFind(key);
    return it != store().refusedPassword.cend() && it.value() == password;
}

void LoginGuard::refuse(const QString &host, const QString &user, const QString &password)
{
    if (hostKey(host).isEmpty() || user.trimmed().isEmpty() || password.isEmpty())
        return;
    std::lock_guard<std::mutex> lock(store().mutex);
    store().refusedPassword.insert(mapKey(host, user), password);
}

void LoginGuard::refuseUser(const QString &host, const QString &user)
{
    if (hostKey(host).isEmpty() || user.trimmed().isEmpty())
        return;
    std::lock_guard<std::mutex> lock(store().mutex);
    store().refusedUsers.insert(mapKey(host, user));
}

bool LoginGuard::isSdkUnknownUser(unsigned long error)
{
    // NET_DVR_USERNOTEXIST, NET_DVR_USERNAME_NOT_EXIST.
    return error == 47 || error == 152;
}

void LoginGuard::noteSdkLoginError(unsigned long error, const QString &host, const QString &user,
                                   const QString &password)
{
    if (isSdkUnknownUser(error))
        refuseUser(host, user);
    else if (isSdkAuthFailure(error))
        refuse(host, user, password);
}

bool LoginGuard::isHttpAuthRefusal(int status)
{
    return status == 401;
}

bool LoginGuard::isSdkAuthFailure(unsigned long error)
{
    // NET_DVR_PASSWORD_ERROR, NET_DVR_PASSWORD_FORMAT_ERROR, NET_DVR_USER_LOCKED,
    // NET_DVR_IPC_PASSWORD_ERROR. A locked user is included so a later call does not
    // extend the lock.
    return error == 1 || error == 26 || error == 153 || error == 2193;
}

void LoginGuard::forget(const QString &host, const QString &user)
{
    if (hostKey(host).isEmpty() || user.trimmed().isEmpty())
        return;
    std::lock_guard<std::mutex> lock(store().mutex);
    const QString key = mapKey(host, user);
    store().refusedPassword.remove(key);
    store().refusedUsers.remove(key);
}

void LoginGuard::clear()
{
    std::lock_guard<std::mutex> lock(store().mutex);
    store().refusedPassword.clear();
    store().refusedUsers.clear();
}

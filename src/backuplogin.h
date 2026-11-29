#ifndef BACKUPLOGIN_H
#define BACKUPLOGIN_H

#include "recordersecrets.h"

#include <QString>

// The login a backup uses for one camera.
// A login saved for that camera wins. Otherwise the password saved with the
// recorder, or with the standalone camera, is the one that is sent.
struct BackupLogin {
    QString user;
    QString pass;
    bool own = false;
};

inline BackupLogin backupLoginFor(const QString &recorderUser, const QString &recorderPass,
                                  bool haveOwn, const QString &ownUser, const QString &ownPass)
{
    BackupLogin login;
    if (haveOwn && !ownUser.isEmpty() && !ownPass.isEmpty()) {
        login.user = ownUser;
        login.pass = ownPass;
        login.own = true;
        return login;
    }
    login.user = recorderUser;
    login.pass = recorderPass;
    return login;
}

// The password saved with this recorder or standalone camera. The list's own
// field wins. An empty field is read from the secret file.
inline QString savedRecorderPassword(const QString &configFile, const QString &recorderIp,
                                    const QString &recorderUser, const QString &jsonPassword)
{
    if (!jsonPassword.isEmpty())
        return jsonPassword;
    return RecorderSecrets::passwordFor(configFile, recorderIp, recorderUser);
}

// Login for one device. deviceIp is the camera's own address, or the recorder's
// address when the call logs into the recorder itself. A login saved for that
// address replaces the recorder password. A missing one leaves the recorder password.
inline BackupLogin loginForSavedDevice(const QString &configFile, const QString &recorderIp,
                                      const QString &recorderUser, const QString &jsonPassword,
                                      const QString &deviceIp)
{
    const QString recPass = savedRecorderPassword(configFile, recorderIp, recorderUser, jsonPassword);
    QString ownUser;
    QString ownPass;
    const bool haveOwn = RecorderSecrets::takeCameraLogin(configFile, deviceIp, &ownUser, &ownPass);
    return backupLoginFor(recorderUser, recPass, haveOwn, ownUser, ownPass);
}

#endif // BACKUPLOGIN_H

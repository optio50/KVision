#ifndef SETTINGSSEAL_H
#define SETTINGSSEAL_H

#include <QString>

// Owner read and write only. Group and other are cleared.
void restrictConfigFile(const QString &path);

// Moves CameraLogins and overlay camPass into the secret file, then removes them
// from this ini. Secrets are written before the ini is stripped. A .cfg backup is
// not a settings file and is left alone.
bool migrateOneSettingsFile(const QString &path);

// Live file, its .bak, and every daily copy. Holds <config>.migrate.lock.
bool migrateSettingsTree(const QString &configPath);

// Migration first, then the daily copy and the .bak, then mode 600.
// This is the first work Config does with an existing settings file.
bool prepareSettingsOnStartup(const QString &configPath);

#endif

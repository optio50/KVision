#ifndef BACKUPKEY_H
#define BACKUPKEY_H

#include <QString>

// Which key opens a .cfg file. The key itself is not stored in the sidecar.
// A sidecar written before this change has no exportKey field and stays on the historical key.
enum class BackupKeyId { Legacy, Install };

inline BackupKeyId backupKeyIdFor(bool sidecarHasExportKey, const QString &exportKeyField)
{
    if (sidecarHasExportKey && exportKeyField == QLatin1String("install"))
        return BackupKeyId::Install;
    return BackupKeyId::Legacy;
}

#endif

#ifndef BACKUPNOTICE_H
#define BACKUPNOTICE_H

#include <QList>
#include <QString>
#include <QStringList>

// Facts shown while a camera configuration backup runs, and again when it finishes.
// "Checked" means the 29 Nov 2026 cycle: a camera of that model and firmware accepted an
// export and then took the file back. A matching model and firmware is a fair bet. Anything
// else is an export only until that model has been through the same cycle.

enum class BackupRestoreStanding {
    Proven,
    SiblingFirmware, // same V5.7.23 line as the checked G2 cameras; this model was not put back
    Unchecked
};

struct BackupSavedNote {
    QString name;
    QString model;
    QString firmware;
};

// One camera in a finished "Back up all cameras" list. problem is empty when the file was saved.
struct BackupBatchLine {
    QString name;
    QString ip;
    QString problem;
};

inline bool backupFirmwareIs(const QString &have, const char *want)
{
    const QString version = QString::fromLatin1(want);
    const QString got = have.trimmed();
    if (got == version)
        return true;
    if (!got.startsWith(version) || got.size() == version.size())
        return false;
    return got.at(version.size()).isSpace();
}

inline BackupRestoreStanding backupRestoreStanding(const QString &model, const QString &firmware)
{
    const QString id = model.trimmed();
    const auto same = [&](const char *knownModel, const char *knownFirmware) {
        return id == QLatin1String(knownModel) && backupFirmwareIs(firmware, knownFirmware);
    };
    if (same("DS-2CD2347G2-LSU/SL", "V5.7.23")
        || same("DT387G2P-LSU/SL", "V5.7.20")
        || same("DS-2CD2387G3-LIS2UY/SL", "V5.8.40")
        || same("DS-2CD2483G2-I", "V5.7.23"))
        return BackupRestoreStanding::Proven;
    if (same("DS-2CD2387G2-LSU/SL", "V5.7.23"))
        return BackupRestoreStanding::SiblingFirmware;
    return BackupRestoreStanding::Unchecked;
}

// The standing facts. Shown as soon as a backup starts, and kept in the report when it finishes.
// No site names: every install shows this same paragraph.
inline QString backupFactsParagraph()
{
    return QStringLiteral(
        "A backup file holds that camera's own settings. The NVR's users, recording schedule, "
        "and the NVR's own settings stay on the NVR. A file is kept when the camera accepts the export. "
        "A saved camera whose model and firmware have already been restored is a fair bet to put back. "
        "A saved file from a camera that has not been through that check is an export only. "
        "A new file can be put back only while backup.key in the KVision config folder stays the same file.");
}

inline QString backupSavedLine(const BackupSavedNote &cam)
{
    const QString model = cam.model.trimmed();
    const QString firmware = cam.firmware.trimmed();
    QString inside;
    if (!firmware.isEmpty())
        inside = QStringLiteral("This camera has firmware %1").arg(firmware);
    if (!model.isEmpty())
        inside = inside.isEmpty() ? model : QStringLiteral("%1, %2").arg(model, inside);
    if (inside.isEmpty())
        return cam.name;
    return QStringLiteral("%1 (%2)").arg(cam.name, inside);
}

// A few words for the batch list. The full message stays in the log and on a single-camera backup.
inline QString backupShortReason(const QString &message)
{
    const QString m = message.trimmed();
    if (m.startsWith(QLatin1String("no login saved")))
        return QStringLiteral("no password");
    if (m.startsWith(QLatin1String("login refused")))
        return QStringLiteral("login refused");
    if (m.startsWith(QLatin1String("cannot reach")))
        return QStringLiteral("no answer");
    if (m.startsWith(QLatin1String("this camera does not report")))
        return QStringLiteral("no camera details");
    if (m.startsWith(QLatin1String("could not read the backup key")))
        return QStringLiteral("backup key unreadable");
    if (m.startsWith(QLatin1String("export failed")))
        return QStringLiteral("export failed");
    if (m.startsWith(QLatin1String("could not save the file")))
        return QStringLiteral("could not save the file");
    if (m.size() <= 32)
        return m;
    return m.left(32).trimmed() + QStringLiteral("...");
}

// One line per camera for a finished batch. A saved camera says it was successful.
// A camera that was skipped or failed has a short reason on that same line.
inline QString backupBatchLine(const BackupBatchLine &cam)
{
    const QString name = cam.name.trimmed().isEmpty() ? QStringLiteral("Camera") : cam.name.trimmed();
    const QString ip = cam.ip.trimmed();
    const QString who = ip.isEmpty() ? name : QStringLiteral("%1 %2").arg(name, ip);
    const QString problem = cam.problem.trimmed();
    if (problem.isEmpty())
        return QStringLiteral("%1: successful").arg(who);
    return QStringLiteral("%1: %2").arg(who, backupShortReason(problem));
}

inline QString backupBatchReport(const QList<BackupBatchLine> &cams)
{
    QStringList lines;
    lines << backupFactsParagraph().toHtmlEscaped();
    for (const BackupBatchLine &cam : cams) {
        const QString line = backupBatchLine(cam).toHtmlEscaped();
        if (cam.problem.trimmed().isEmpty())
            lines << line;
        else
            lines << QStringLiteral("<font color=\"#ff3333\">%1</font>").arg(line);
    }
    return lines.join(QStringLiteral("<br>"));
}

// Per-camera lines for the files a single backup actually saved, then the standing facts.
inline QString backupOutcomeFacts(const QList<BackupSavedNote> &saved)
{
    QStringList proven, sibling, unchecked;
    for (const BackupSavedNote &cam : saved) {
        const QString who = backupSavedLine(cam);
        switch (backupRestoreStanding(cam.model, cam.firmware)) {
        case BackupRestoreStanding::Proven:
            proven << who;
            break;
        case BackupRestoreStanding::SiblingFirmware:
            sibling << who;
            break;
        case BackupRestoreStanding::Unchecked:
            unchecked << who;
            break;
        }
    }
    QStringList parts;
    if (!proven.isEmpty())
        parts << QStringLiteral("Checked model and firmware: %1.").arg(proven.join(QStringLiteral(", ")));
    if (!sibling.isEmpty())
        parts << QStringLiteral("Same firmware as a model that was restored, this model was not: %1.")
                     .arg(sibling.join(QStringLiteral(", ")));
    if (!unchecked.isEmpty())
        parts << QStringLiteral("Unchecked, export only: %1.").arg(unchecked.join(QStringLiteral(", ")));
    parts << backupFactsParagraph();
    return parts.join(QLatin1Char('\n'));
}

#endif // BACKUPNOTICE_H

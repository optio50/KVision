#include "settingsseal.h"

#include "recordersecrets.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSettings>
#include <QVector>

void restrictConfigFile(const QString &path)
{
    if (path.isEmpty() || !QFile::exists(path))
        return;
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

namespace {
bool fileContainsCameraSecret(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = file.readAll();
    return raw.contains("CameraLogins") || raw.contains("camPass");
}

QString iniUnquote(const QString &value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.size() < 2 || !trimmed.startsWith(QLatin1Char('"')) || !trimmed.endsWith(QLatin1Char('"')))
        return trimmed;
    QString out;
    out.reserve(trimmed.size() - 2);
    const QString inner = trimmed.mid(1, trimmed.size() - 2);
    for (int i = 0; i < inner.size(); ++i) {
        if (inner.at(i) == QLatin1Char('\\') && i + 1 < inner.size()) {
            const QChar next = inner.at(i + 1);
            if (next == QLatin1Char('\\') || next == QLatin1Char('"')) {
                out.append(next);
                ++i;
                continue;
            }
        }
        out.append(inner.at(i));
    }
    return out;
}

struct SavedLogin {
    QString ip;
    QString user;
    QString pass;
};

// QSettings splits an unquoted JSON value on commas and drops the quotes, so the
// password is read from the file text. A quoted value is the form QSettings writes.
bool readCameraLogins(const QString &path, QVector<SavedLogin> *logins, bool *parseFailed)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    bool inSection = false;
    while (!file.atEnd()) {
        QString line = QString::fromUtf8(file.readLine());
        if (line.endsWith(QLatin1Char('\n')))
            line.chop(1);
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';')) || trimmed.startsWith(QLatin1Char('#')))
            continue;
        if (trimmed.startsWith(QLatin1Char('['))) {
            inSection = trimmed.compare(QLatin1String("[CameraLogins]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inSection)
            continue;
        const int eq = trimmed.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            *parseFailed = true;
            continue;
        }
        const QJsonObject obj = QJsonDocument::fromJson(iniUnquote(trimmed.mid(eq + 1)).toUtf8()).object();
        SavedLogin login;
        login.ip = trimmed.left(eq).trimmed();
        login.user = obj.value(QStringLiteral("user")).toString();
        login.pass = obj.value(QStringLiteral("pass")).toString();
        if (login.user.isEmpty() && login.pass.isEmpty()) {
            *parseFailed = true;
            continue;
        }
        logins->append(login);
    }
    return true;
}
}

bool migrateOneSettingsFile(const QString &path)
{
    if (!QFile::exists(path))
        return true;
    if (!fileContainsCameraSecret(path)) {
        restrictConfigFile(path);
        return true;
    }

    QVector<SavedLogin> logins;
    bool parseFailed = false;
    if (!readCameraLogins(path, &logins, &parseFailed) || parseFailed)
        return false;

    QSettings settings(path, QSettings::IniFormat);
    const QString overlay = settings.value(QStringLiteral("overlayText")).toString();
    const bool sealOverlay = overlay.contains(QStringLiteral("camPass"));
    for (const SavedLogin &login : logins) {
        if (!RecorderSecrets::putCameraLogin(path, login.ip, login.user, login.pass))
            return false;
    }
    QString sealedOverlay;
    if (sealOverlay) {
        sealedOverlay = RecorderSecrets::sealOverlay(overlay, path);
        if (sealedOverlay.isEmpty() || sealedOverlay.contains(QStringLiteral("camPass")))
            return false;
    }

    settings.remove(QStringLiteral("CameraLogins"));
    if (sealOverlay)
        settings.setValue(QStringLiteral("overlayText"), sealedOverlay);
    settings.sync();
    restrictConfigFile(path);
    return !fileContainsCameraSecret(path);
}

bool migrateSettingsTree(const QString &configPath)
{
    if (configPath.isEmpty())
        return false;
    const QFileInfo info(configPath);
    QLockFile lock(configPath + QStringLiteral(".migrate.lock"));
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(5000))
        return false;

    const QString dailyPrefix = info.fileName() + QStringLiteral(".daily-");
    QDir dir(info.absolutePath().isEmpty() ? QDir::currentPath() : info.absolutePath());
    const QStringList dailies = dir.entryList(QStringList{dailyPrefix + QLatin1Char('*')}, QDir::Files, QDir::Name);
    QStringList paths;
    for (const QString &name : dailies)
        paths << dir.absoluteFilePath(name);
    const QString bak = configPath + QStringLiteral(".bak");
    if (QFile::exists(bak))
        paths << bak;
    if (QFile::exists(configPath))
        paths << configPath;

    for (const QString &path : paths) {
        if (!migrateOneSettingsFile(path))
            return false;
    }
    return true;
}

bool prepareSettingsOnStartup(const QString &configPath)
{
    if (configPath.isEmpty() || !QFile::exists(configPath))
        return true;
    if (!migrateSettingsTree(configPath))
        return false;

    const QFileInfo info(configPath);
    const QString dailyPrefix = info.fileName() + QStringLiteral(".daily-");
    const QString dailyName = info.absolutePath() + QLatin1Char('/') + dailyPrefix + QDate::currentDate().toString(Qt::ISODate);
    if (!QFile::exists(dailyName))
        QFile::copy(configPath, dailyName);
    restrictConfigFile(dailyName);

    QDir dir(info.absolutePath());
    const QStringList dailies = dir.entryList(QStringList{dailyPrefix + QLatin1Char('*')}, QDir::Files, QDir::Name);
    for (int i = 0; i < dailies.size() - 14; ++i)
        dir.remove(dailies.at(i));

    const QString backupFileName = configPath + QStringLiteral(".bak");
    QFile::remove(backupFileName);
    QFile::copy(configPath, backupFileName);
    restrictConfigFile(backupFileName);
    restrictConfigFile(configPath);
    return true;
}

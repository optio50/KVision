#ifndef SINGLEINSTANCE_H
#define SINGLEINSTANCE_H

#include <QFileInfo>
#include <QSettings>
#include <QString>
#include <QStringList>

// The settings path, without the rest of startup. --config wins. Otherwise this is
// Qt's user-scope ini path, the same place QSettings() would use.
// The first --config, -c, or --config= on the command line is the one that counts.
inline QString startupConfigPath(const QStringList &args, const QString &defaultDir, const QString &org,
                                 const QString &appName)
{
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if ((arg == QLatin1String("--config") || arg == QLatin1String("-c")) && i + 1 < args.size())
            return args.at(i + 1);
        if (arg.startsWith(QLatin1String("--config=")))
            return arg.mid(9);
    }
    QString dir = defaultDir;
    if (!org.isEmpty())
        dir += QLatin1Char('/') + org;
    return dir + QLatin1Char('/') + appName + QStringLiteral(".conf");
}

// FNV-1a of the absolute config path. Stable across processes, unlike qHash.
inline QString singleInstancePathHash(const QString &absoluteConfigPath)
{
    quint64 hash = 14695981039346656037ull;
    const QByteArray bytes = absoluteConfigPath.toUtf8();
    for (int i = 0; i < bytes.size(); ++i) {
        hash ^= quint64(static_cast<unsigned char>(bytes.at(i)));
        hash *= 1099511628211ull;
    }
    return QString::number(hash, 16).rightJustified(16, QLatin1Char('0'));
}

// Program name, user id, and the config path. Two configs do not share a socket.
inline QString singleInstanceSocketName(const QString &exeFileName, quint64 uid, const QString &absoluteConfigPath)
{
    const QString hash = singleInstancePathHash(absoluteConfigPath);
#ifdef Q_OS_UNIX
    return exeFileName + QStringLiteral("-kvision-socket-") + QString::number(uid) + QLatin1Char('-') + hash;
#else
    Q_UNUSED(uid);
    return exeFileName + QStringLiteral("-kvision-socket-") + hash;
#endif
}

// singleApplication from this file. A missing key stays on, which is the default.
inline bool readSingleApplication(const QString &path)
{
    QSettings settings(path, QSettings::IniFormat);
    return settings.value(QStringLiteral("singleApplication"), true).toBool();
}

#endif

#ifndef PICTUREPATH_H
#define PICTUREPATH_H

#include <QRegularExpression>
#include <QString>

// The file name of a saved event picture. HikvisionEvents::picturePath uses this
// so a later reader finds the same file the log line wrote.
inline QString savedPictureKey(const QString &address, int lens)
{
    QString a = address;
    a.replace(QRegularExpression(QStringLiteral("[^0-9A-Za-z.-]")), QStringLiteral("_"));
    if (lens > 0)
        a += QStringLiteral("_ch") + QString::number(lens);
    return a;
}

inline QString savedPicturePath(const QString &configDir, const QString &address, qint64 secs, int lens = 0,
                                const QString &kind = QString())
{
    QString slug;
    for (const QChar ch : kind.toLower()) {
        if (ch.isLetterOrNumber() && ch.unicode() < 128)
            slug += ch;
    }
    return configDir + QStringLiteral("/logs/pictures/") + savedPictureKey(address, lens) + QLatin1Char('_')
           + QString::number(secs) + (slug.isEmpty() ? QString() : QLatin1Char('-') + slug) + QStringLiteral(".jpg");
}

#endif

#ifndef HIKVISIONSEARCHTIME_H
#define HIKVISIONSEARCHTIME_H

#include <QDateTime>
#include <QString>

// Hikvision's recording search writes the recorder's local clock and then appends Z.
// That Z is not UTC. Treating it as UTC slides every span by the zone offset, so the
// blue bar ends hours before the recording does. Playback sends the clock as written.

inline QString hikvisionSearchStamp(const QDateTime &when)
{
    if (!when.isValid())
        return QString();
    return when.toLocalTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) + QLatin1Char('Z');
}

inline QDateTime hikvisionSearchWallTime(const QString &text)
{
    QString wall = text.trimmed();
    if (wall.endsWith(QLatin1Char('Z'), Qt::CaseInsensitive))
        wall.chop(1);
    const int tee = wall.lastIndexOf(QLatin1Char('T'));
    const int plus = wall.lastIndexOf(QLatin1Char('+'));
    const int minus = wall.lastIndexOf(QLatin1Char('-'));
    const int mark = plus > minus ? plus : minus;
    if (tee >= 0 && mark > tee)
        wall.truncate(mark);
    return QDateTime::fromString(wall, Qt::ISODate);
}

#endif

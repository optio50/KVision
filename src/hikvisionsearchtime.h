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

// Where the next page starts, or -1 when the search should stop.
// A page that does not end later than the one already kept is the same page again.
inline int hikvisionSearchNextPosition(int position, int pageCount, bool more, bool pageMoved)
{
    if (!more || pageCount <= 0 || !pageMoved || position >= 100000)
        return -1;
    const int next = position + pageCount;
    return next < 100000 ? next : -1;
}

// The next window when a recorder ignores the position and repeats the page.
// Empty when there is nothing later to ask for.
inline QDateTime hikvisionSearchContinueFrom(qint64 latestEndMs, const QDateTime &windowEnd, const QDateTime &alreadyFrom)
{
    if (latestEndMs <= 0)
        return QDateTime();
    const QDateTime next = QDateTime::fromMSecsSinceEpoch(latestEndMs + 1000);
    if (!next.isValid() || !windowEnd.isValid() || next >= windowEnd)
        return QDateTime();
    if (alreadyFrom.isValid() && next <= alreadyFrom)
        return QDateTime();
    return next;
}

#endif

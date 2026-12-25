#ifndef EVENTLOG_H
#define EVENTLOG_H

#include <QDateTime>
#include <QString>
#include <QStringList>

// Detection, frame, and other-event lines are kept for this long. Pictures are
// not part of this: they stay at the number chosen in the app.
constexpr int kEventLogKeepDays = 90;

// A line is stale when its leading "dd MMM yyyy HH:mm:ss" stamp is older than
// keepDays. A line with no stamp is kept.
bool eventLogLineIsStale(const QString &line, const QDateTime &now, int keepDays = kEventLogKeepDays);

// Rewrites path without stale lines. Returns true when the file changed.
bool trimEventLog(const QString &path, const QDateTime &now, int keepDays = kEventLogKeepDays);

// Rewrites path when its first line is stale. A fresh first line is left as it is,
// which is the normal case for a log that only grows at the end.
void trimEventLogIfStale(const QString &path, const QDateTime &now, int keepDays = kEventLogKeepDays);

// The "Other" detector adds this field when it changes a picture to Human, Vehicle,
// or Animal. It sits after the box and before "via".
inline bool detectionLogTakeReclassified(QStringList *parts)
{
    if (!parts || parts->isEmpty() || parts->last() != QLatin1String("reclassified"))
        return false;
    parts->removeLast();
    return true;
}

// The words Smart search and AI search put on that picture, after the event type.
inline QString detectionLogReclassifiedDetail(const QString &eventName)
{
    const QString mark = QStringLiteral("Mega detector");
    if (eventName.isEmpty())
        return mark;
    return eventName + QStringLiteral("  ·  ") + mark;
}

#endif

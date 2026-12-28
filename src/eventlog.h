#ifndef EVENTLOG_H
#define EVENTLOG_H

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QtGlobal>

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
// or Animal. It sits after the box and before "via". The word stays reclassified.
// A score, when one was saved, follows it: "reclassified 0.8400". Older lines have
// the word alone. The score is 0..1. A missing or unreadable score is -1.
inline bool detectionLogTakeReclassified(QStringList *parts, double *score = nullptr)
{
    if (score)
        *score = -1;
    if (!parts || parts->isEmpty())
        return false;
    const QString last = parts->last();
    if (last == QLatin1String("reclassified")) {
        parts->removeLast();
        return true;
    }
    const QString prefix = QStringLiteral("reclassified ");
    if (!last.startsWith(prefix))
        return false;
    parts->removeLast();
    bool ok = false;
    const double value = last.mid(prefix.size()).toDouble(&ok);
    if (ok && value >= 0.0 && value <= 1.0 && score)
        *score = value;
    return true;
}

// The field written on a new line. The word stays reclassified. A usable score is
// added after it. Older lines are left as they are.
inline QString detectionLogReclassifiedField(double score)
{
    QString field = QStringLiteral("reclassified");
    if (score >= 0.0 && score <= 1.0)
        field += QLatin1Char(' ') + QString::number(score, 'f', 4);
    return field;
}

// Whole percent for the Detection events cell, or -1 when the line has no score.
// The tiny bias keeps a stored score that lands just under a half, such as 0.845, on 85.
inline int detectionLogPercent(double score)
{
    if (!(score >= 0.0 && score <= 1.0))
        return -1;
    return qBound(0, qRound(score * 100.0 + 1e-6), 100);
}

// The words Smart search and AI search put on that picture, after the event type.
inline QString detectionLogReclassifiedDetail(const QString &eventName)
{
    const QString mark = QStringLiteral("YOLO26n");
    if (eventName.isEmpty())
        return mark;
    return eventName + QStringLiteral("  ·  ") + mark;
}

#endif

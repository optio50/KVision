#include "eventlog.h"

#include <QFile>
#include <QLocale>
#include <QSaveFile>

bool eventLogLineIsStale(const QString &line, const QDateTime &now, int keepDays)
{
    const QString text = line.trimmed();
    if (text.size() < 20 || keepDays < 1 || !now.isValid())
        return false;
    const QDateTime when = QLocale::c().toDateTime(text.left(20), QStringLiteral("dd MMM yyyy HH:mm:ss"));
    if (!when.isValid())
        return false;
    return when < now.addDays(-keepDays);
}

bool trimEventLog(const QString &path, const QDateTime &now, int keepDays)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        return false;
    QByteArray kept;
    bool dropped = false;
    while (!in.atEnd()) {
        const QByteArray line = in.readLine();
        if (eventLogLineIsStale(QString::fromUtf8(line), now, keepDays)) {
            dropped = true;
            continue;
        }
        kept.append(line);
    }
    in.close();
    if (!dropped)
        return false;

    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    if (out.write(kept) != kept.size()) {
        out.cancelWriting();
        return false;
    }
    return out.commit();
}

void trimEventLogIfStale(const QString &path, const QDateTime &now, int keepDays)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        return;
    const QByteArray first = in.readLine();
    in.close();
    if (!eventLogLineIsStale(QString::fromUtf8(first), now, keepDays))
        return;
    trimEventLog(path, now, keepDays);
}

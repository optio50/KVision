#ifndef DOWNLOADCLIP_H
#define DOWNLOADCLIP_H

#include <QString>
#include <QStringList>
#include <QtGlobal>

// pos is NET_DVR_GetDownloadPos: 100 finished, 200 a recorder error, negative an error.
// A quiet transfer is finished only once the recorder is already at 90 percent and the
// file is a real clip. A few kilobytes and a pause used to be reported as success.
inline bool downloadClipFinished(int pos, qint64 bytes, int stalledTicks)
{
    if (pos == 200 || pos < 0 || bytes <= 0)
        return false;
    if (pos == 100)
        return true;
    return bytes > 4096 && pos >= 90 && stalledTicks >= 3;
}

// One recording file is already the result. More than one is joined by copying.
inline bool downloadPartsShouldJoin(int partCount)
{
    return partCount > 1;
}

// Concat-demuxer list. A quote or backslash in a path is escaped inside the quotes.
inline QString downloadConcatList(const QStringList &paths)
{
    QString list;
    for (const QString &path : paths) {
        QString escaped = path;
        escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        escaped.replace(QLatin1Char('\''), QStringLiteral("\\'"));
        list += QStringLiteral("file '");
        list += escaped;
        list += QStringLiteral("'\n");
    }
    return list;
}

#endif

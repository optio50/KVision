#ifndef FFMPEGERRORTAIL_H
#define FFMPEGERRORTAIL_H

#include <QByteArray>
#include <QString>
#include <QStringList>

// The convert keeps reading ffmpeg's error text. A full pipe stops the process.
// Only the tail is kept, which is enough for the failure line.
inline QByteArray appendFfmpegErrorTail(const QByteArray &tail, const QByteArray &chunk, int maxBytes = 8192)
{
    if (chunk.isEmpty())
        return tail;
    QByteArray next = tail;
    next += chunk;
    if (maxBytes < 1)
        maxBytes = 1;
    if (next.size() > maxBytes)
        next = next.right(maxBytes);
    return next;
}

inline QString ffmpegErrorSummary(const QByteArray &tail)
{
    const QString text = QString::fromUtf8(tail).trimmed();
    if (text.isEmpty())
        return QString();
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = lines.size() - 1; i >= 0; --i) {
        const QString line = lines.at(i).trimmed();
        if (!line.isEmpty())
            return line;
    }
    return QString();
}

#endif

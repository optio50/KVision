#ifndef SMARTSEARCH_H
#define SMARTSEARCH_H

#include <QByteArray>
#include <QDate>
#include <QRect>
#include <QSize>
#include <QString>

// What one vehicle or face search learned. Refused stops the channel walk
// and stops a second saved password. Unsupported and None still walk the channels.
enum class SmartAsk { None, Answered, Unsupported, Refused };

inline bool smartSearchFansOut(SmartAsk allCamera)
{
    return allCamera == SmartAsk::None || allCamera == SmartAsk::Unsupported;
}

inline bool smartSearchMayTrySavedPassword(SmartAsk firstPass)
{
    return firstPass != SmartAsk::Refused;
}

// A 401 is a refusal even when the body also says the search is unsupported.
inline SmartAsk classifySmartHttp(int httpStatus, const QByteArray &body, bool sawResponseStatus)
{
    if (httpStatus == 401)
        return SmartAsk::Refused;
    if (sawResponseStatus)
        return SmartAsk::Answered;
    const QString text = QString::fromUtf8(body);
    if (text.contains(QLatin1String("notSupport"), Qt::CaseInsensitive)
            || text.contains(QLatin1String("Not Found"))
            || text.contains(QLatin1String("Invalid Operation")))
        return SmartAsk::Unsupported;
    return SmartAsk::None;
}

// The crop keeps about half the target box of the surrounding picture on every
// side, and stays inside the frame. A box under 8 pixels is left out.
inline QRect expandSmartTarget(const QRect &image, const QRect &box)
{
    if (!image.isValid() || !box.isValid())
        return QRect();
    const QRect fitted = box.intersected(image);
    if (fitted.width() < 8 || fitted.height() < 8)
        return QRect();
    const int padX = fitted.width() / 2;
    const int padY = fitted.height() / 2;
    return QRect(fitted.x() - padX, fitted.y() - padY,
                 fitted.width() + padX * 2, fitted.height() + padY * 2).intersected(image);
}

// The same crop Smart search saves. A recorder box may be 0..1 or 0..10000.
// A box under 8 pixels is left out, so the result is empty.
inline QRect smartFittedTarget(const QSize &size, double x, double y, double w, double h)
{
    if (!(w > 0.0 && h > 0.0) || size.isEmpty())
        return QRect();
    double sx = x, sy = y, sw = w, sh = h;
    if (sx > 1.5 || sy > 1.5 || sw > 1.5 || sh > 1.5) {
        sx /= 10000.0;
        sy /= 10000.0;
        sw /= 10000.0;
        sh /= 10000.0;
    }
    const QRect crop(int(sx * size.width()), int(sy * size.height()),
                     qMax(1, int(sw * size.width())), qMax(1, int(sh * size.height())));
    return expandSmartTarget(QRect(QPoint(0, 0), size), crop);
}

// Seven inclusive calendar days. A longer span drops days from the start.
// Monday through the following Sunday is seven days and is kept.
inline QDate smartSearchStartDay(const QDate &start, const QDate &end)
{
    if (!start.isValid() || !end.isValid())
        return start;
    const QDate later = start <= end ? end : start;
    const QDate earlier = start <= end ? start : end;
    const QDate earliest = later.addDays(-6);
    return earlier < earliest ? earliest : earlier;
}

inline bool smartSearchSpanShortened(const QDate &start, const QDate &end)
{
    if (!start.isValid() || !end.isValid())
        return false;
    const QDate earlier = start <= end ? start : end;
    return smartSearchStartDay(start, end) != earlier;
}

// A batch of recorders uses one folder per recorder. Folders from the first
// token of that batch through the current token stay, so an earlier recorder's
// pictures are still on disk when a later recorder is searched.
inline bool smartSearchKeepsFolder(const QString &name, int token, int keepFrom)
{
    const QString prefix = QStringLiteral("kvision-smart-");
    if (!name.startsWith(prefix))
        return false;
    bool ok = false;
    const int n = name.mid(prefix.size()).toInt(&ok);
    if (!ok || n < 0)
        return false;
    const int floor = (keepFrom > 0 && keepFrom <= token) ? keepFrom : qMax(0, token - 1);
    return n >= floor && n <= token;
}

#endif

#ifndef SMARTSEARCH_H
#define SMARTSEARCH_H

#include <QByteArray>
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

#endif

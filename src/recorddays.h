#ifndef RECORDDAYS_H
#define RECORDDAYS_H

#include <QVector>
#include <QXmlStreamReader>

// Days of the month whose <record> is true. recognized is false when the
// body is not a track daily-distribution document, so the caller can ask
// another way. An empty day list is still a real answer.
inline QVector<int> recordDaysFromDistribution(const QByteArray &xml, bool *recognized)
{
    if (recognized)
        *recognized = false;
    QXmlStreamReader reader(xml);
    bool sawList = false;
    bool inDay = false;
    int dayOfMonth = 0;
    int id = 0;
    bool record = false;
    bool sawRecord = false;
    QVector<int> days;
    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("dayList") || name == QLatin1String("trackDailyDistribution"))
                sawList = true;
            if (name == QLatin1String("day")) {
                inDay = true;
                dayOfMonth = 0;
                id = 0;
                record = false;
                sawRecord = false;
            } else if (inDay && name == QLatin1String("dayOfMonth")) {
                dayOfMonth = reader.readElementText().trimmed().toInt();
            } else if (inDay && name == QLatin1String("id")) {
                id = reader.readElementText().trimmed().toInt();
            } else if (inDay && name == QLatin1String("record")) {
                const QString value = reader.readElementText().trimmed().toLower();
                record = value == QLatin1String("true") || value == QLatin1String("1");
                sawRecord = true;
            }
        } else if (token == QXmlStreamReader::EndElement && reader.name() == QLatin1String("day")) {
            const int day = dayOfMonth > 0 ? dayOfMonth : id;
            if (sawRecord && record && day >= 1 && day <= 31 && !days.contains(day))
                days.append(day);
            inDay = false;
        }
    }
    if (reader.hasError())
        return {};
    if (recognized)
        *recognized = sawList;
    return days;
}

#endif

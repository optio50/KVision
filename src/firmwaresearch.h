#ifndef FIRMWARESEARCH_H
#define FIRMWARESEARCH_H

#include <QRegularExpression>
#include <QString>

// The word Hikvision's product search is given for a camera model.
// A name that already starts with DS or HM keeps the short stem that search accepts
// (DS-2CD2347G2-LSU/SL becomes ds-2cd2347g2; the -LSU/SL ending often finds nothing).
// A panoramic camera reports DT387G2P-LSU/SL. That is the same model as DS-2CD3T87G2P,
// and a search for dt387g2 finds nothing because the site only matches DS and HM names.
inline QString hikvisionFirmwareSearchTerm(const QString &model)
{
    QString id = model.trimmed();
    const int paren = id.indexOf(QLatin1Char('('));
    if (paren > 0)
        id = id.left(paren).trimmed();
    if (id.isEmpty())
        return QString();

    const QRegularExpression dt(QStringLiteral("^DT(\\d)(\\d{2,})(.*)$"),
                                QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch shortened = dt.match(id);
    if (shortened.hasMatch()) {
        const QString catalog = QStringLiteral("DS-2CD%1T%2%3")
                                    .arg(shortened.captured(1), shortened.captured(2), shortened.captured(3));
        const QRegularExpression stem(QStringLiteral("^(DS-2CD\\d+T\\d+G\\d[A-Z0-9]*)"),
                                       QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch found = stem.match(catalog);
        return (found.hasMatch() ? found.captured(1) : catalog.section(QLatin1Char('/'), 0, 0)).toLower();
    }

    const QRegularExpression stem(QStringLiteral("^[A-Za-z0-9-]*?\\d{3,}(?:[A-Za-z]\\d)?"));
    const QRegularExpressionMatch found = stem.match(id);
    const QString term = found.hasMatch() ? found.captured(0) : id.section(QLatin1Char('/'), 0, 0);
    return term.toLower();
}

#endif // FIRMWARESEARCH_H

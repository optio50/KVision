#ifndef IMAGESCHEDULE_H
#define IMAGESCHEDULE_H

#include <QHash>
#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <algorithm>

// The image-parameter switch, read from a displayParamSwitch document.
// A month schedule is the same hours every day of one month. A timing switch is one clock,
// and a period that passes midnight is split so a day bar can draw it. A stored schedule
// whose switch is off is not active.

struct ImageSceneSchedule {
    QString label;
    QString hours;
    QString color;
    QVariantList week; // 7 days, each a list of {from, to, color} minutes
    QVariantList year; // 12 months of this scene, {name, hours, spans, current}, for the copied text
};

struct ImageParameterSchedule {
    QString modeText;
    bool showSceneNow = false;
    QString sceneNow;
    bool showMonthLine = false;
    QString monthLine;
    QString monthName; // January–December, from the camera clock, when the schedule is by month
    QList<ImageSceneSchedule> scenes;
    // One chart for the page, only when months 1 through 12 are all present.
    // Each entry is {name, spans:[{from, to, color}], current}.
    QVariantList year;
};

inline int imageMinutes(const QString &hhmm)
{
    const QStringList p = hhmm.split(QLatin1Char(':'));
    if (p.size() < 2)
        return 0;
    const int m = p.at(0).toInt() * 60 + p.at(1).toInt();
    return m < 0 ? 0 : (m > 1440 ? 1440 : m);
}

inline QString imageXmlTag(const QString &xml, const QString &name)
{
    const QRegularExpression rx(QStringLiteral("<%1>([^<]*)</%1>").arg(name));
    return rx.match(xml).captured(1).trimmed();
}

inline QString imageSceneLabel(const QString &code)
{
    static const QHash<QString, QString> scenes = {
        {QStringLiteral("normal"), QStringLiteral("Basic")},
        {QStringLiteral("backlight"), QStringLiteral("Back light")},
        {QStringLiteral("frontlight"), QStringLiteral("Front light")},
        {QStringLiteral("lowIllumination"), QStringLiteral("Low Illumination")},
        {QStringLiteral("custom1"), QStringLiteral("Custom1")},
        {QStringLiteral("custom2"), QStringLiteral("Custom2")},
        {QStringLiteral("day"), QStringLiteral("Day")},
        {QStringLiteral("outdoor"), QStringLiteral("Outdoor")},
        {QStringLiteral("indoor"), QStringLiteral("Indoor")},
        {QStringLiteral("night"), QStringLiteral("Night")}};
    return scenes.value(code, code);
}

// The camera's Image Parameters Switch chart. Basic is blue and Low Illumination is orange.
// Back light is the red brush and Front light is the green brush. Other scenes get their own color.
inline QString imageSceneColor(const QString &code)
{
    static const QHash<QString, QString> colors = {
        {QStringLiteral("normal"), QStringLiteral("#6078e8")},
        {QStringLiteral("backlight"), QStringLiteral("#e23b3b")},
        {QStringLiteral("frontlight"), QStringLiteral("#3cbe4a")},
        {QStringLiteral("lowIllumination"), QStringLiteral("#e08800")},
        {QStringLiteral("custom1"), QStringLiteral("#b06cff")},
        {QStringLiteral("custom2"), QStringLiteral("#2ec4d6")},
        {QStringLiteral("day"), QStringLiteral("#e6c84a")},
        {QStringLiteral("outdoor"), QStringLiteral("#7dcea0")},
        {QStringLiteral("indoor"), QStringLiteral("#c4a574")},
        {QStringLiteral("night"), QStringLiteral("#6c5ce7")}};
    return colors.value(code, QStringLiteral("#2f5bd6"));
}

inline QVariantMap imageSpanMap(int from, int to, const QString &code)
{
    return QVariantMap{{QStringLiteral("from"), from},
                       {QStringLiteral("to"), to},
                       {QStringLiteral("color"), imageSceneColor(code)}};
}

inline bool imageSpanCovers(int from, int to, int now)
{
    if (now < 0 || from == to)
        return false;
    if (from < to)
        return now >= from && now < to;
    return now >= from || now < to;
}

inline QString imageRangesText(const QList<QPair<int, int>> &ranges)
{
    if (ranges.isEmpty())
        return QStringLiteral("never");
    auto hhmm = [](int m) {
        return QStringLiteral("%1:%2").arg(m / 60, 2, 10, QLatin1Char('0')).arg(m % 60, 2, 10, QLatin1Char('0'));
    };
    QStringList parts;
    for (const QPair<int, int> &r : ranges) {
        if (r.first == 0 && r.second >= 1440)
            return QStringLiteral("all day");
        parts << hhmm(r.first) + QLatin1Char('-') + hhmm(r.second);
    }
    return parts.join(QStringLiteral(", "));
}

inline void imageAddSpan(QStringList *order, QHash<QString, QList<QPair<int, int>>> *spans,
                         const QString &code, int from, int to)
{
    if (code.isEmpty() || from == to)
        return;
    from = from < 0 ? 0 : (from > 1440 ? 1440 : from);
    to = to < 0 ? 0 : (to > 1440 ? 1440 : to);
    if (from == to)
        return;
    if (!spans->contains(code))
        order->append(code);
    QList<QPair<int, int>> &list = (*spans)[code];
    if (from < to) {
        list.append(qMakePair(from, to));
        return;
    }
    if (from < 1440)
        list.append(qMakePair(from, 1440));
    if (to > 0)
        list.append(qMakePair(0, to));
}

inline QList<ImageSceneSchedule> imageScenesFromSpans(const QStringList &order,
                                                      QHash<QString, QList<QPair<int, int>>> spans,
                                                      bool thisMonth)
{
    const QString tail = thisMonth ? QStringLiteral(", every day this month") : QStringLiteral(", every day");
    QList<ImageSceneSchedule> scenes;
    for (const QString &code : order) {
        QList<QPair<int, int>> ranges = spans.value(code);
        std::sort(ranges.begin(), ranges.end());
        QVariantList one;
        for (const QPair<int, int> &r : ranges)
            one.append(imageSpanMap(r.first, r.second, code));
        QVariantList days;
        for (int d = 0; d < 7; ++d)
            days.append(QVariant(one));
        ImageSceneSchedule scene;
        scene.label = imageSceneLabel(code);
        scene.color = imageSceneColor(code);
        scene.hours = ranges.isEmpty() && thisMonth ? QStringLiteral("not used this month")
                                                    : imageRangesText(ranges) + tail;
        scene.week = days;
        scenes.append(scene);
    }
    return scenes;
}

// month is 1-12 from the camera clock. nowMin is minutes since midnight, or -1 when the clock was not read.
inline ImageParameterSchedule imageParameterSchedule(const QString &xml, int month, int nowMin)
{
    ImageParameterSchedule result;
    const QString mode = imageXmlTag(xml, QStringLiteral("mode"));
    if (mode == QLatin1String("disable")) {
        result.modeText = xml.contains(QLatin1String("<linkScene>"))
            ? QStringLiteral("Not Switch (a schedule is stored but not used)")
            : QStringLiteral("Not Switch");
        return result;
    }
    if (mode != QLatin1String("month") && mode != QLatin1String("timingSwitch")) {
        result.modeText = mode;
        return result;
    }

    static const QRegularExpression perRx(QStringLiteral("<Period>([\\s\\S]*?)</Period>"));
    static const QRegularExpression rngRx(QStringLiteral("<TimeRange>([\\s\\S]*?)</TimeRange>"));
    QStringList order;
    QHash<QString, QList<QPair<int, int>>> spans;
    QString sceneNowCode;
    const bool monthMode = mode == QLatin1String("month");
    const QString source = [&]() {
        if (monthMode)
            return xml;
        const int t0 = xml.indexOf(QStringLiteral("<TimingSwitch>"));
        const int t1 = xml.indexOf(QStringLiteral("</TimingSwitch>"));
        return (t0 >= 0 && t1 > t0) ? xml.mid(t0, t1 - t0) : QString();
    }();

    // A month schedule keeps every month. The week on the page is still only the current one.
    QHash<int, QStringList> monthOrder;
    QHash<int, QHash<QString, QList<QPair<int, int>>>> monthSpans;
    QSet<int> monthIds;
    bool foundMonth = false;
    int used = 0;
    auto pit = perRx.globalMatch(source);
    while (pit.hasNext()) {
        const QString block = pit.next().captured(1);
        QStringList *ord = &order;
        QHash<QString, QList<QPair<int, int>>> *sp = &spans;
        int id = 0;
        if (monthMode) {
            id = imageXmlTag(block, QStringLiteral("id")).toInt();
            if (id < 1 || id > 12)
                continue;
            monthIds.insert(id);
            if (id == month)
                foundMonth = true;
            ord = &monthOrder[id];
            sp = &monthSpans[id];
        } else if (imageXmlTag(block, QStringLiteral("enabled")) != QLatin1String("true")) {
            continue;
        }
        const QString periodScene = imageXmlTag(block, QStringLiteral("linkScene"));
        auto rit = rngRx.globalMatch(block);
        bool periodUsed = false;
        while (rit.hasNext()) {
            const QString range = rit.next().captured(1);
            const int from = imageMinutes(imageXmlTag(range, QStringLiteral("beginTime")));
            const int to = imageMinutes(imageXmlTag(range, QStringLiteral("endTime")));
            QString scene = imageXmlTag(range, QStringLiteral("linkScene"));
            if (scene.isEmpty())
                scene = periodScene;
            if ((!monthMode || id == month) && sceneNowCode.isEmpty() && imageSpanCovers(from, to, nowMin))
                sceneNowCode = scene;
            const int before = sp->value(scene).size();
            imageAddSpan(ord, sp, scene, from, to);
            periodUsed = periodUsed || sp->value(scene).size() > before;
        }
        if (!monthMode && periodUsed)
            ++used;
    }

    bool fullYear = monthMode;
    for (int m = 1; fullYear && m <= 12; ++m)
        fullYear = monthIds.contains(m);
    if (monthMode) {
        order = monthOrder.value(month);
        spans = monthSpans.value(month);
        if (fullYear) {
            for (int m = 1; m <= 12; ++m) {
                for (const QString &code : monthOrder.value(m)) {
                    if (!order.contains(code))
                        order.append(code);
                }
            }
        }
    }

    if (monthMode && !foundMonth) {
        result.modeText = QStringLiteral("Scheduled-Switch");
        return result;
    }
    if (order.isEmpty()) {
        if (monthMode) {
            result.modeText = QStringLiteral("Scheduled-Switch");
            result.showSceneNow = true;
            result.sceneNow = QStringLiteral("none set for this time");
            result.showMonthLine = true;
            result.monthLine = QStringLiteral("none");
        } else {
            result.modeText = QStringLiteral("Timing switch, no period in use");
        }
        return result;
    }

    result.scenes = imageScenesFromSpans(order, spans, monthMode);
    if (monthMode && month >= 1 && month <= 12) {
        static const char *fullNames[] = {"January", "February", "March", "April", "May", "June",
                                           "July", "August", "September", "October", "November", "December"};
        result.monthName = QString::fromLatin1(fullNames[month - 1]);
    }
    if (fullYear) {
        static const char *names[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        QVariantList chart;
        for (int m = 1; m <= 12; ++m) {
            struct Bit {
                int from;
                int to;
                QString code;
            };
            QList<Bit> bits;
            for (const QString &code : monthOrder.value(m)) {
                QList<QPair<int, int>> ranges = monthSpans.value(m).value(code);
                for (const QPair<int, int> &r : ranges)
                    bits.append(Bit{r.first, r.second, code});
            }
            std::sort(bits.begin(), bits.end(), [](const Bit &a, const Bit &b) {
                return a.from != b.from ? a.from < b.from : a.to < b.to;
            });
            QVariantList spans;
            for (const Bit &b : bits)
                spans.append(imageSpanMap(b.from, b.to, b.code));
            chart.append(QVariantMap{{QStringLiteral("name"), QString::fromLatin1(names[m - 1])},
                                     {QStringLiteral("spans"), spans},
                                     {QStringLiteral("current"), m == month}});
        }
        result.year = chart;
        for (int i = 0; i < result.scenes.size(); ++i) {
            const QString code = order.at(i);
            QVariantList year;
            for (int m = 1; m <= 12; ++m) {
                QList<QPair<int, int>> ranges = monthSpans.value(m).value(code);
                std::sort(ranges.begin(), ranges.end());
                QVariantList one;
                for (const QPair<int, int> &r : ranges)
                    one.append(imageSpanMap(r.first, r.second, code));
                year.append(QVariantMap{{QStringLiteral("name"), QString::fromLatin1(names[m - 1])},
                                        {QStringLiteral("hours"), imageRangesText(ranges)},
                                        {QStringLiteral("spans"), one},
                                        {QStringLiteral("current"), m == month}});
            }
            result.scenes[i].year = year;
        }
    }
    result.showSceneNow = true;
    result.sceneNow = sceneNowCode.isEmpty() ? QStringLiteral("none set for this time") : imageSceneLabel(sceneNowCode);
    result.modeText = monthMode ? QStringLiteral("Scheduled-Switch")
                                : QStringLiteral("Timing switch, %1 period(s) in use").arg(used);
    return result;
}

#endif

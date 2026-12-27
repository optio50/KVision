#include "imageschedule.h"

#include <gtest/gtest.h>

namespace {

QString monthXml()
{
    return QStringLiteral(
        "<DisplayParamSwitch><mode>month</mode><Month><PeriodList>"
        "<Period><id>1</id><TimeRangeList>"
        "<TimeRange><beginTime>00:00</beginTime><endTime>09:30</endTime><linkScene>lowIllumination</linkScene></TimeRange>"
        "<TimeRange><beginTime>09:30</beginTime><endTime>16:30</endTime><linkScene>normal</linkScene></TimeRange>"
        "<TimeRange><beginTime>16:30</beginTime><endTime>24:00</endTime><linkScene>lowIllumination</linkScene></TimeRange>"
        "</TimeRangeList></Period>"
        "<Period><id>12</id><TimeRangeList>"
        "<TimeRange><beginTime>00:00</beginTime><endTime>10:00</endTime><linkScene>lowIllumination</linkScene></TimeRange>"
        "<TimeRange><beginTime>10:00</beginTime><endTime>16:00</endTime><linkScene>normal</linkScene></TimeRange>"
        "<TimeRange><beginTime>16:00</beginTime><endTime>24:00</endTime><linkScene>lowIllumination</linkScene></TimeRange>"
        "</TimeRangeList></Period>"
        "</PeriodList></Month></DisplayParamSwitch>");
}

QString timingXml()
{
    return QStringLiteral(
        "<DisplayParamSwitch>"
        "<LinkPresetList><LinkPreset><PeriodList>"
        "<Period><id>1</id><enabled>true</enabled><TimeRange><beginTime>01:00:00</beginTime><endTime>02:00:00</endTime></TimeRange>"
        "<linkScene>outdoor</linkScene></Period>"
        "</PeriodList></LinkPreset></LinkPresetList>"
        "<mode>timingSwitch</mode>"
        "<TimingSwitch><PeriodList>"
        "<Period><id>1</id><enabled>true</enabled><TimeRange><beginTime>07:23:00</beginTime><endTime>17:15:00</endTime></TimeRange>"
        "<linkScene>day</linkScene></Period>"
        "<Period><id>2</id><enabled>true</enabled><TimeRange><beginTime>17:15:00</beginTime><endTime>07:23:00</endTime></TimeRange>"
        "<linkScene>lowIllumination</linkScene></Period>"
        "<Period><id>3</id><enabled>false</enabled><TimeRange><beginTime>08:00:00</beginTime><endTime>09:00:00</endTime></TimeRange>"
        "<linkScene>outdoor</linkScene></Period>"
        "<Period><id>4</id><enabled>true</enabled><TimeRange><beginTime>00:00:00</beginTime><endTime>00:00:00</endTime></TimeRange>"
        "<linkScene>indoor</linkScene></Period>"
        "</PeriodList></TimingSwitch></DisplayParamSwitch>");
}

QList<QPair<int, int>> daySpans(const ImageSceneSchedule &scene)
{
    QList<QPair<int, int>> out;
    const QVariantList days = scene.week;
    EXPECT_EQ(days.size(), 7);
    const QVariantList one = days.value(0).toList();
    for (const QVariant &v : one) {
        const QVariantMap r = v.toMap();
        out.append(qMakePair(r.value(QStringLiteral("from")).toInt(), r.value(QStringLiteral("to")).toInt()));
    }
    for (int d = 1; d < days.size(); ++d)
        EXPECT_EQ(days.at(d).toList(), one);
    return out;
}

} // namespace

TEST(ImageSchedule, MonthScheduleUsesThatMonthEveryDay)
{
    const ImageParameterSchedule schedule = imageParameterSchedule(monthXml(), 12, 22 * 60);
    EXPECT_EQ(schedule.modeText, QStringLiteral("Scheduled-Switch"));
    EXPECT_TRUE(schedule.showSceneNow);
    EXPECT_EQ(schedule.sceneNow, QStringLiteral("Low Illumination"));
    EXPECT_FALSE(schedule.showMonthLine);
    ASSERT_EQ(schedule.scenes.size(), 2);
    EXPECT_EQ(schedule.scenes.at(0).label, QStringLiteral("Low Illumination"));
    EXPECT_EQ(schedule.scenes.at(0).hours, QStringLiteral("00:00-10:00, 16:00-24:00, every day this month"));
    const QList<QPair<int, int>> night = daySpans(schedule.scenes.at(0));
    ASSERT_EQ(night.size(), 2);
    EXPECT_EQ(night.at(0), qMakePair(0, 10 * 60));
    EXPECT_EQ(night.at(1), qMakePair(16 * 60, 1440));
    EXPECT_EQ(schedule.scenes.at(1).label, QStringLiteral("Basic"));
    EXPECT_EQ(schedule.scenes.at(1).hours, QStringLiteral("10:00-16:00, every day this month"));
    const QList<QPair<int, int>> day = daySpans(schedule.scenes.at(1));
    ASSERT_EQ(day.size(), 1);
    EXPECT_EQ(day.at(0), qMakePair(10 * 60, 16 * 60));
    EXPECT_EQ(schedule.scenes.at(0).week.at(0).toList().at(0).toMap().value(QStringLiteral("color")).toString(),
              QStringLiteral("#e08800"));
    EXPECT_EQ(schedule.scenes.at(1).week.at(0).toList().at(0).toMap().value(QStringLiteral("color")).toString(),
              QStringLiteral("#6078e8"));
    EXPECT_EQ(schedule.scenes.at(0).color, QStringLiteral("#e08800"));
    EXPECT_EQ(schedule.scenes.at(1).color, QStringLiteral("#6078e8"));
    EXPECT_EQ(schedule.monthName, QStringLiteral("December"));
    EXPECT_TRUE(schedule.year.isEmpty());
    EXPECT_TRUE(schedule.scenes.at(0).year.isEmpty());
    EXPECT_TRUE(schedule.scenes.at(1).year.isEmpty());

    const ImageParameterSchedule january = imageParameterSchedule(monthXml(), 1, 12 * 60);
    EXPECT_EQ(january.sceneNow, QStringLiteral("Basic"));
    EXPECT_EQ(january.monthName, QStringLiteral("January"));
    EXPECT_EQ(january.scenes.at(0).hours, QStringLiteral("00:00-09:30, 16:30-24:00, every day this month"));
}

TEST(ImageSchedule, TimingSwitchDrawsThePeriodsThatAreOn)
{
    const ImageParameterSchedule schedule = imageParameterSchedule(timingXml(), 12, 18 * 60);
    EXPECT_EQ(schedule.modeText, QStringLiteral("Timing switch, 2 period(s) in use"));
    EXPECT_EQ(schedule.sceneNow, QStringLiteral("Low Illumination"));
    ASSERT_EQ(schedule.scenes.size(), 2);
    EXPECT_EQ(schedule.scenes.at(0).label, QStringLiteral("Day"));
    EXPECT_EQ(schedule.scenes.at(0).hours, QStringLiteral("07:23-17:15, every day"));
    const QList<QPair<int, int>> day = daySpans(schedule.scenes.at(0));
    ASSERT_EQ(day.size(), 1);
    EXPECT_EQ(day.at(0), qMakePair(7 * 60 + 23, 17 * 60 + 15));
    EXPECT_EQ(schedule.scenes.at(1).label, QStringLiteral("Low Illumination"));
    EXPECT_EQ(schedule.scenes.at(1).hours, QStringLiteral("00:00-07:23, 17:15-24:00, every day"));
    const QList<QPair<int, int>> night = daySpans(schedule.scenes.at(1));
    ASSERT_EQ(night.size(), 2);
    EXPECT_EQ(night.at(0), qMakePair(0, 7 * 60 + 23));
    EXPECT_EQ(night.at(1), qMakePair(17 * 60 + 15, 1440));
    EXPECT_EQ(schedule.scenes.at(0).week.at(0).toList().at(0).toMap().value(QStringLiteral("color")).toString(),
              QStringLiteral("#e6c84a"));
    EXPECT_TRUE(schedule.year.isEmpty());
    EXPECT_TRUE(schedule.monthName.isEmpty());
    EXPECT_TRUE(schedule.scenes.at(0).year.isEmpty());

    const ImageParameterSchedule morning = imageParameterSchedule(timingXml(), 0, 7 * 60 + 23);
    EXPECT_EQ(morning.sceneNow, QStringLiteral("Day"));
}

TEST(ImageSchedule, AStoredScheduleThatIsOffIsOneLine)
{
    const QString xml = QStringLiteral(
        "<DisplayParamSwitch><mode>disable</mode><Month><PeriodList>"
        "<Period><id>12</id><TimeRangeList>"
        "<TimeRange><beginTime>00:00</beginTime><endTime>10:00</endTime><linkScene>lowIllumination</linkScene></TimeRange>"
        "</TimeRangeList></Period></PeriodList></Month></DisplayParamSwitch>");
    const ImageParameterSchedule schedule = imageParameterSchedule(xml, 12, 22 * 60);
    EXPECT_EQ(schedule.modeText, QStringLiteral("Not Switch (a schedule is stored but not used)"));
    EXPECT_FALSE(schedule.showSceneNow);
    EXPECT_TRUE(schedule.scenes.isEmpty());

    const ImageParameterSchedule bare = imageParameterSchedule(QStringLiteral("<DisplayParamSwitch><mode>disable</mode></DisplayParamSwitch>"), 12, 0);
    EXPECT_EQ(bare.modeText, QStringLiteral("Not Switch"));
    EXPECT_TRUE(bare.scenes.isEmpty());
}

TEST(ImageSchedule, AnEmptyMonthAndAnIdleTimingSwitchStayText)
{
    const QString emptyMonth = QStringLiteral(
        "<DisplayParamSwitch><mode>month</mode><Period><id>12</id><TimeRangeList></TimeRangeList></Period></DisplayParamSwitch>");
    const ImageParameterSchedule month = imageParameterSchedule(emptyMonth, 12, 10 * 60);
    EXPECT_EQ(month.modeText, QStringLiteral("Scheduled-Switch"));
    EXPECT_TRUE(month.showMonthLine);
    EXPECT_EQ(month.monthLine, QStringLiteral("none"));
    EXPECT_EQ(month.sceneNow, QStringLiteral("none set for this time"));
    EXPECT_TRUE(month.scenes.isEmpty());

    const QString idle = QStringLiteral(
        "<DisplayParamSwitch><mode>timingSwitch</mode><TimingSwitch><PeriodList>"
        "<Period><id>1</id><enabled>false</enabled><TimeRange><beginTime>08:00:00</beginTime><endTime>17:00:00</endTime></TimeRange>"
        "<linkScene>day</linkScene></Period></PeriodList></TimingSwitch></DisplayParamSwitch>");
    const ImageParameterSchedule timing = imageParameterSchedule(idle, 12, 12 * 60);
    EXPECT_EQ(timing.modeText, QStringLiteral("Timing switch, no period in use"));
    EXPECT_TRUE(timing.scenes.isEmpty());
    EXPECT_FALSE(timing.showSceneNow);

    const ImageParameterSchedule other = imageParameterSchedule(QStringLiteral("<DisplayParamSwitch><mode>linkPreset</mode></DisplayParamSwitch>"), 12, 0);
    EXPECT_EQ(other.modeText, QStringLiteral("linkPreset"));
    EXPECT_TRUE(other.scenes.isEmpty());
}

TEST(ImageSchedule, TwelveMonthsSitBesideThisMonth)
{
    QString xml = QStringLiteral("<DisplayParamSwitch><mode>month</mode><Month><PeriodList>");
    auto hh = [](int minutes) {
        return QStringLiteral("%1:%2").arg(minutes / 60, 2, 10, QLatin1Char('0')).arg(minutes % 60, 2, 10, QLatin1Char('0'));
    };
    for (int m = 1; m <= 12; ++m) {
        const int day = 8 * 60 + m * 5;
        const int night = 16 * 60 + m * 5;
        xml += QStringLiteral(
                   "<Period><id>%1</id><TimeRangeList>"
                   "<TimeRange><beginTime>00:00</beginTime><endTime>%2</endTime><linkScene>lowIllumination</linkScene></TimeRange>"
                   "<TimeRange><beginTime>%2</beginTime><endTime>%3</endTime><linkScene>normal</linkScene></TimeRange>"
                   "<TimeRange><beginTime>%3</beginTime><endTime>24:00</endTime><linkScene>lowIllumination</linkScene></TimeRange>")
                   .arg(m)
                   .arg(hh(day), hh(night));
        if (m == 6)
            xml += QStringLiteral("<TimeRange><beginTime>18:00</beginTime><endTime>19:00</endTime><linkScene>backlight</linkScene></TimeRange>");
        xml += QStringLiteral("</TimeRangeList></Period>");
    }
    xml += QStringLiteral("</PeriodList></Month></DisplayParamSwitch>");

    const ImageParameterSchedule schedule = imageParameterSchedule(xml, 12, 22 * 60);
    ASSERT_EQ(schedule.scenes.size(), 3);
    EXPECT_EQ(schedule.monthName, QStringLiteral("December"));
    EXPECT_EQ(schedule.scenes.at(0).label, QStringLiteral("Low Illumination"));
    EXPECT_EQ(schedule.scenes.at(0).color, QStringLiteral("#e08800"));
    EXPECT_EQ(schedule.scenes.at(1).color, QStringLiteral("#6078e8"));
    EXPECT_EQ(schedule.scenes.at(2).color, QStringLiteral("#e23b3b"));
    EXPECT_EQ(schedule.scenes.at(0).hours, QStringLiteral("00:00-09:00, 17:00-24:00, every day this month"));
    ASSERT_EQ(schedule.scenes.at(0).year.size(), 12);
    EXPECT_FALSE(schedule.scenes.at(0).year.at(0).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_TRUE(schedule.scenes.at(0).year.at(11).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_EQ(schedule.scenes.at(0).year.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Jan"));
    EXPECT_EQ(schedule.scenes.at(0).year.at(0).toMap().value(QStringLiteral("hours")).toString(),
              QStringLiteral("00:00-08:05, 16:05-24:00"));
    const QVariantList jan = schedule.scenes.at(0).year.at(0).toMap().value(QStringLiteral("spans")).toList();
    ASSERT_EQ(jan.size(), 2);
    EXPECT_EQ(jan.at(0).toMap().value(QStringLiteral("from")).toInt(), 0);
    EXPECT_EQ(jan.at(0).toMap().value(QStringLiteral("to")).toInt(), 8 * 60 + 5);
    EXPECT_EQ(jan.at(0).toMap().value(QStringLiteral("color")).toString(), QStringLiteral("#e08800"));
    EXPECT_EQ(schedule.scenes.at(1).year.at(11).toMap().value(QStringLiteral("hours")).toString(), QStringLiteral("09:00-17:00"));

    ASSERT_EQ(schedule.year.size(), 12);
    EXPECT_FALSE(schedule.year.at(0).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_TRUE(schedule.year.at(11).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_EQ(schedule.year.at(11).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Dec"));
    const QVariantList dec = schedule.year.at(11).toMap().value(QStringLiteral("spans")).toList();
    ASSERT_EQ(dec.size(), 3);
    EXPECT_EQ(dec.at(0).toMap().value(QStringLiteral("from")).toInt(), 0);
    EXPECT_EQ(dec.at(0).toMap().value(QStringLiteral("to")).toInt(), 9 * 60);
    EXPECT_EQ(dec.at(0).toMap().value(QStringLiteral("color")).toString(), QStringLiteral("#e08800"));
    EXPECT_EQ(dec.at(1).toMap().value(QStringLiteral("from")).toInt(), 9 * 60);
    EXPECT_EQ(dec.at(1).toMap().value(QStringLiteral("to")).toInt(), 17 * 60);
    EXPECT_EQ(dec.at(1).toMap().value(QStringLiteral("color")).toString(), QStringLiteral("#6078e8"));
    EXPECT_EQ(dec.at(2).toMap().value(QStringLiteral("color")).toString(), QStringLiteral("#e08800"));
    const QVariantList june = schedule.year.at(5).toMap().value(QStringLiteral("spans")).toList();
    bool sawBackLight = false;
    for (const QVariant &v : june) {
        const QVariantMap span = v.toMap();
        if (span.value(QStringLiteral("color")).toString() != QStringLiteral("#e23b3b"))
            continue;
        sawBackLight = true;
        EXPECT_EQ(span.value(QStringLiteral("from")).toInt(), 18 * 60);
        EXPECT_EQ(span.value(QStringLiteral("to")).toInt(), 19 * 60);
    }
    EXPECT_TRUE(sawBackLight);

    EXPECT_EQ(schedule.scenes.at(2).label, QStringLiteral("Back light"));
    EXPECT_EQ(schedule.scenes.at(2).hours, QStringLiteral("not used this month"));
    EXPECT_TRUE(schedule.scenes.at(2).week.at(0).toList().isEmpty());
    EXPECT_EQ(schedule.scenes.at(2).year.at(5).toMap().value(QStringLiteral("hours")).toString(), QStringLiteral("18:00-19:00"));
    EXPECT_EQ(schedule.scenes.at(2).year.at(11).toMap().value(QStringLiteral("hours")).toString(), QStringLiteral("never"));
}

#include "linkage_switch.h"

#include <gtest/gtest.h>

TEST(LinkageSwitch, MissingDocumentHoldsNeither)
{
    const LinkageSwitch none = linkageSwitchFromDisturb(QByteArray(), 404);
    EXPECT_FALSE(none.present);
    EXPECT_FALSE(none.holdsLight);
    EXPECT_FALSE(none.holdsAudio);
}

TEST(LinkageSwitch, OpenFlagHoldsNeither)
{
    const QByteArray body = R"({"disturbChannelList":[{"channelID":1,"disturbEnabled":false,"disturbNotificationList":[{"notificationMethod":"whiteLight"},{"notificationMethod":"audio"}]}]})";
    const LinkageSwitch open = linkageSwitchFromDisturb(body, 200);
    EXPECT_TRUE(open.present);
    EXPECT_FALSE(open.holdsLight);
    EXPECT_FALSE(open.holdsAudio);
}

TEST(LinkageSwitch, HeldFlagHoldsTheNamedOutputs)
{
    const QByteArray both = R"({"disturbChannelList":[{"channelID":1,"disturbEnabled":true,"disturbNotificationList":[{"notificationMethod":"whiteLight"},{"notificationMethod":"audio"}]}]})";
    const LinkageSwitch held = linkageSwitchFromDisturb(both, 200);
    EXPECT_TRUE(held.present);
    EXPECT_TRUE(held.holdsLight);
    EXPECT_TRUE(held.holdsAudio);

    const QByteArray lightOnly = R"({"disturbChannelList":[{"disturbEnabled":true,"disturbNotificationList":[{"notificationMethod":"whiteLight"}]}]})";
    const LinkageSwitch onlyLight = linkageSwitchFromDisturb(lightOnly, 200);
    EXPECT_TRUE(onlyLight.holdsLight);
    EXPECT_FALSE(onlyLight.holdsAudio);
}

static QByteArray audioDoc(const char *cls, int audioId, int alertId, int times)
{
    return QStringLiteral("{\"AudioAlarm\":{\"audioClass\":\"%1\",\"audioID\":%2,\"alertAudioID\":%3,\"alarmTimes\":%4}}")
        .arg(QLatin1String(cls)).arg(audioId).arg(alertId).arg(times).toUtf8();
}

static QByteArray audioCap(const char *list)
{
    return QStringLiteral("{\"AudioAlarmCap\":{\"alarmTimes\":{\"@min\":1,\"@max\":50},%1}}").arg(QLatin1String(list)).toUtf8();
}

TEST(LinkageSwitch, SpokenMessageIsFiveSecondsAndTwoPlaysAreTwelve)
{
    const QByteArray cap = audioCap("\"AlertAudioTypeListCap\":[{\"alertAudioID\":3,\"alertAudioDescription\":\"Warning,this is a restricted area,please keep away\"}]");
    EXPECT_EQ(5, linkageAlarmSeconds(audioDoc("alertAudio", 3, 3, 1), cap, 200, 200));
    EXPECT_EQ(12, linkageAlarmSeconds(audioDoc("alertAudio", 3, 3, 2), cap, 200, 200));
    EXPECT_EQ(19, linkageAlarmSeconds(audioDoc("alertAudio", 3, 3, 3), cap, 200, 200));
    const QByteArray welcome = audioCap("\"AlertAudioTypeListCap\":[{\"alertAudioID\":8,\"alertAudioDescription\":\"Welcome\"}]");
    EXPECT_EQ(5, linkageAlarmSeconds(audioDoc("alertAudio", 8, 8, 1), welcome, 200, 200));
}

TEST(LinkageSwitch, SirenIsThreeSecondsAndTwoPlaysAreEight)
{
    const QByteArray cap = audioCap("\"AlertAudioTypeListCap\":[{\"alertAudioID\":1,\"alertAudioDescription\":\"Siren\"}]");
    EXPECT_EQ(3, linkageAlarmSeconds(audioDoc("alertAudio", 1, 1, 1), cap, 200, 200));
    EXPECT_EQ(8, linkageAlarmSeconds(audioDoc("alertAudio", 1, 1, 2), cap, 200, 200));
}

TEST(LinkageSwitch, UntimedClipsAndBadCountsDoNotStart)
{
    const QByteArray beep = audioCap("\"audioTypeListCap\":[{\"audioID\":12,\"audioDescription\":\"Beep Sound\"}]");
    EXPECT_EQ(0, linkageAlarmSeconds(audioDoc("promptAudio", 12, 0, 1), beep, 200, 200));
    const QByteArray mixed = audioCap("\"AlertAudioTypeListCap\":[{\"alertAudioID\":10,\"alertAudioDescription\":\"(Siren)&Danger,please keep away\"}]");
    EXPECT_EQ(0, linkageAlarmSeconds(audioDoc("alertAudio", 10, 10, 1), mixed, 200, 200));
    const QByteArray custom = audioCap("\"AlertAudioTypeListCap\":[{\"alertAudioID\":3,\"alertAudioDescription\":\"Warning\"}]");
    EXPECT_EQ(0, linkageAlarmSeconds(audioDoc("customAudio", 3, 3, 1), custom, 200, 200));
    const QByteArray spoken = audioCap("\"AlertAudioTypeListCap\":[{\"alertAudioID\":3,\"alertAudioDescription\":\"Warning,this is a restricted area,please keep away\"}]");
    EXPECT_EQ(0, linkageAlarmSeconds(audioDoc("alertAudio", 3, 3, 51), spoken, 200, 200));
    EXPECT_EQ(0, linkageAlarmSeconds(audioDoc("alertAudio", 3, 3, 1), spoken, 404, 200));
    EXPECT_EQ(0, linkageAlarmSeconds(QByteArray("{\"AudioAlarm\":{\"audioClass\":\"alertAudio\",\"alertAudioID\":3}}"), spoken, 200, 200));
}

TEST(LinkageSwitch, LightDurationIsTheCamerasSetting)
{
    EXPECT_EQ(5, linkageLightSeconds(R"({"WhiteLightAlarm":{"durationTime":5}})", 200));
    EXPECT_EQ(15, linkageLightSeconds(R"({"WhiteLightAlarm":{"durationTime":15}})", 200));
    EXPECT_EQ(0, linkageLightSeconds(R"({"WhiteLightAlarm":{"durationTime":5}})", 404));
    EXPECT_EQ(0, linkageLightSeconds(R"({"WhiteLightAlarm":{}})", 200));
    EXPECT_EQ(0, linkageLightSeconds(R"({"WhiteLightAlarm":{"durationTime":0}})", 200));
    EXPECT_EQ(0, linkageLightSeconds(R"({"WhiteLightAlarm":{"durationTime":61}})", 200));
}

TEST(LinkageSwitch, HeldFlagWithNoListHoldsBoth)
{
    const QByteArray body = R"({"disturbChannelList":[{"disturbEnabled":true,"disturbNotificationList":[]}]})";
    const LinkageSwitch held = linkageSwitchFromDisturb(body, 200);
    EXPECT_TRUE(held.holdsLight);
    EXPECT_TRUE(held.holdsAudio);
}

TEST(LinkageSwitch, WarningListKeepsIdsAndTimesOnePlay)
{
    const QByteArray cap = audioCap(
        "\"isSupportAudioTest\":true,"
        "\"AlertAudioTypeListCap\":["
        "{\"alertAudioID\":1,\"alertAudioDescription\":\"Siren\"},"
        "{\"alertAudioID\":3,\"alertAudioDescription\":\"Warning,this is a restricted area,please keep away\"},"
        "{\"alertAudioID\":10,\"alertAudioDescription\":\"(Siren)&Danger,please keep away\"},"
        "{\"alertAudioID\":11,\"alertAudioDescription\":\"Audio Warning\"},"
        "{\"alertAudioID\":0,\"alertAudioDescription\":\"skipped\"},"
        "{\"alertAudioID\":4,\"alertAudioDescription\":\"\"}"
        "],"
        "\"audioTypeListCap\":["
        "{\"audioID\":1,\"audioDescription\":\"Beep Sound\"},"
        "{\"audioID\":12,\"audioDescription\":\"Beep Sound\"}"
        "],"
        "\"customAudioID\":{\"@min\":1,\"@max\":3}");
    const QVariantList clips = linkageWarningClips(cap, 200);
    ASSERT_EQ(5, clips.size());
    EXPECT_EQ(1, clips.at(0).toMap().value(QStringLiteral("id")).toInt());
    EXPECT_EQ(QStringLiteral("Siren"), clips.at(0).toMap().value(QStringLiteral("name")).toString());
    EXPECT_EQ(3, linkageWarningPlaySeconds(clips.at(0).toMap().value(QStringLiteral("raw")).toString()));
    EXPECT_EQ(3, clips.at(1).toMap().value(QStringLiteral("id")).toInt());
    EXPECT_EQ(QStringLiteral("Warning, this is a restricted area, please keep away"),
              clips.at(1).toMap().value(QStringLiteral("name")).toString());
    EXPECT_EQ(QStringLiteral("Warning,this is a restricted area,please keep away"),
              clips.at(1).toMap().value(QStringLiteral("raw")).toString());
    EXPECT_EQ(5, linkageWarningPlaySeconds(clips.at(1).toMap().value(QStringLiteral("raw")).toString()));
    EXPECT_EQ(0, linkageWarningPlaySeconds(clips.at(2).toMap().value(QStringLiteral("raw")).toString()));
    EXPECT_EQ(0, linkageWarningPlaySeconds(clips.at(3).toMap().value(QStringLiteral("raw")).toString()));
    EXPECT_EQ(12, clips.at(4).toMap().value(QStringLiteral("id")).toInt());
    EXPECT_EQ(QStringLiteral("Beep Sound"), clips.at(4).toMap().value(QStringLiteral("name")).toString());
    EXPECT_EQ(0, linkageWarningPlaySeconds(clips.at(4).toMap().value(QStringLiteral("raw")).toString()));
    EXPECT_EQ(QStringLiteral("Warning, this"), linkageWarningLabel(QStringLiteral("Warning, this")));
    EXPECT_TRUE(linkageWarningClips(cap, 404).isEmpty());
    EXPECT_TRUE(linkageWarningClips(QByteArray("{}"), 200).isEmpty());
    EXPECT_TRUE(linkageWarningClips(QByteArray(), 200).isEmpty());
}

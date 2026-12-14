#include "detectionsound.h"

#include <gtest/gtest.h>

TEST(DetectionSound, UnknownChoicePlaysPing)
{
    EXPECT_EQ(QStringLiteral("ping"), detectionSoundId(QString()));
    EXPECT_EQ(QStringLiteral("ping"), detectionSoundId(QStringLiteral("Ping")));
    EXPECT_EQ(QStringLiteral("ping"), detectionSoundId(QStringLiteral("  PING ")));
    EXPECT_EQ(QStringLiteral("ping"), detectionSoundId(QStringLiteral("nope")));
    EXPECT_EQ(QStringLiteral("pop"), detectionSoundId(QStringLiteral(" POP ")));
    EXPECT_EQ(QStringLiteral("tick"), detectionSoundId(QStringLiteral("tick")));
    EXPECT_EQ(QStringLiteral("drop"), detectionSoundId(QStringLiteral("drop")));
    EXPECT_EQ(QStringLiteral("chime"), detectionSoundId(QStringLiteral("chime")));
    EXPECT_EQ(QStringLiteral("delete"), detectionSoundId(QStringLiteral(" Delete ")));
    EXPECT_EQ(QStringLiteral("bell"), detectionSoundId(QStringLiteral("Bell")));
    EXPECT_EQ(QStringLiteral("bubble"), detectionSoundId(QStringLiteral(" bubble ")));
    EXPECT_EQ(QStringLiteral("alarm"), detectionSoundId(QStringLiteral(" Alarm ")));
    EXPECT_EQ(QStringLiteral("warning"), detectionSoundId(QStringLiteral("Warning")));
    EXPECT_EQ(QStringLiteral("buzzer"), detectionSoundId(QStringLiteral(" buzzer ")));
    EXPECT_EQ(QStringLiteral("motion"), detectionSoundId(QStringLiteral(" Motion ")));
    EXPECT_EQ(QStringLiteral("otheralarm"), detectionSoundId(QStringLiteral("otheralarm")));
    EXPECT_EQ(10000, detectionSoundGapMs());
}

TEST(DetectionSound, VolumeStaysInsideTheFile)
{
    EXPECT_EQ(22, detectionSoundLevelDefault());
    EXPECT_EQ(22, detectionSoundLevel(-1));
    EXPECT_EQ(22, detectionSoundLevel(101));
    EXPECT_EQ(0, detectionSoundLevel(0));
    EXPECT_EQ(22, detectionSoundLevel(22));
    EXPECT_EQ(100, detectionSoundLevel(100));
    EXPECT_DOUBLE_EQ(0.0, detectionSoundGain(0));
    EXPECT_DOUBLE_EQ(0.22, detectionSoundGain(22));
    EXPECT_DOUBLE_EQ(1.0, detectionSoundGain(100));
    EXPECT_DOUBLE_EQ(0.22, detectionSoundGain(1000));
}

TEST(DetectionSound, ACameraWaitsTenSeconds)
{
    DetectionSoundClock clock;
    EXPECT_FALSE(clock.claim(QString(), 1000));
    EXPECT_TRUE(clock.claim(QStringLiteral("10.0.0.1"), 1000));
    EXPECT_FALSE(clock.claim(QStringLiteral("10.0.0.1"), 10999));
    EXPECT_TRUE(clock.claim(QStringLiteral("10.0.0.1"), 11000));
    EXPECT_TRUE(clock.claim(QStringLiteral("10.0.0.2"), 1000));
    EXPECT_TRUE(clock.claim(QStringLiteral("10.0.0.1#3"), 1500));
    EXPECT_FALSE(clock.claim(QStringLiteral("10.0.0.1#3"), 11499));
    EXPECT_TRUE(clock.claim(QStringLiteral("10.0.0.1#3"), 11500));
    EXPECT_TRUE(clock.claim(QStringLiteral("10.0.0.1"), 500));
}

TEST(DetectionSound, EveryTypeSharesTheCamera)
{
    EXPECT_EQ(QStringLiteral("10.0.0.5"),
              detectionSoundCamera(QStringLiteral("10.0.0.5"), QStringLiteral("10.0.0.1#8")));
    EXPECT_EQ(QStringLiteral("10.0.0.5"),
              detectionSoundCamera(QStringLiteral(" 10.0.0.5 "), QStringLiteral("10.0.0.1#8")));
    EXPECT_EQ(QStringLiteral("10.0.0.1#8"),
              detectionSoundCamera(QString(), QStringLiteral("10.0.0.1#8")));
    EXPECT_EQ(QStringLiteral("10.0.0.1#8"),
              detectionSoundCamera(QStringLiteral("  "), QStringLiteral(" 10.0.0.1#8 ")));

    DetectionSoundClock clock;
    const QString camera = detectionSoundCamera(QStringLiteral("10.0.0.5"), QStringLiteral("10.0.0.1#8"));
    EXPECT_TRUE(clock.claim(camera, 1000));
    EXPECT_FALSE(clock.claim(camera, 1001));
    EXPECT_FALSE(clock.claim(camera, 10999));
    EXPECT_TRUE(clock.claim(camera, 11000));
    const QString other = detectionSoundCamera(QStringLiteral("10.0.0.6"), QStringLiteral("10.0.0.1#2"));
    EXPECT_TRUE(clock.claim(other, 1500));
    EXPECT_FALSE(clock.claim(other, 2000));
}

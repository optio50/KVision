#include "yololivelist.h"

#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

TEST(YoloLive, FourCamerasThenTheOldestDrops)
{
    YoloLiveToggle one = yoloLiveToggle({}, QStringLiteral("a"));
    EXPECT_TRUE(one.turnedOn);
    EXPECT_TRUE(one.dropped.isEmpty());
    EXPECT_EQ(QStringList({QStringLiteral("a")}), one.cameras);

    YoloLiveToggle two = yoloLiveToggle(one.cameras, QStringLiteral("b"));
    EXPECT_TRUE(two.turnedOn);
    EXPECT_TRUE(two.dropped.isEmpty());
    EXPECT_EQ((QStringList{QStringLiteral("a"), QStringLiteral("b")}), two.cameras);

    YoloLiveToggle three = yoloLiveToggle(two.cameras, QStringLiteral("c"));
    EXPECT_TRUE(three.turnedOn);
    EXPECT_TRUE(three.dropped.isEmpty());
    EXPECT_EQ((QStringList{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}), three.cameras);

    YoloLiveToggle four = yoloLiveToggle(three.cameras, QStringLiteral("d"));
    EXPECT_TRUE(four.turnedOn);
    EXPECT_TRUE(four.dropped.isEmpty());
    EXPECT_EQ((QStringList{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d")}),
              four.cameras);

    YoloLiveToggle five = yoloLiveToggle(four.cameras, QStringLiteral("e"));
    EXPECT_TRUE(five.turnedOn);
    EXPECT_EQ(QStringLiteral("a"), five.dropped);
    EXPECT_EQ((QStringList{QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d"), QStringLiteral("e")}),
              five.cameras);
}

TEST(YoloLive, TurningOneOffLeavesTheOther)
{
    const YoloLiveToggle off = yoloLiveToggle(
        QStringList{QStringLiteral("a"), QStringLiteral("b")}, QStringLiteral("a"));
    EXPECT_FALSE(off.turnedOn);
    EXPECT_TRUE(off.dropped.isEmpty());
    EXPECT_EQ(QStringList({QStringLiteral("b")}), off.cameras);

    const YoloLiveToggle none = yoloLiveToggle(off.cameras, QStringLiteral("b"));
    EXPECT_FALSE(none.turnedOn);
    EXPECT_TRUE(none.cameras.isEmpty());
}

TEST(YoloLive, ABlankKeyDoesNotChangeTheList)
{
    const QStringList current{QStringLiteral("a"), QStringLiteral("b")};
    const YoloLiveToggle same = yoloLiveToggle(current, QStringLiteral("  "));
    EXPECT_FALSE(same.turnedOn);
    EXPECT_EQ(current, same.cameras);
}

TEST(YoloLive, RepeatsAndALongListKeepTheFourNewest)
{
    const YoloLiveToggle next = yoloLiveToggle(
        QStringList{QStringLiteral("a"), QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
                    QStringLiteral("d"), QStringLiteral("e")},
        QStringLiteral(" f "));
    EXPECT_TRUE(next.turnedOn);
    EXPECT_EQ(QStringLiteral("b"), next.dropped);
    EXPECT_EQ((QStringList{QStringLiteral("c"), QStringLiteral("d"), QStringLiteral("e"), QStringLiteral("f")}),
              next.cameras);
}

TEST(YoloLive, TheListRoundTripsAsJson)
{
    const QString json = yoloLiveListToJson(
        QStringList{QStringLiteral("192.0.0.99#13"), QStringLiteral("192.0.0.99#2"), QStringLiteral("192.0.0.99#13")});
    EXPECT_EQ(QStringLiteral("[\"192.0.0.99#13\",\"192.0.0.99#2\"]"), json);
    EXPECT_EQ((QStringList{QStringLiteral("192.0.0.99#13"), QStringLiteral("192.0.0.99#2")}),
              yoloLiveListFromJson(json));
    EXPECT_TRUE(yoloLiveListFromJson(QStringLiteral("nope")).isEmpty());
}

TEST(YoloLive, TheScoreFloorStartsAtTheLowEnd)
{
    EXPECT_DOUBLE_EQ(0.20, yoloLiveFloor(0.05));
    EXPECT_DOUBLE_EQ(0.20, yoloLiveFloor(0.20));
    EXPECT_DOUBLE_EQ(0.50, yoloLiveFloor(0.50));
    EXPECT_DOUBLE_EQ(0.90, yoloLiveFloor(0.99));
}

TEST(YoloLive, EachCameraKeepsItsOwnScore)
{
    const QString json = QStringLiteral("{\"192.0.0.99#13\":0.5,\"192.0.0.99#2\":0.8}");
    EXPECT_DOUBLE_EQ(0.50, yoloLiveFloorFor(json, QStringLiteral("192.0.0.99#13")));
    EXPECT_DOUBLE_EQ(0.80, yoloLiveFloorFor(json, QStringLiteral("192.0.0.99#2")));
    EXPECT_DOUBLE_EQ(0.20, yoloLiveFloorFor(json, QStringLiteral("192.0.0.99#4")));
    EXPECT_DOUBLE_EQ(0.20, yoloLiveFloorFor(QStringLiteral("{\"192.0.0.99#13\":0.05}"), QStringLiteral("192.0.0.99#13")));
    EXPECT_DOUBLE_EQ(0.20, yoloLiveFloorFor(QStringLiteral("{}"), QStringLiteral("192.0.0.99#13")));
}

TEST(YoloLive, InstalledNeedsTheProgramAndBothModelFiles)
{
    EXPECT_FALSE(yoloLiveInstalledAt(QString(), QString(), QString()));
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString python = dir.filePath(QStringLiteral("python"));
    const QString param = dir.filePath(QStringLiteral("yolo26n.ncnn.param"));
    const QString weights = dir.filePath(QStringLiteral("yolo26n.ncnn.bin"));
    QFile program(python);
    ASSERT_TRUE(program.open(QIODevice::WriteOnly));
    program.write("#!/bin/sh\n");
    program.close();
    program.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    EXPECT_FALSE(yoloLiveInstalledAt(python, param, weights));
    QFile paramFile(param);
    ASSERT_TRUE(paramFile.open(QIODevice::WriteOnly));
    paramFile.write("p");
    paramFile.close();
    EXPECT_FALSE(yoloLiveInstalledAt(python, param, weights));
    QFile weightFile(weights);
    ASSERT_TRUE(weightFile.open(QIODevice::WriteOnly));
    weightFile.write("b");
    weightFile.close();
    EXPECT_TRUE(yoloLiveInstalledAt(python, param, weights));
    QFile empty(param);
    ASSERT_TRUE(empty.open(QIODevice::WriteOnly | QIODevice::Truncate));
    empty.close();
    EXPECT_FALSE(yoloLiveInstalledAt(python, param, weights));
}

TEST(YoloLive, ThePictureChannelIsTheSubStreamFirst)
{
    EXPECT_EQ(1302, yoloLivePictureChannel(13, false));
    EXPECT_EQ(1301, yoloLivePictureChannel(13, true));
    EXPECT_EQ(102, yoloLivePictureChannel(1, false));
    EXPECT_EQ(102, yoloLivePictureChannel(0, false));
}

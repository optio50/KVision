#include "otherscore.h"

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

TEST(OtherScore, HighestScoreBecomesTheTag)
{
    EXPECT_EQ(otherScoreTarget({}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("person"), 0.84}}), QStringLiteral("human"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.73}}), QStringLiteral("vehicle"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("animal"), 0.83}}), QStringLiteral("animal"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.42}, {QStringLiteral("person"), 0.26}}),
              QStringLiteral("vehicle"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("person"), 0.40}, {QStringLiteral("car"), 0.40}}),
              QStringLiteral("human"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("animal"), 0.06}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.15}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.20}}), QStringLiteral("vehicle"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.199}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("tree"), 0.90}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("Vehicle"), 0.50}}), QStringLiteral("vehicle"));
}

TEST(OtherScore, AFailedCropIsScoredAgainOnTheWholePicture)
{
    EXPECT_TRUE(otherScoreRetryFull(true, QStringLiteral("other")));
    EXPECT_FALSE(otherScoreRetryFull(true, QStringLiteral("human")));
    EXPECT_FALSE(otherScoreRetryFull(true, QStringLiteral("vehicle")));
    EXPECT_FALSE(otherScoreRetryFull(true, QStringLiteral("animal")));
    EXPECT_FALSE(otherScoreRetryFull(false, QStringLiteral("other")));
    EXPECT_FALSE(otherScoreRetryFull(true, QString()));
}

TEST(OtherScore, ASmallCropUsesTheWholePicture)
{
    EXPECT_FALSE(otherScoreUsesCrop(QSize()));
    EXPECT_FALSE(otherScoreUsesCrop(QSize(140, 153)));
    EXPECT_FALSE(otherScoreUsesCrop(QSize(149, 400)));
    EXPECT_FALSE(otherScoreUsesCrop(QSize(32, 92)));
    EXPECT_TRUE(otherScoreUsesCrop(QSize(150, 150)));
    EXPECT_TRUE(otherScoreUsesCrop(QSize(288, 153)));
    EXPECT_TRUE(otherScoreUsesCrop(QSize(672, 281)));
    EXPECT_TRUE(otherScoreUsesCrop(QSize(202, 616)));
}

TEST(OtherScore, OnlyOtherWithAPictureIsHeld)
{
    EXPECT_TRUE(otherScoreHoldsLog(QStringLiteral("other"), true, true));
    EXPECT_TRUE(otherScoreHoldsLog(QStringLiteral(" Other "), true, true));
    EXPECT_FALSE(otherScoreHoldsLog(QStringLiteral("other"), true, false));
    EXPECT_FALSE(otherScoreHoldsLog(QStringLiteral("other"), false, true));
    EXPECT_FALSE(otherScoreHoldsLog(QStringLiteral("human"), true, true));
    EXPECT_FALSE(otherScoreHoldsLog(QStringLiteral("vehicle"), true, true));
    EXPECT_FALSE(otherScoreHoldsLog(QStringLiteral("animal"), true, true));
    EXPECT_FALSE(otherScoreHoldsLog(QString(), true, true));
    EXPECT_TRUE(otherEventBringsPicture(QStringLiteral("<detectionPicturesNumber>1</detectionPicturesNumber>")));
    EXPECT_FALSE(otherEventBringsPicture(QStringLiteral("<detectionPicturesNumber>0</detectionPicturesNumber>")));
    EXPECT_FALSE(otherEventBringsPicture(QStringLiteral("<eventType>linedetection</eventType>")));
}

TEST(OtherScore, ThePictureMatchesTheHeldEvent)
{
    EXPECT_TRUE(otherScorePictureMatches(QStringLiteral("10.0.0.4"), 0, 100, false, QStringLiteral("Line crossing"),
                                         QStringLiteral("10.0.0.4"), 0, 100, QStringLiteral("Line crossing")));
    EXPECT_FALSE(otherScorePictureMatches(QStringLiteral("10.0.0.4"), 0, 100, false, QStringLiteral("Line crossing"),
                                          QStringLiteral("10.0.0.4"), 0, 101, QStringLiteral("Line crossing")));
    EXPECT_TRUE(otherScorePictureMatches(QStringLiteral("10.0.0.8"), 2, 50, true, QStringLiteral("Tracking"),
                                         QStringLiteral("10.0.0.8"), 2, 53, QString()));
    EXPECT_FALSE(otherScorePictureMatches(QStringLiteral("10.0.0.8"), 2, 50, true, QStringLiteral("Tracking"),
                                          QStringLiteral("10.0.0.8"), 2, 54, QString()));
    EXPECT_FALSE(otherScorePictureMatches(QStringLiteral("10.0.0.8"), 2, 50, true, QStringLiteral("Tracking"),
                                          QStringLiteral("10.0.0.8"), 2, 50, QStringLiteral("Line crossing")));
}

TEST(OtherScore, InstalledMeansTheProgramTheMarkerAndTheScript)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString python = dir.filePath(QStringLiteral("python"));
    const QString ready = dir.filePath(QStringLiteral("ready"));
    const QString script = dir.filePath(QStringLiteral("other_score.py"));
    EXPECT_FALSE(otherScoreInstalledAt(python, ready, script));
    QFile py(python);
    ASSERT_TRUE(py.open(QIODevice::WriteOnly));
    py.write("#!/bin/sh\n");
    py.close();
    ASSERT_TRUE(py.setPermissions(QFile::ExeUser | QFile::ReadUser | QFile::WriteUser));
    QFile marker(ready);
    ASSERT_TRUE(marker.open(QIODevice::WriteOnly));
    marker.write("MDV6-yolov10-c\n");
    marker.close();
    EXPECT_FALSE(otherScoreInstalledAt(python, ready, script));
    QFile sc(script);
    ASSERT_TRUE(sc.open(QIODevice::WriteOnly));
    sc.write("print('ok')\n");
    sc.close();
    EXPECT_TRUE(otherScoreInstalledAt(python, ready, script));
}

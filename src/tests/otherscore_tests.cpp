#include "otherscore.h"

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QImage>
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
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("dog"), 0.55}}), QStringLiteral("animal"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("truck"), 0.61}}), QStringLiteral("vehicle"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("chair"), 0.90}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("bear"), 0.70}, {QStringLiteral("car"), 0.40}}),
              QStringLiteral("animal"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("giraffe"), 0.19}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("bicycle"), 0.33}}), QStringLiteral("vehicle"));
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("bird"), 0.22}}), QStringLiteral("animal"));
}

TEST(OtherScore, TheChosenScoreIsTheOneThatNamedTheTag)
{
    double score = 0;
    EXPECT_EQ(otherScoreTarget({}, &score), QStringLiteral("other"));
    EXPECT_DOUBLE_EQ(score, -1);
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.73}}, &score), QStringLiteral("vehicle"));
    EXPECT_DOUBLE_EQ(score, 0.73);
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.15}}, &score), QStringLiteral("other"));
    EXPECT_DOUBLE_EQ(score, -1);
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("person"), 0.40}, {QStringLiteral("car"), 0.40}}, &score),
              QStringLiteral("human"));
    EXPECT_DOUBLE_EQ(score, 0.40);
    EXPECT_EQ(otherScoreTarget({{QStringLiteral("car"), 0.20}}, &score), QStringLiteral("vehicle"));
    EXPECT_DOUBLE_EQ(score, 0.20);
}

TEST(OtherScore, ALoneHumanOnTheCropIsDropped)
{
    EXPECT_EQ(otherScoreKeepHuman({}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreKeepHuman({{QStringLiteral("bench"), 0.40}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreKeepHuman({{QStringLiteral("chair"), 0.90}}), QStringLiteral("other"));
    EXPECT_EQ(otherScoreKeepHuman({{QStringLiteral("person"), 0.15}}), QStringLiteral("human"));
    EXPECT_EQ(otherScoreKeepHuman({{QStringLiteral("car"), 0.72}}), QStringLiteral("human"));
    EXPECT_EQ(otherScoreKeepHuman({{QStringLiteral("dog"), 0.10}}), QStringLiteral("human"));
    EXPECT_EQ(otherScoreKeepHuman({{QStringLiteral("chair"), 0.90}, {QStringLiteral("truck"), 0.06}}),
              QStringLiteral("human"));
}

TEST(OtherScore, TheScoreBesideTheTagIsTheOneThatDecidedIt)
{
    const OtherScoreResult vehicle = otherScoreFinish(true, {{QStringLiteral("car"), 0.73}}, false, {});
    EXPECT_EQ(vehicle.target, QStringLiteral("vehicle"));
    EXPECT_DOUBLE_EQ(vehicle.score, 0.73);

    const OtherScoreResult retried = otherScoreFinish(
        true, {{QStringLiteral("chair"), 0.90}}, true, {{QStringLiteral("car"), 0.42}});
    EXPECT_EQ(retried.target, QStringLiteral("vehicle"));
    EXPECT_DOUBLE_EQ(retried.score, 0.42);

    const OtherScoreResult kept = otherScoreFinish(
        true, {{QStringLiteral("person"), 0.84}}, true, {{QStringLiteral("person"), 0.15}});
    EXPECT_EQ(kept.target, QStringLiteral("human"));
    EXPECT_DOUBLE_EQ(kept.score, 0.84);

    const OtherScoreResult dropped = otherScoreFinish(
        true, {{QStringLiteral("person"), 0.84}}, true, {{QStringLiteral("chair"), 0.90}});
    EXPECT_EQ(dropped.target, QStringLiteral("other"));
    EXPECT_DOUBLE_EQ(dropped.score, -1);

    const OtherScoreResult whole = otherScoreFinish(false, {{QStringLiteral("car"), 0.20}}, false, {});
    EXPECT_EQ(whole.target, QStringLiteral("vehicle"));
    EXPECT_DOUBLE_EQ(whole.score, 0.20);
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

TEST(OtherScore, ALargeBoxScoresTheCameraRectangle)
{
    const QSize size(1920, 1080);
    const QRect box = otherScoreBoxToScore(size, 0.141, 0.293, 0.057, 0.072);
    EXPECT_EQ(box, QRect(262, 308, 125, 93));
    const QRect expanded = smartFittedTarget(size, 0.141, 0.293, 0.057, 0.072);
    EXPECT_NE(box, expanded);
    EXPECT_TRUE(otherScoreUsesCrop(expanded.size()));
    EXPECT_FALSE(otherScoreBoxToScore(size, 0, 0, 0, 0).isValid());
    const QRect edge = otherScoreBoxToScore(size, 0.0, 0.2, 0.1, 0.2);
    EXPECT_EQ(edge.x(), 0);
    EXPECT_EQ(edge.width(), 200);
}

TEST(OtherScore, ASmallBoxScoresAWiderPiece)
{
    const QSize panorama(1920, 544);
    const QRect wide = otherScoreBoxToScore(panorama, 0.6, 0.0625, 0.00664063, 0.0472222);
    EXPECT_EQ(wide, QRect(1032, 0, 252, 179));
    EXPECT_EQ(otherScoreSmallBoxPad(), 120);
    const QRect raw = otherScoreCameraRect(panorama, 0.6, 0.0625, 0.00664063, 0.0472222);
    EXPECT_EQ(raw, QRect(1152, 34, 12, 25));
    EXPECT_NE(wide, raw);

    const QSize frame(1920, 1080);
    EXPECT_EQ(otherScoreBoxToScore(frame, 0.10, 0.10, 0.02, 0.02), QRect(72, 0, 278, 249));
    EXPECT_FALSE(otherScoreBoxToScore(QSize(200, 200), 0.4, 0.4, 0.1, 0.1).isValid());
}

TEST(OtherScore, TheRedStrokeIsTakenOffTheBox)
{
    QImage image(30, 20, QImage::Format_RGB32);
    image.fill(qRgb(10, 20, 80));
    for (int x = 0; x < image.width(); ++x) {
        image.setPixel(x, 0, qRgb(255, 0, 0));
        image.setPixel(x, image.height() - 1, qRgb(255, 0, 0));
    }
    for (int y = 0; y < image.height(); ++y) {
        image.setPixel(0, y, qRgb(255, 0, 0));
        image.setPixel(image.width() - 1, y, qRgb(255, 0, 0));
    }
    const QImage stripped = otherScoreStripFrame(image);
    EXPECT_EQ(stripped.size(), image.size());
    EXPECT_EQ(stripped.pixel(0, 0), qRgb(140, 140, 140));
    EXPECT_EQ(stripped.pixel(15, 0), qRgb(140, 140, 140));
    EXPECT_EQ(stripped.pixel(15, 19), qRgb(140, 140, 140));
    EXPECT_EQ(stripped.pixel(15, 10), qRgb(10, 20, 80));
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

TEST(OtherScore, AnEmptyTrackingSnapshotIsDroppedOnceTheVisitScores)
{
    EXPECT_TRUE(otherScoreNamedTarget(QStringLiteral("human")));
    EXPECT_TRUE(otherScoreNamedTarget(QStringLiteral("Vehicle")));
    EXPECT_TRUE(otherScoreNamedTarget(QStringLiteral(" animal ")));
    EXPECT_FALSE(otherScoreNamedTarget(QStringLiteral("other")));
    EXPECT_FALSE(otherScoreNamedTarget(QString()));
    EXPECT_TRUE(otherScoreDropsEmpty(true, true, true, false));
    EXPECT_FALSE(otherScoreDropsEmpty(true, true, true, true));
    EXPECT_FALSE(otherScoreDropsEmpty(true, false, true, false));
    EXPECT_FALSE(otherScoreDropsEmpty(true, true, false, false));
    EXPECT_FALSE(otherScoreDropsEmpty(false, true, true, false));
    EXPECT_EQ(otherScoreTrackingShots(), 4);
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
    marker.write("yolo26n\n");
    marker.close();
    EXPECT_FALSE(otherScoreInstalledAt(python, ready, script));
    QFile sc(script);
    ASSERT_TRUE(sc.open(QIODevice::WriteOnly));
    sc.write("print('ok')\n");
    sc.close();
    EXPECT_TRUE(otherScoreInstalledAt(python, ready, script));
}

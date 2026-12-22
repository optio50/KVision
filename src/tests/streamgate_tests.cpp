#include "ffmpegerrortail.h"
#include "hwdecode_decision.h"
#include "layoutlogin.h"

#include <gtest/gtest.h>

TEST(CoveredLiveFrame, ShowsOnePictureInFour)
{
    EXPECT_TRUE(presentCoveredLiveFrame(true, true, true, 0));
    EXPECT_FALSE(presentCoveredLiveFrame(true, true, true, 1));
    EXPECT_FALSE(presentCoveredLiveFrame(true, true, true, 2));
    EXPECT_FALSE(presentCoveredLiveFrame(true, true, true, 3));
    EXPECT_TRUE(presentCoveredLiveFrame(true, true, true, 4));
    EXPECT_TRUE(presentCoveredLiveFrame(true, true, true, 8));
}

TEST(CoveredLiveFrame, LeavesAVisibleCameraAndARecordingAlone)
{
    EXPECT_TRUE(presentCoveredLiveFrame(false, true, true, 1));
    EXPECT_TRUE(presentCoveredLiveFrame(true, false, true, 1));
    EXPECT_TRUE(presentCoveredLiveFrame(true, true, false, 1));
    EXPECT_TRUE(presentCoveredLiveFrame(true, true, true, -1));
}

TEST(LayoutLogin, OneTryBeforeTheRest)
{
    EXPECT_EQ(layoutLoginChoice(false, false, false, LayoutProbe::None), LayoutLoginChoice::Open);
    EXPECT_EQ(layoutLoginChoice(true, false, true, LayoutProbe::None), LayoutLoginChoice::Open);
    EXPECT_EQ(layoutLoginChoice(true, false, false, LayoutProbe::None), LayoutLoginChoice::Wait);
    EXPECT_EQ(layoutLoginChoice(true, false, false, LayoutProbe::Running), LayoutLoginChoice::Wait);
    EXPECT_EQ(layoutLoginChoice(true, false, false, LayoutProbe::Opened), LayoutLoginChoice::Open);
}

TEST(LayoutLogin, ARefusalBlocksAndATimeoutDoesNot)
{
    EXPECT_EQ(layoutLoginChoice(true, true, true, LayoutProbe::Opened), LayoutLoginChoice::Block);
    EXPECT_EQ(layoutLoginChoice(true, true, false, LayoutProbe::None), LayoutLoginChoice::Block);
    EXPECT_EQ(layoutLoginChoice(true, false, false, LayoutProbe::Blocked), LayoutLoginChoice::Block);
    EXPECT_EQ(layoutLoginChoice(true, false, false, LayoutProbe::Opened), LayoutLoginChoice::Open);
}

TEST(FfmpegErrorTail, StaysBoundedWhileTheProcessRuns)
{
    QByteArray tail;
    tail = appendFfmpegErrorTail(tail, QByteArray());
    EXPECT_TRUE(tail.isEmpty());
    EXPECT_TRUE(ffmpegErrorSummary(tail).isEmpty());

    tail = appendFfmpegErrorTail(tail, QByteArray("first\n"));
    tail = appendFfmpegErrorTail(tail, QByteArray(7000, 'a'));
    tail = appendFfmpegErrorTail(tail, QByteArray("\nlast line\n"));
    EXPECT_LE(tail.size(), 8192);
    EXPECT_EQ(ffmpegErrorSummary(tail), QStringLiteral("last line"));

    const QByteArray huge(20000, 'b');
    const QByteArray kept = appendFfmpegErrorTail(QByteArray("keep"), huge, 100);
    EXPECT_EQ(kept.size(), 100);
    EXPECT_EQ(kept, huge.right(100));
}

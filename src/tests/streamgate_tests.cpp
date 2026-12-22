#include "hwdecode_decision.h"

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

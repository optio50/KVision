#include "liveaudio.h"

#include <gtest/gtest.h>

TEST(LiveAudio, VolumeZeroDoesNotDecode)
{
    EXPECT_FALSE(decodeLiveAudio(0.0, false));
}

TEST(LiveAudio, VolumeAboveZeroDecodes)
{
    EXPECT_TRUE(decodeLiveAudio(0.25, false));
    EXPECT_TRUE(decodeLiveAudio(1.0, false));
}

TEST(LiveAudio, DisableAudioEntirelyDoesNotDecode)
{
    EXPECT_FALSE(decodeLiveAudio(1.0, true));
    EXPECT_FALSE(decodeLiveAudio(0.0, true));
}

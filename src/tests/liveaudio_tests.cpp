#include "archiveaudio.h"
#include "audioopen.h"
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

TEST(AudioOpen, RetriesAfterAFailedOpen)
{
    // Audio has no hardware retry. A failed open drops the codec context.
    const bool codecLeftAllocated = !dropCodecAfterFailedOpen(false);
    EXPECT_FALSE(codecLeftAllocated);

    // Copying the stream parameters in is the same kind of failure.
    EXPECT_TRUE(dropCodecAfterFailedOpen(false));

    // Video that is about to open the software decoder frees the context itself.
    EXPECT_FALSE(dropCodecAfterFailedOpen(true));

    // The context is gone, so the decoder is not open. The first attempt was used.
    // Raising the volume tries again. An open decoder stays up.
    const bool decoderOpen = codecLeftAllocated;
    EXPECT_TRUE(retryAudioOpen(true, decoderOpen, true));
    EXPECT_FALSE(retryAudioOpen(false, false, true));
    EXPECT_FALSE(retryAudioOpen(true, true, true));

    // A later success stays on the stream that is already playing.
    EXPECT_FALSE(audioRetryReconnectsVideo());
}

TEST(ArchiveAudio, RetriesAfterAFailedStart)
{
    // The device is open at this rate. Leave it.
    EXPECT_FALSE(retryArchiveAudioStart(true, true, true, 5000));

    // start() returned no device. The gap has not passed.
    EXPECT_FALSE(retryArchiveAudioStart(true, false, true, 100));
    // The gap has passed, so the next stable chunk starts it again.
    EXPECT_TRUE(retryArchiveAudioStart(true, false, true, 2000));

    // A rate change uses that same gap.
    EXPECT_FALSE(retryArchiveAudioStart(true, true, false, 100));
    EXPECT_TRUE(retryArchiveAudioStart(true, true, false, 2000));

    // Nothing is open yet. The first stable rate starts at once.
    EXPECT_TRUE(retryArchiveAudioStart(false, false, true, 0));
}

TEST(LiveAudio, DisableAudioEntirelyDoesNotDecode)
{
    EXPECT_FALSE(decodeLiveAudio(1.0, true));
    EXPECT_FALSE(decodeLiveAudio(0.0, true));
}

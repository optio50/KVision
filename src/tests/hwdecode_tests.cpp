#include "hwdecode_decision.h"

#include <gtest/gtest.h>

#include <vector>

TEST(HwDecodeOptions, OffAddsNoKeys)
{
    QVariantMap user;
    user.insert(QStringLiteral("rtsp_transport"), QStringLiteral("tcp"));

    const QVariantMap out = hwDecodeOptions(QStringLiteral("off"), true, user);

    EXPECT_EQ(out, user);
    EXPECT_FALSE(out.contains(QStringLiteral("hwaccel")));
    EXPECT_FALSE(out.contains(QStringLiteral("hwaccel_output")));
}

TEST(HwDecodeOptions, AutoWithoutProbeAddsNoKeys)
{
    QVariantMap user;
    user.insert(QStringLiteral("stimeout"), 5000000);

    const QVariantMap out = hwDecodeOptions(QStringLiteral("auto"), false, user);

    EXPECT_EQ(out, user);
    EXPECT_FALSE(out.contains(QStringLiteral("hwaccel")));
}

TEST(HwDecodeOptions, AutoWithProbeAddsBothKeys)
{
    QVariantMap user;
    user.insert(QStringLiteral("stimeout"), 5000000);

    const QVariantMap out = hwDecodeOptions(QStringLiteral("auto"), true, user);

    EXPECT_EQ(out.value(QStringLiteral("hwaccel")).toString(), QStringLiteral("vaapi"));
    EXPECT_EQ(out.value(QStringLiteral("hwaccel_output")).toString(), QStringLiteral("glx"));
    EXPECT_EQ(out.value(QStringLiteral("stimeout")).toInt(), 5000000);
}

TEST(HwDecodeOptions, ExistingHwaccelIsUnchanged)
{
    QVariantMap user;
    user.insert(QStringLiteral("hwaccel"), QStringLiteral("cuda"));

    const QVariantMap out = hwDecodeOptions(QStringLiteral("auto"), true, user);

    EXPECT_EQ(out, user);
    EXPECT_FALSE(out.contains(QStringLiteral("hwaccel_output")));
}

TEST(HwDecodeOptions, TransientHandoffTriesAgainOnTheNextOpen)
{
    EXPECT_TRUE(hardwareRejectedForOpen(true, false));
    EXPECT_FALSE(hardwareRejectedForOpen(true, true));
    EXPECT_FALSE(hardwareRejectedForOpen(false, false));
    EXPECT_FALSE(hardwareRejectedForOpen(false, true));
}

TEST(HwDecodeOptions, WiderGraphicsRowStaysOnTheProcessor)
{
    EXPECT_TRUE(graphicsRowWiderThanPicture(352, 384, 1));
    EXPECT_FALSE(graphicsRowWiderThanPicture(1920, 1920, 1));
    EXPECT_FALSE(graphicsRowWiderThanPicture(1280, 1280, 1));
    EXPECT_FALSE(graphicsRowWiderThanPicture(1920, 3840, 2));
    EXPECT_TRUE(graphicsRowWiderThanPicture(1920, 4096, 2));
    EXPECT_FALSE(graphicsRowWiderThanPicture(352, 384, 0));
    EXPECT_FALSE(graphicsRowWiderThanPicture(0, 384, 1));
    EXPECT_FALSE(graphicsRowWiderThanPicture(352, 0, 1));
}

TEST(HwDecodeOptions, UnknownSettingAddsNoKeys)
{
    const QVariantMap out = hwDecodeOptions(QStringLiteral("yes"), true, QVariantMap());

    EXPECT_TRUE(out.isEmpty());
}

TEST(LiveMailbox, KeepsTheNewestVideoAndTheAudioBesideIt)
{
    LatestHold<int> video;
    std::vector<int> immediate;

    auto push = [&](bool isVideo, bool realTime, int frame) {
        if (coalesceLiveVideo(isVideo, realTime))
            video.push(frame);
        else
            immediate.push_back(frame);
    };

    push(true, true, 1);
    push(true, true, 2);
    push(true, true, 3);
    push(false, true, 7);

    const std::optional<int> newest = video.take();
    ASSERT_TRUE(newest.has_value());
    EXPECT_EQ(*newest, 3);
    ASSERT_EQ(immediate.size(), 1u);
    EXPECT_EQ(immediate[0], 7);
}

TEST(LiveMailbox, FilePlaybackKeepsEveryVideoFrame)
{
    LatestHold<int> video;
    std::vector<int> immediate;

    auto push = [&](bool isVideo, bool realTime, int frame) {
        if (coalesceLiveVideo(isVideo, realTime))
            video.push(frame);
        else
            immediate.push_back(frame);
    };

    push(true, false, 1);
    push(true, false, 2);
    push(true, false, 3);

    EXPECT_FALSE(video.take().has_value());
    ASSERT_EQ(immediate.size(), 3u);
    EXPECT_EQ(immediate[0], 1);
    EXPECT_EQ(immediate[1], 2);
    EXPECT_EQ(immediate[2], 3);
}

TEST(LiveMailbox, FirstPushSchedulesOneFlush)
{
    LatestHold<int> hold;
    EXPECT_TRUE(hold.push(1));
    EXPECT_FALSE(hold.push(2));
    EXPECT_FALSE(hold.push(3));

    const std::optional<int> newest = hold.take();
    ASSERT_TRUE(newest.has_value());
    EXPECT_EQ(*newest, 3);
    EXPECT_FALSE(hold.take().has_value());
}

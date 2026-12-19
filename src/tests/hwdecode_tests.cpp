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

TEST(HwDecodeOptions, GraphicsRowNamesEachCameraOnce)
{
    QSet<QString> seen;
    const QString first = takeGraphicsRowAnnouncement(&seen, QStringLiteral("192.0.0.51:1"), QStringLiteral("Side Yard 2"), 352, 240);
    EXPECT_EQ(first, QStringLiteral("Side Yard 2, 352x240. A picture whose graphics row is wider than the picture stayed on the processor."));
    EXPECT_TRUE(takeGraphicsRowAnnouncement(&seen, QStringLiteral("192.0.0.51:1"), QStringLiteral("Side Yard 2"), 2560, 1440).isEmpty());
    const QString second = takeGraphicsRowAnnouncement(&seen, QStringLiteral("192.0.0.22:3"), QStringLiteral("Driveway"), 640, 480);
    EXPECT_TRUE(second.startsWith(QStringLiteral("Driveway, 640x480. ")));
    const QString unnamed = takeGraphicsRowAnnouncement(&seen, QStringLiteral("cam"), QString(), 704, 480);
    EXPECT_EQ(unnamed, QStringLiteral("704x480. A picture whose graphics row is wider than the picture stayed on the processor."));
    EXPECT_TRUE(takeGraphicsRowAnnouncement(&seen, QString(), QString(), 352, 240).isEmpty());
}

TEST(HwDecodeOptions, WiderGraphicsRowIsCopiedByItsVisibleWidth)
{
    const uint8_t src[] = {1, 2, 3, 4, 9, 9};
    uint8_t dst[4] = {0, 0, 0, 0};
    EXPECT_TRUE(copyVisibleGraphicsRow(src, 6, dst, 4, 1));
    EXPECT_EQ(dst[0], 1);
    EXPECT_EQ(dst[3], 4);
    EXPECT_FALSE(copyVisibleGraphicsRow(src, 3, dst, 4, 1));
    EXPECT_EQ(visibleGraphicsRowBytes(640, 1), 640);
    EXPECT_EQ(visibleGraphicsRowBytes(1920, 2), 3840);
    EXPECT_EQ(graphicsRowDraw(640, 640, 1, true), GraphicsRowDraw::PutAsIs);
    EXPECT_EQ(graphicsRowDraw(640, 768, 1, true), GraphicsRowDraw::CopyVisible);
    EXPECT_EQ(graphicsRowDraw(1920, 1920, 1, true), GraphicsRowDraw::PutAsIs);
    EXPECT_EQ(graphicsRowDraw(1920, 4096, 2, true), GraphicsRowDraw::CopyVisible);
    EXPECT_EQ(graphicsRowDraw(352, 200, 1, true), GraphicsRowDraw::LeaveOnProcessor);
    EXPECT_EQ(graphicsRowDraw(640, 768, 0, true), GraphicsRowDraw::PutAsIs);
    EXPECT_EQ(graphicsRowDraw(640, 768, 1, false), GraphicsRowDraw::PutAsIs);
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

TEST(StreamFrameRate, CountsFramesTheStreamDelivered)
{
    EXPECT_EQ(streamFramesPerSecond(20, 1000), 20);
    EXPECT_EQ(streamFramesPerSecond(30, 1500), 20);
    EXPECT_EQ(streamFramesPerSecond(8, 1000), 8);
    EXPECT_EQ(streamFramesPerSecond(0, 1000), 0);
    EXPECT_EQ(streamFramesPerSecond(20, 0), 0);
    EXPECT_EQ(streamFramesPerSecond(-1, 1000), 0);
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

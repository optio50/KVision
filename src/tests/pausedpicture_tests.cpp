#include "pausedpicture.h"

#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

TEST(PausedPicture, AMissingPictureIsNotOwned)
{
    EXPECT_FALSE(pausedPictureIsOwned(0, 0));
    EXPECT_FALSE(pausedPictureIsOwned(1, 1));
    EXPECT_TRUE(pausedPictureIsOwned(2, 2));
}

TEST(PausedPicture, AGrayFrameStaysGray)
{
    const int width = 16;
    const int height = 16;
    std::vector<uint8_t> y(width * height, 126);
    std::vector<uint8_t> u((width / 2) * (height / 2), 128);
    std::vector<uint8_t> v((width / 2) * (height / 2), 128);
    const uint8_t *src[4] = {y.data(), u.data(), v.data(), nullptr};
    const int stride[4] = {width, width / 2, width / 2, 0};
    std::vector<uint8_t> rgb(width * height * 4, 0);

    EXPECT_TRUE(copySoftwarePlanesToRgb32(AV_PIX_FMT_YUV420P, width, height, src, stride, rgb.data(), width * 4));

    const int b = rgb[0];
    const int g = rgb[1];
    const int r = rgb[2];
    EXPECT_NEAR(r, g, 12);
    EXPECT_NEAR(g, b, 12);
    EXPECT_GT(r, 70);
    EXPECT_EQ(rgb[3], 0xff);
    EXPECT_FALSE(copySoftwarePlanesToRgb32(AV_PIX_FMT_YUV420P, width, height, src, stride, nullptr, width * 4));
}

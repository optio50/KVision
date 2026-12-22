#include "consolequiet.h"

#include <gtest/gtest.h>
#include <string>

namespace {

bool noise(const char *line)
{
    const std::string text(line);
    return routineConsoleNoise(text.data(), text.size());
}

} // namespace

TEST(ConsoleQuiet, HidesTheSdkIpv6BindAndTheExpectedSearch)
{
    EXPECT_TRUE(noise("schina GetIPv6ToAdapterInfo_Inter_Posix error 1 bind,errno=98"));
    EXPECT_TRUE(noise("Warning: [ISAPI] Standalone camera; using SDK recording search"));
}

TEST(ConsoleQuiet, HidesAStreamReadTimeout)
{
    EXPECT_TRUE(noise(
        "Warning: [QmlAVDemuxer @ 0x1] Unable read frame: \"Connection timed out\" (-110)"));
}

TEST(ConsoleQuiet, KeepsInformationalLinesAndRealFailures)
{
    EXPECT_FALSE(noise("Hardware decode: available (VAAPI)"));
    EXPECT_FALSE(noise("Archive picture: graphics chip"));
    EXPECT_FALSE(noise("Warning: [Hikvision] Login failed for IP: 192.0.0.4"));
    EXPECT_FALSE(noise("KVision version: 3.13.0"));
}

#include "hikvisionptzaim.h"

#include <gtest/gtest.h>

TEST(PtzHome, PresetOneStoresTheView)
{
    EXPECT_EQ(1, ptzHomePreset());
    EXPECT_TRUE(ptzPresetStoresAView(ptzHomePreset()));
    EXPECT_TRUE(ptzPresetStoresAView(32));
    EXPECT_FALSE(ptzPresetStoresAView(0));
    EXPECT_FALSE(ptzPresetStoresAView(33));
    EXPECT_FALSE(ptzPresetStoresAView(34));
}

#include "vaapi_handoff_lock.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

TEST(VaapiHandoff, HandoffAndContextFreeDoNotOverlap)
{
    std::atomic<int> inside{0};
    std::atomic<int> overlap{0};

    auto occupy = [&](auto enter) {
        enter([&] {
            const int now = inside.fetch_add(1) + 1;
            if (now > 1)
                overlap.fetch_add(1);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            inside.fetch_sub(1);
        });
    };

    for (int i = 0; i < 8; ++i) {
        std::thread handoff([&] { occupy([](auto &&body) { duringVaapiHandoff(body); }); });
        std::thread freeing([&] { occupy([](auto &&body) { duringVaapiContextFree(body); }); });
        handoff.join();
        freeing.join();
    }

    EXPECT_EQ(overlap.load(), 0);
    EXPECT_EQ(inside.load(), 0);
}

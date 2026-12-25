// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace psxns {
// One-shot, level-triggered test device. Countdown avoids deadline wrap.
class Timer {
    std::uint32_t left = 0;
    bool asserted = false;
public:
    void arm(std::uint32_t delay) {
        left = delay;
        asserted = false;
    }
    void advance(std::uint32_t delta) {
        if (!left) return;
        if (delta < left) left -= delta;
        else {
            left = 0;
            asserted = true;
        }
    }
    void acknowledge() { asserted = false; }
    bool pending() const { return asserted; }
    std::uint32_t remaining() const { return left; }
};
}

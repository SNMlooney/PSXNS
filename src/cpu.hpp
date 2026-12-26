// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mmu.hpp"
#include <ostream>

namespace psxns {
struct Cpu {
    std::array<u64,31> x{};
    explicit Cpu(u64 start = Board::entry) : pc(start) {}
    Mmu mmu;
    u64 pc;
    u64 far = 0;
    u32 esr = 0;
    unsigned aborts = 0;
    unsigned steps = 0;
    unsigned irqs = 0;
    u64 vbar = 0, elr = 0;
    bool irq_masked = true, handling = false;
    void run(Board&, unsigned budget = 4096, std::ostream* trace = nullptr);
private:
    bool saved_mask = true;
    bool execute(Board&, u32);
};
inline constexpr u8 mmu_demo[] = {
#include "../guest/mmu.inc"
};
inline constexpr u8 mmu_low_demo[] = {
#include "../guest/mmu_low.inc"
};
inline constexpr u8 timer_demo[] = {
#include "../guest/timer.inc"
};
inline constexpr u8 hello[] = {
#include "../guest/hello.inc"
};
}

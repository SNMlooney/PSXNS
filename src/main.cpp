// SPDX-License-Identifier: GPL-3.0-only
#include "cpu.hpp"
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    using namespace psxns;
    bool timer = false, trace = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--timer") timer = true;
        else if (arg == "--trace") trace = true;
        else {
            std::cerr << "usage: psxns [--timer] [--trace]\n";
            return 2;
        }
    }
    Cpu cpu;
    Board board(timer ? std::span<const u8>(timer_demo) : std::span<const u8>(hello));
    try {
        cpu.run(board, 4096, trace ? &std::cerr : nullptr);
        const auto count = board.read(Board::scratch, 4);
        if (timer) {
            if (cpu.irqs != 1 || count != 1 || cpu.x[6] != count || cpu.handling ||
                board.timer.pending() || cpu.x[7] != Board::entry + 40)
                throw Fault("IRQ result mismatch");
            std::cout << "PSXNS | Timer IRQ acknowledged\nPASS  irqs=" << cpu.irqs
                      << "  resume=0x" << std::hex << cpu.x[7] << std::dec
                      << "  ticks=" << board.ticks << "  steps=" << cpu.steps << '\n';
        } else {
            const auto& tx = board.serial;
            if (tx.output != "PSXNS | AArch64 online\n" || count != tx.output.size() ||
                cpu.x[6] != count) throw Fault("guest result mismatch");
            std::cout << tx.output << "PASS  bytes=" << count << "  polls=" << tx.polls
                      << "  steps=" << cpu.steps << '\n';
        }
    } catch (const Fault& error) {
        std::cerr << "pc=0x" << std::hex << cpu.pc << ": " << error.what() << '\n';
        return 1;
    }
}

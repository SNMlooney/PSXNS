// SPDX-License-Identifier: GPL-3.0-only
#include "cpu.hpp"
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    using namespace psxns;
    enum class Demo { serial, timer, mmu, mmu_low };
    Demo mode = Demo::serial;
    bool trace = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--timer" && mode == Demo::serial) mode = Demo::timer;
        else if (arg == "--mmu" && mode == Demo::serial) mode = Demo::mmu;
        else if (arg == "--mmu-low" && mode == Demo::serial) mode = Demo::mmu_low;
        else if (arg == "--trace") trace = true;
        else {
            std::cerr << "usage: psxns [--timer | --mmu | --mmu-low] [--trace]\n";
            return 2;
        }
    }
    std::span<const u8> code = hello;
    if (mode == Demo::timer) code = timer_demo;
    if (mode == Demo::mmu) code = mmu_demo;
    if (mode == Demo::mmu_low) code = mmu_low_demo;
    Board board(code, mode == Demo::mmu_low ? Board::low_entry : Board::entry);
    Cpu cpu(board.start());
    try {
        cpu.run(board, 4096, trace ? &std::cerr : nullptr);
        const auto count = board.read(board.data(), 4);
        if (mode == Demo::mmu || mode == Demo::mmu_low) {
            if (cpu.steps != 45 || cpu.pc != board.start()+0x98 || !cpu.mmu.enabled() ||
                cpu.aborts != 1 || cpu.handling || cpu.x[10] != 42 || cpu.x[6] != 42 ||
                count != 42 || cpu.x[11] != board.start()+0x2000 || cpu.x[12] != 0x9600004f ||
                cpu.x[13] != board.start()+0x90 || cpu.elr != board.start()+0x94)
                throw Fault("MMU result mismatch");
            std::cout << "PSXNS | Read-only write blocked\nPASS  value=" << count
                      << "  aborts=" << cpu.aborts << "  fault=0x" << std::hex << cpu.far
                      << "  resume=0x" << cpu.elr << std::dec << "  steps=" << cpu.steps << '\n';
        } else if (mode == Demo::timer) {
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

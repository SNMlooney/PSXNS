// SPDX-License-Identifier: GPL-3.0-only
#include "cpu.hpp"
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    using namespace psxns;
    if (argc > 2 || (argc == 2 && std::string_view(argv[1]) != "--trace")) {
        std::cerr << "usage: psxns [--trace]\n";
        return 2;
    }
    Cpu cpu;
    Board board(hello);
    try {
        cpu.run(board, 4096, argc == 2 ? &std::cerr : nullptr);
        const auto count = board.read(Board::scratch, 4);
        const auto& tx = board.serial;
        if (tx.output != "PSXNS | AArch64 online\n" || count != tx.output.size() ||
            cpu.x[6] != count) throw Fault("guest result mismatch");
        std::cout << tx.output << "PASS  bytes=" << count << "  polls=" << tx.polls
                  << "  steps=" << cpu.steps << '\n';
    } catch (const Fault& error) {
        std::cerr << "pc=0x" << std::hex << cpu.pc << ": " << error.what() << '\n';
        return 1;
    }
}

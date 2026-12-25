// SPDX-License-Identifier: GPL-3.0-only
#include "cpu.hpp"
#include <iostream>
#include <string_view>
using namespace psxns;

static int passed;
static void check(bool ok, const char* name) {
    if (!ok) throw std::runtime_error(name);
    ++passed;
}
static void fault(const char* message, auto fn) {
    try { fn(); }
    catch (const Fault& e) { check(std::string_view(e.what()) == message, message); return; }
    throw std::runtime_error(message);
}

int main() {
    Board b(hello);
    Cpu c;
    c.run(b);
    check(c.steps == 239 && c.pc == Board::entry + 64, "exact halt");
    check(b.serial.output == "PSXNS | AArch64 online\n", "serial transcript");
    check(b.serial.polls == 45, "retry count");
    check(c.x[6] == 23 && b.read(Board::scratch,4) == 23, "RAM round trip");
    b.write(Board::scratch + 4092,4,0xfedcba98);
    check(b.read(Board::scratch+4095,1) == 0xfe &&
          b.read(Board::scratch+4092,1) == 0x98, "little endian last word");

    fault("invalid write", [&]{ b.write(Board::entry,1,42); });
    fault("execute outside code page", [&]{ b.read(Board::scratch,4,true); });
    fault("unmapped read", [&]{ b.read(~u64{0},1); });
    fault("unaligned access", [&]{ b.read(Board::scratch+1,4); });
    fault("unsupported width", [&]{ b.read(Board::scratch,0); });
    fault("invalid write", [&]{ b.write(Board::scratch+4096,1,0); });
    fault("unmapped read", [&]{ b.read(Board::uart+4,4); });
    fault("TX while busy", [&]{ b.write(Board::uart,1,0); });
    fault("invalid image size", []{ Board empty(std::span<const u8>{}); });
    fault("invalid image size", []{ std::array<u8,4097> large{}; Board image(large); });
    const u8 bad[]{0,0,0,0};
    Board invalid(bad);
    fault("unsupported opcode", [&]{ Cpu{}.run(invalid); });
    Board stuck(hello);
    stuck.serial.stuck = true;
    Cpu spin;
    fault("instruction budget exhausted", [&]{ spin.run(stuck,100); });
    check(spin.steps == 100 && stuck.serial.output.empty(), "bounded poll loop");
    // MOVZ X1,#1,LSL #32 / ADD W1,W1,#1 / MOVZ XZR,#1 / HLT #0
    const u8 narrow[]{0x21,0,0xc0,0xd2, 0x21,4,0,0x11, 0x3f,0,0x80,0xd2, 0,0,0x40,0xd4};
    Board small(narrow);
    Cpu width;
    width.run(small,4);
    check(width.x[1] == 1, "W write clears high half");
    std::cout << passed << " checks passed\n";
}

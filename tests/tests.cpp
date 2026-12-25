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

static void timer_checks() {
    constexpr auto base = Board::timer_base;
    Board b(timer_demo);
    b.write(base,4,10);
    b.advance(9);
    check(b.read(base,4) == 1 && !b.timer.pending(), "before deadline");
    b.advance(1);
    check(b.read(base+4,4) == 1 && b.read(base,4) == 0, "at deadline");
    b.advance(500);
    b.write(base+4,4,0);
    check(b.timer.pending() && b.read(base+8,4) == 510, "sticky pending");
    b.write(base+4,4,1);
    b.advance(1);
    check(!b.timer.pending(), "one-shot ack");
    b.write(base,4,5);
    b.advance(100);
    check(b.timer.pending(), "late observation");
    b.write(base,4,3);
    check(!b.timer.pending() && b.timer.remaining() == 3, "rearm clears old IRQ");
    b.write(base,4,0);
    b.advance(4);
    check(!b.timer.pending(), "zero cancels");
    b.write(base,4,0xffffffff);
    b.advance(0xfffffffe);
    check(b.timer.remaining() == 1 && b.read(base+8,4) == 613, "clock wrap");
    b.advance(1);
    check(b.timer.pending(), "maximum deadline");
    fault("invalid write", [&]{ b.write(base+8,4,1); });
    fault("invalid write", [&]{ b.write(base,1,1); });
    fault("unmapped read", [&]{ b.read(base+4,1); });

    Board demo(timer_demo);
    Cpu c;
    c.run(demo);
    check(c.steps == 20 && demo.ticks == 49, "deterministic wait");
    check(c.irqs == 1 && !c.handling && !demo.timer.pending(), "exactly one delivery");
    check(c.x[7] == Board::entry+40 && c.pc == Board::entry+52, "resume after WFI");
    check(demo.read(Board::scratch,4) == 1 && c.x[6] == 1, "handler result");
    check(c.irq_masked && c.vbar == Board::entry, "guest masks after return");

    // Start at WFI with the interrupt masked. After wake, it must remain
    // pending until unmasked. Reuse the same CPU for a second event.
    Board masked(timer_demo);
    Cpu m;
    m.vbar = Board::entry;
    m.pc = Board::entry + 36;
    m.x[1] = base;
    m.x[4] = Board::scratch;
    masked.timer.arm(3);
    m.run(masked);
    check(masked.timer.pending() && m.irqs == 0, "masked wake");
    m.irq_masked = false;
    m.run(masked);
    check(m.irqs == 1 && !m.irq_masked && m.elr == Board::entry+52, "deferred IRQ");
    masked.timer.arm(1);
    masked.advance(1);
    m.run(masked);
    check(m.irqs == 2 && m.x[5] == 2 && !masked.timer.pending(), "second IRQ");

    // Replace the acknowledgement with ISB. An asserted line must retrigger
    // after ERET and the host instruction limit must still catch this loop.
    auto no_ack = std::to_array(timer_demo);
    std::copy_n(timer_demo+8, 4, no_ack.begin()+0x28c);
    Board storm(no_ack);
    Cpu repeat;
    fault("instruction budget exhausted", [&]{ repeat.run(storm,40); });
    check(repeat.irqs == 5 && storm.timer.pending(), "unacknowledged IRQ retriggers");

    Board invalid(timer_demo);
    Cpu bad;
    bad.pc = Board::entry+36;
    fault("WFI without wake source", [&]{ bad.run(invalid); });
    bad.pc = Board::entry+0x294;
    fault("ERET outside IRQ", [&]{ bad.run(invalid); });
    bad.pc = Board::entry+4;
    bad.x[0] = Board::entry+4;
    fault("unaligned vector base", [&]{ bad.run(invalid); });
    bad.handling = true;
    bad.irq_masked = false;
    invalid.timer.arm(1);
    invalid.advance(1);
    fault("nested IRQ unsupported", [&]{ bad.run(invalid); });
}

int main() {
    timer_checks();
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
    b.write(Board::uart,1,42);
    for (int i = 0; i < 10; ++i) b.read(Board::uart+20,4);
    fault("TX while busy", [&]{ b.write(Board::uart,1,0); });
    b.advance(7);
    check(b.read(Board::uart+20,4) == 0x60, "TX readiness follows time");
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

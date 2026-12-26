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
    fault("ERET outside exception", [&]{ bad.run(invalid); });
    bad.pc = Board::entry+4;
    bad.x[0] = Board::entry+4;
    fault("unaligned vector base", [&]{ bad.run(invalid); });
    bad.handling = true;
    bad.irq_masked = false;
    invalid.timer.arm(1);
    invalid.advance(1);
    fault("nested IRQ unsupported", [&]{ bad.run(invalid); });
}

static void mmu_checks(std::span<const u8> code, u64 start) {
    Board b(code, start);
    const u64 root = start+0x4000, middle = root+4096, leaf = middle+4096;
    const u64 rw = start+4096, ro = start+8192;
    Cpu c(b.start());
    check(c.mmu.translate(b, ro, Access::load) == ro, "MMU initially off");
    c.run(b);
    check(b.descriptor(root+8*(start >> 30)) == (middle|3), "L1 slot selects this GiB");
    check(b.descriptor(root+8*(3-(start >> 30))) == 0, "other L1 slot empty");
    check(c.mmu.enabled() && c.aborts == 1 && !c.handling, "one synchronous abort");
    check(c.steps == 45 && c.pc == start+0x98, "MMU halt");
    check(c.x[10] == 42 && c.x[6] == 42 && b.read(rw,4) == 42, "alias and denied store");
    check(c.far == ro && c.x[11] == ro, "FAR is virtual");
    check(c.esr == 0x9600004f && c.x[12] == c.esr, "store permission syndrome");
    check(c.x[13] == start+0x90 && c.elr == start+0x94, "saved and adjusted ELR");
    check(c.mmu.translate(b, ro+4095, Access::load) == rw+4095, "last byte alias");
    check(c.mmu.translate(b, rw+4, Access::store) == rw+4, "writable page");
    check(c.mmu.translate(b, start+512, Access::fetch) == start+512, "code mapping");

    auto denied = [&](u64 va, Access access, u32 syndrome) {
        try { c.mmu.translate(b,va,access); }
        catch (const Abort& a) {
            check(a.address == va && a.syndrome == syndrome, "abort details");
            return;
        }
        throw std::runtime_error("expected guest fault");
    };
    denied(ro,Access::store,0x9600004f);
    denied(start,Access::store,0x9600004f);
    denied(rw,Access::fetch,0x8600000f);
    denied(ro,Access::fetch,0x8600000f);
    denied(0,Access::load,0x96000005);
    denied(start == Board::entry ? Board::low_entry : Board::entry,Access::fetch,0x86000005);
    denied(start+(u64{1}<<32),Access::load,0x96000005);
    denied(start+0x200000,Access::store,0x96000046);
    denied(start+0x3000,Access::fetch,0x86000007);
    denied(u64{1}<<39,Access::load,0x96000000);
    b.write(leaf+16,4,u32(rw)|3);
    denied(ro,Access::load,0x9600000b);
    b.write(leaf+16,4,u32(rw)|1);
    denied(ro,Access::load,0x96000007);
    b.write(leaf+16,4,u32(rw)|0x443);
    fault("unsupported page attributes", [&]{ c.mmu.translate(b,ro,Access::load); });
    b.write(middle,4,1);
    fault("block descriptors unsupported", [&]{ c.mmu.translate(b,rw,Access::load); });
    b.write(middle,4,u32(leaf)|3);
    b.write(middle+4,4,1);
    fault("unsupported table attributes", [&]{ c.mmu.translate(b,rw,Access::load); });
    fault("invalid table address", [&]{ b.descriptor(root+4); });
    fault("invalid table address", [&]{ b.descriptor(leaf+4096); });
    fault("invalid table address", [&]{ b.descriptor(Board::uart); });
    fault("unsupported TTBR0_EL1", [&]{ c.mmu.set_root(root+8); });
    fault("unsupported SCTLR_EL1", [&]{ c.mmu.set_control(2); });
    c.mmu.set_tcr(0);
    fault("unsupported translation regime", [&]{ c.mmu.translate(b,0,Access::load); });
    c.mmu.set_control(Mmu::control-1);
    check(c.mmu.translate(b,rw,Access::fetch) == rw, "disabled translation");

    // Stop just after the vector is entered. A second fault must preserve
    // the original state instead of recursively re-entering the handler.
    Board bad(code,start);
    Cpu second(start);
    second.irq_masked = false;
    fault("instruction budget exhausted", [&]{ second.run(bad,37); });
    check(second.handling && second.irq_masked && second.pc == start+0x200,
          "exception entry masks IRQ");
    bad.write(leaf,4,0);
    fault("nested synchronous abort unsupported", [&]{ second.run(bad); });
    check(second.elr == start+0x90 && second.far == ro, "nested fault preserves ELR/FAR");
    bad.write(leaf,4,u32(start)|0x483);
    second.run(bad);
    check(!second.handling && !second.irq_masked, "return restores original mask");

    // Resume a CPU at an execute-never address, without fetching a RAM opcode.
    second.pc = rw;
    fault("instruction budget exhausted", [&]{ second.run(bad,1); });
    check(second.pc == start+0x200 && second.elr == rw && second.esr == 0x8600000f,
          "instruction abort enters vector");
}

int main() {
    mmu_checks(mmu_demo, Board::entry);
    mmu_checks(mmu_low_demo, Board::low_entry);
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

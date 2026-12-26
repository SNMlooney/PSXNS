// SPDX-License-Identifier: GPL-3.0-only
#include "cpu.hpp"
#include <iomanip>

namespace psxns {
// Sign extend an unsigned bit field into a wrapping 64-bit offset.
static u64 extend(u64 field, unsigned bits) {
    const u64 sign = u64{1} << (bits - 1);
    return (field ^ sign) - sign;
}

void Cpu::run(Board& board, unsigned budget, std::ostream* trace) {
    for (unsigned i = 0; i < budget; ++i) {
        // Sample the IRQ line before fetching the next instruction.
        if (board.timer.pending() && !irq_masked) {
            if (handling) throw Fault("nested IRQ unsupported");
            saved_mask = irq_masked;
            irq_masked = handling = true;
            elr = pc;
            pc = vbar + 0x280;
            ++irqs;
        }
        try {
            const u64 physical = mmu.translate(board, pc, Access::fetch);
            const u32 ins = board.read(physical, 4, true);
            if (trace) *trace << std::hex << pc << "  " << std::setw(8)
                              << std::setfill('0') << ins << std::dec << '\n';
            ++steps;
            const bool halted = execute(board, ins);
            board.advance(1);
            if (halted) return;
        } catch (const Abort& fault) {
            if (handling) throw Fault("nested synchronous abort unsupported");
            saved_mask = irq_masked;
            irq_masked = handling = true;
            elr = pc;
            far = fault.address;
            esr = fault.syndrome;
            pc = vbar + 0x200;
            ++aborts;
            board.advance(1);
        }
    }
    throw Fault("instruction budget exhausted");
}

bool Cpu::execute(Board& b, u32 ins) {
    const unsigned d = ins & 31, n = (ins >> 5) & 31;
    const bool wide = ins >> 31;
    const u64 mask = wide ? ~u64{0} : 0xffffffff;
    const auto reg = [&](unsigned index) -> u64 { return index == 31 ? 0 : x[index]; };
    const auto put = [&](u64 value) { if (d != 31) x[d] = value; };
    const u32 imm12 = (ins >> 10) & 4095;
    const u32 op = ins & 0xffc00000;
    u64 next = pc + 4;

    if (ins == 0xd4400000) return true; // HLT #0 is our stop marker.
    if ((ins & 0xffffffe0) == 0xd518c000) { // MSR VBAR_EL1, Xt
        if (reg(d) & 0x7ff) throw Fault("unaligned vector base");
        vbar = reg(d);
    } else if ((ins & 0xffffffe0) == 0xd5384020) { // MRS Xt, ELR_EL1
        put(elr);
    } else if ((ins & 0xffffffe0) == 0xd5184020) { // MSR ELR_EL1, Xt
        elr = reg(d);
    } else if ((ins & 0xffffffe0) == 0xd5386000) { // MRS Xt, FAR_EL1
        put(far);
    } else if ((ins & 0xffffffe0) == 0xd5385200) { // MRS Xt, ESR_EL1
        put(esr);
    } else if ((ins & 0xffffffe0) == 0xd5182000) {
        mmu.set_root(reg(d));
    } else if ((ins & 0xffffffe0) == 0xd5182040) {
        mmu.set_tcr(reg(d));
    } else if ((ins & 0xffffffe0) == 0xd518a200) {
        mmu.set_mair(reg(d));
    } else if ((ins & 0xffffffe0) == 0xd5181000) {
        mmu.set_control(reg(d));
    } else if (ins == 0xd5033f9f) { // DSB SY, stores already visible
    } else if (ins == 0xd5033fdf) { // ISB, no pipeline in this interpreter
    } else if (ins == 0xd50342ff || ins == 0xd50342df) { // DAIFClr/Set #2
        irq_masked = ins == 0xd50342df;
    } else if (ins == 0xd503207f) { // WFI
        if (!b.timer.pending()) {
            if (!b.timer.remaining()) throw Fault("WFI without wake source");
            // The normal instruction tick accounts for the final cycle.
            b.advance(b.timer.remaining() - 1);
        }
    } else if (ins == 0xd69f03e0) { // ERET in the single-level exception model
        if (!handling) throw Fault("ERET outside exception");
        handling = false;
        irq_masked = saved_mask;
        next = elr;
    } else if ((ins & 0x5f800000) == 0x52800000) { // MOVZ / MOVK
        const unsigned shift = ((ins >> 21) & 3) * 16;
        if (!wide && shift >= 32) throw Fault("invalid move shift");
        const u64 imm = (ins >> 5) & 0xffff;
        const u64 keep = (ins & (1u << 29)) ? reg(d) & ~(u64{0xffff} << shift) : 0;
        put((keep | (imm << shift)) & mask);
    } else if ((ins & 0x9f000000) == 0x10000000) { // ADR
        const u32 offset = (((ins >> 5) & 0x7ffff) << 2) | ((ins >> 29) & 3);
        put(pc + extend(offset, 21));
    } else if ((ins & 0x7f800000) == 0x11000000) { // ADD immediate
        if (n == 31 || d == 31) throw Fault("SP unsupported");
        put((reg(n) + (u64(imm12) << ((ins & (1u << 22)) ? 12 : 0))) & mask);
    } else if (op == 0x39400000 || op == 0x39000000 ||
               op == 0xb9400000 || op == 0xb9000000) { // LDR[B] / STR[B]
        if (n == 31) throw Fault("SP unsupported");
        const unsigned width = wide ? 4 : 1;
        const u64 addr = reg(n) + imm12 * width;
        if (ins & (1u << 22)) put(b.read(mmu.translate(b, addr, Access::load), width));
        else b.write(mmu.translate(b, addr, Access::store), width, u32(reg(d)));
    } else if ((ins & 0xfc000000) == 0x14000000) { // B
        next = pc + 4 * extend(ins & 0x3ffffff, 26);
    } else if ((ins & 0x7f000000) == 0x34000000) { // CBZ
        if (!(reg(d) & mask)) next = pc + 4 * extend((ins >> 5) & 0x7ffff, 19);
    } else if ((ins & 0x7f000000) == 0x36000000) { // TBZ
        const unsigned bit = ((ins >> 19) & 31) + (wide ? 32 : 0);
        if (!(reg(d) & (u64{1} << bit))) next = pc + 4 * extend((ins >> 5) & 0x3fff, 14);
    } else throw Fault("unsupported opcode");
    pc = next;
    return false;
}
}

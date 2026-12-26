// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "board.hpp"

namespace psxns {
enum class Access { fetch, load, store };

// A guest-visible exception, distinct from unsupported simulator operations.
struct Abort {
    u64 address;
    u32 syndrome;
};

class Mmu {
    u64 root = 0, tcr = 0, mair = 0;
    bool active = false;
public:
    static constexpr u64 config = 0x80990019, control = 0x30d00801;
    bool enabled() const { return active; }
    void set_root(u64 value) {
        if ((value & 4095) || value > 0xffffffff) throw Fault("unsupported TTBR0_EL1");
        root = value;
    }
    void set_tcr(u64 value) { tcr = value; }
    void set_mair(u64 value) { mair = value; }
    void set_control(u64 value) {
        if ((value & ~u64{1}) != (control & ~u64{1}))
            throw Fault("unsupported SCTLR_EL1");
        active = value & 1;
    }

    // EL1, TTBR0, 39-bit input, 32-bit physical addresses, 4 KiB pages.
    u64 translate(const Board& board, u64 va, Access access) const {
        if (!active) return va;
        if (tcr != config || mair != 0xff) throw Fault("unsupported translation regime");
        const auto abort = [&](unsigned status) -> Abort {
            const u32 kind = access == Access::fetch ? 0x86000000 : 0x96000000;
            return {va, kind | (access == Access::store ? 0x40u : 0u) | status};
        };
        if (va >> 39) throw abort(0); // Out of the supported TTBR0 range.
        u64 table = root;
        for (unsigned level = 1; level <= 3; ++level) {
            const unsigned shift = 12 + (3-level)*9;
            const u64 index = (va >> shift) & 511;
            const u64 desc = board.descriptor(table + index*8);
            if (!(desc & 1)) throw abort(4 + level);
            if (!(desc & 2)) {
                if (level == 3) throw abort(7);
                throw Fault("block descriptors unsupported");
            }
            constexpr u64 base_mask = 0xfffff000;
            if (level < 3) {
                if (desc & ~(base_mask | 3)) throw Fault("unsupported table attributes");
                table = desc & base_mask;
                continue;
            }
            constexpr u64 pxn = u64{1} << 53;
            constexpr u64 af = 1 << 10, ro = 1 << 7;
            if (desc & ~(base_mask | pxn | af | ro | 3))
                throw Fault("unsupported page attributes");
            if (!(desc & af)) throw abort(0x0b);
            if ((access == Access::store && (desc & ro)) ||
                (access == Access::fetch && (desc & pxn))) throw abort(0x0f);
            return (desc & base_mask) | (va & 4095);
        }
        throw Fault("incomplete translation");
    }
};
}

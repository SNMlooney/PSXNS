// SPDX-License-Identifier: GPL-3.0-only
// EL1h, 4 KiB granule. Table memory starts zeroed on this test board.
.text
.global _start
_start:
    movz x0, #(IMAGE_BASE >> 16), lsl #16
    msr vbar_el1, x0
    add x1, x0, #4, lsl #12      // L1
    add x2, x0, #5, lsl #12      // L2
    add x3, x0, #6, lsl #12      // L3
    add x4, x0, #1, lsl #12      // writable scratch
    add x5, x0, #2, lsl #12      // read-only alias

    add x8, x2, #3
    str w8, [x1, #((IMAGE_BASE >> 30) * 8)]  // L1 slot for this GiB
    add x8, x3, #3
    str w8, [x2]                 // L2[0] -> L3
    add x8, x0, #0x483
    str w8, [x3]                 // code, read-only
    add x8, x4, #0x403
    str w8, [x3, #8]             // writable
    add x8, x4, #0x483
    str w8, [x3, #16]            // read-only, same physical page
    movz w8, #0x20, lsl #16      // PXN at descriptor bit 53
    str w8, [x3, #12]
    str w8, [x3, #20]
    dsb sy
    movz x8, #0xff
    msr mair_el1, x8
    msr ttbr0_el1, x1
    movz x8, #0x19
    movk x8, #0x8099, lsl #16
    msr tcr_el1, x8
    isb
    movz x8, #0x0801
    movk x8, #0x30d0, lsl #16
    msr sctlr_el1, x8
    isb

    movz w9, #42
    str w9, [x4]
    ldr w10, [x5]                // alias sees the first write
    movz w9, #99
blocked:
    str w9, [x5]                 // must fault without modifying memory
resume:
    ldr w6, [x4]
    hlt #0

.org 0x200
sync:
    mrs x11, far_el1
    mrs x12, esr_el1
    mrs x13, elr_el1
    add x14, x13, #4             // skip exactly this store in the demo
    msr elr_el1, x14
    eret

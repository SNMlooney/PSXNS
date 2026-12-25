// SPDX-License-Identifier: GPL-3.0-only
// Original EL1h demo. The timer is a PSXNS test device.
.text
.global _start
_start:
    movz x0, #0x8000, lsl #16
    msr vbar_el1, x0
    isb
    add x4, x0, #1, lsl #12     // scratch page
    movz x1, #0x1000
    movk x1, #0x7000, lsl #16   // timer base
    movz w2, #32
    str w2, [x1]                // one-shot countdown
    msr daifclr, #2             // enable IRQ
    wfi
resume:
    msr daifset, #2
    str w5, [x4]                // report handler count after return
    ldr w6, [x4]
    hlt #0

.org 0x280                      // IRQ taken at current EL using SP_EL1
irq:
    mrs x7, elr_el1
    ldr w3, [x1, #4]            // pending?
    cbz w3, unexpected
    str w3, [x1, #4]            // write 1 to acknowledge
    add w5, w5, #1
    eret
unexpected:
    hlt #0

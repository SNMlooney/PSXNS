// SPDX-License-Identifier: GPL-3.0-only
// Original bare-metal A64 test. No OS, firmware or runtime required.
.text
.global _start
_start:
    movz x0, #0x6000
    movk x0, #0x7000, lsl #16   // Serial data register
    adr x1, message
    movz x4, #0x8000, lsl #16
    add x4, x4, #1, lsl #12     // Scratch page
    movz w5, #0
next:
    ldrb w2, [x1]
    cbz w2, done
poll:
    ldr w3, [x0, #20]           // Line status
    tbz w3, #5, poll
    strb w2, [x0]
    add x1, x1, #1
    add w5, w5, #1
    b next
done:
    str w5, [x4]
    ldr w6, [x4]
    hlt #0                       // Host test terminator
message:
    .asciz "PSXNS | AArch64 online\n"

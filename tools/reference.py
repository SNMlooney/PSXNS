# SPDX-License-Identifier: GPL-3.0-only
"""Optional independent guest check. Run make verify first. Tested on Unicorn 2.1.4."""
from pathlib import Path
import re

from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm64_const import (
    UC_ARM64_REG_ELR_EL1, UC_ARM64_REG_PC, UC_ARM64_REG_PSTATE,
    UC_ARM64_REG_VBAR_EL1, UC_ARM64_REG_X6, UC_ARM64_REG_X7,
)

ENTRY = 0x80000000
STOP = 0xd4400000


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def guest(name):
    source = Path(f"guest/{name}.inc").read_text()
    image = bytes(int(h, 16) for h in re.findall(r"0x([0-9a-f]{2})", source))
    cpu = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    cpu.mem_map(ENTRY, 8192)
    cpu.mem_write(ENTRY, image)
    trace = []

    def step(engine, address, size, _):
        op = int.from_bytes(engine.mem_read(address, size), "little")
        trace.append((address, op))
        if op == STOP:
            engine.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, step)
    return cpu, trace


def compare(cpu, trace, path, count):
    expected = [tuple(int(w, 16) for w in line.split())
                for line in Path(path).read_text().splitlines()]
    require(trace == expected and trace[-1][1] == STOP, f"trace mismatch in {path}")
    require(cpu.reg_read(UC_ARM64_REG_X6) == count, "wrong X6")
    require(int.from_bytes(cpu.mem_read(ENTRY+4096, 4), "little") == count, "wrong RAM")
    print(f"{path} matched {len(trace)} instructions, I/O and guest result")


def serial():
    cpu, trace = guest("hello")
    output = bytearray()
    polls = 0

    def status(_, offset, size, data):
        nonlocal polls
        require((offset, size) == (20, 4), "bad status read")
        polls += 1
        return 0x60 if polls % 2 else 0

    def send(_, offset, size, value, data):
        require((offset, size) == (0, 1), "bad TX write")
        output.append(value)

    cpu.mmio_map(0x70006000, 4096, status, None, send, None)
    cpu.emu_start(ENTRY, ENTRY+4096, count=4096)
    require(output == b"PSXNS | AArch64 online\n" and polls == 45, "serial mismatch")
    compare(cpu, trace, "build/trace", len(output))


def timer():
    cpu, trace = guest("timer")
    io = []

    def status(_, offset, size, data):
        require((offset, size) == (4, 4), "bad timer status read")
        io.append("pending")
        return 1

    def write(_, offset, size, value, data):
        require(size == 4, "bad timer store size")
        io.append((offset, value))

    cpu.mmio_map(0x70001000, 4096, status, None, write, None)
    cpu.reg_write(UC_ARM64_REG_PSTATE, 0x3c5)  # EL1h with DAIF masked
    cpu.emu_start(ENTRY, ENTRY+40, count=10)
    resume = cpu.reg_read(UC_ARM64_REG_PC)
    base = cpu.reg_read(UC_ARM64_REG_VBAR_EL1)
    state = cpu.reg_read(UC_ARM64_REG_PSTATE)
    require(resume == ENTRY+40 and base == ENTRY and not state & 128, "bad IRQ setup")

    # Inject the expected interrupt at the boundary after WFI. This exercises
    # actual guest ERET behavior in Unicorn, without modeling a second clock.
    cpu.reg_write(UC_ARM64_REG_ELR_EL1, resume)
    cpu.cpr_write(3, 0, 4, 0, 0, state)  # SPSR_EL1
    cpu.reg_write(UC_ARM64_REG_PSTATE, state | 0x3c0)
    cpu.emu_start(base+0x280, base+4096, count=64)
    require(io == [(0, 32), "pending", (4, 1)], "timer I/O mismatch")
    require(cpu.reg_read(UC_ARM64_REG_X7) == resume, "wrong return address")
    compare(cpu, trace, "build/timer.trace", 1)


if __name__ == "__main__":
    serial()
    timer()

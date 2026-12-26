# SPDX-License-Identifier: GPL-3.0-only
"""Compare MMU traces against a bare Cortex-A57 in QEMU system emulation."""
import os
from pathlib import Path
import re
import selectors
import subprocess
from tempfile import TemporaryDirectory
import time

QEMU = os.environ.get("QEMU", "qemu-system-aarch64")


def capture(image, base, end_pc):
    # A flat machine avoids the virt board's device tree at 0x40000000.
    # Leave space for the last table page after the program.
    command = [
        QEMU, "-machine", "none", "-cpu", "cortex-a57,has_el3=off,has_el2=off",
        "-m", f"{(base >> 20) + 1}M", "-nodefaults", "-display", "none",
        "-serial", "none", "-monitor", "none", "-accel", "tcg,one-insn-per-tb=on",
        "-device", f"loader,file={image},force-raw=on,addr={base:#x},cpu-num=0",
        "-d", "cpu",
    ]
    # HLT #0 is a PSXNS convention. Stop comparing at the register snapshot
    # immediately before HLT, regardless of how QEMU handles that opcode.
    marker = f"PC={end_pc:016x}".encode()
    log = bytearray()
    deadline = time.monotonic() + 10
    with subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                          stderr=subprocess.PIPE) as proc, selectors.DefaultSelector() as sel:
        try:
            sel.register(proc.stderr, selectors.EVENT_READ)
            while len(log) < 256 * 1024:
                remaining = deadline - time.monotonic()
                if remaining <= 0 or not sel.select(remaining):
                    break
                chunk = os.read(proc.stderr.fileno(), 16384)
                if not chunk:
                    break
                log.extend(chunk)
                position = log.find(marker)
                if position >= 0:
                    end = log.find(b"PSTATE=", position)
                    if end >= 0:
                        return log[:end].decode("ascii", errors="replace")
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
    raise RuntimeError(f"QEMU did not reach {end_pc:#x}. Last output: "
                       + log[-800:].decode(errors="replace"))


def check(name, base):
    source = Path(f"guest/{name}.inc").read_text()
    image = bytes(int(h, 16) for h in re.findall(r"0x([0-9a-f]{2})", source))
    trace = Path(f"build/{name}.trace").read_text().splitlines()
    expected = [int(line.split()[0], 16) for line in trace]
    with TemporaryDirectory() as temp:
        path = Path(temp) / "guest.bin"
        path.write_bytes(image)
        log = capture(path, base, base+0x98)

    pcs = [int(v, 16) for v in re.findall(r"\bPC=([0-9a-fA-F]+)", log)]
    if pcs != expected or len(pcs) != 45:
        raise RuntimeError(f"{name}: QEMU program counter sequence differs from PSXNS")
    final = log.rsplit("PC=", 1)[1]
    values = {int(reg): int(value, 16) for reg, value in
              re.findall(r"\bX(\d+)=([0-9a-fA-F]+)", final)}
    # X11-X13 come from the guest's own FAR_EL1, ESR_EL1 and ELR_EL1 reads.
    for reg, value in {6: 42, 10: 42, 11: base+8192, 12: 0x9600004f,
                       13: base+0x90, 14: base+0x94}.items():
        if values.get(reg) != value:
            raise RuntimeError(f"{name}: expected X{reg}={value:#x}, got {values.get(reg)}")
    print(f"{name}: QEMU matched 45 PCs, value 42, FAR={values[11]:#x}, "
          f"ESR={values[12]:#x}, ELR={values[13]:#x}, resume={values[14]:#x}")


if __name__ == "__main__":
    check("mmu", 0x80000000)
    check("mmu_low", 0x40000000)

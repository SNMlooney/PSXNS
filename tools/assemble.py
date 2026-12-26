# SPDX-License-Identifier: GPL-3.0-only
"""Regenerate the embedded guests with Zig 0.14.1. Run from project root."""
import os
from pathlib import Path
import subprocess

zig = os.getenv("ZIG", "zig")
Path("build").mkdir(exist_ok=True)
for name, source, flags in [
    ("hello", "hello", []),
    ("timer", "timer", []),
    ("mmu", "mmu", ["-DIMAGE_BASE=0x80000000"]),
    ("mmu_low", "mmu", ["-DIMAGE_BASE=0x40000000"]),
]:
    subprocess.run([zig, "cc", "-target", "aarch64-freestanding", *flags, "-c",
                    f"guest/{source}.S", "-o", f"build/{name}.o"], check=True)
    subprocess.run([zig, "objcopy", "-j", ".text", "-O", "binary",
                    f"build/{name}.o", f"build/{name}.bin"], check=True)
    data = Path(f"build/{name}.bin").read_bytes()
    lines = [f"// Generated from guest/{source}.S by tools/assemble.py"]
    for i in range(0, len(data), 8):
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i+8]) + ",")
    Path(f"guest/{name}.inc").write_text("\n".join(lines) + "\n")

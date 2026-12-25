# SPDX-License-Identifier: GPL-3.0-only
"""Regenerate the embedded guest with Zig 0.14.1. Run from project root."""
import os
from pathlib import Path
import subprocess

zig = os.getenv("ZIG", "zig")
Path("build").mkdir(exist_ok=True)
subprocess.run([zig, "cc", "-target", "aarch64-freestanding", "-c",
                "guest/hello.S", "-o", "build/hello.o"], check=True)
subprocess.run([zig, "objcopy", "-j", ".text", "-O", "binary",
                "build/hello.o", "build/hello.bin"], check=True)
data = Path("build/hello.bin").read_bytes()
lines = ["// Generated from guest/hello.S by tools/assemble.py"]
for i in range(0, len(data), 8):
    lines.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i+8]) + ",")
Path("guest/hello.inc").write_text("\n".join(lines) + "\n")

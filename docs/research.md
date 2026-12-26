# Can the original PS4 host Horizon OS?

**Status — unresolved.** A PS4 host, an Arm CPU emulator and an accurate model of the guest hardware are separate problems. Success on a development PC only addresses part of the second and third problems.

## Findings and decisions

| Question | Evidence | Decision |
| --- | --- | --- |
| Is there a ready-made OS image for this host? | [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) describes replacements for specific components. [libnx](https://github.com/switchbrew/libnx) provides AArch64 user-space interfaces. Neither provides an x86-64 PS4 OS image. | Keep OS boot as an open research goal. Running an app against substitute services would answer a different question. |
| Has anyone modeled the machine? | [xspe design notes](https://github.com/scarletnx/xspe/blob/main/docs/design.md) report execution of the Horizon kernel in a Tegra model. This is a maintainer claim. We did not reproduce it or verify a usable desktop or PS4 host. | Evaluate documented hardware coverage and testability before committing to a production backend. |
| Can a generic Arm emulator do it? | [QEMU TCG](https://www.qemu.org/docs/master/system/arm/emulation.html) supports Armv8. The [virt board](https://www.qemu.org/docs/master/system/arm/virt.html) intentionally models generic hardware. | Use existing engines to cross-check instructions. Generic CPU support leaves board devices, boot state and timing unresolved. |
| Will Linux work on the target? | [Linux psX](https://github.com/meerzulee/linux-psx/blob/master/docs/BOOTING.md) has hardware-specific prerequisites. Its [test records](https://github.com/meerzulee/linux-psx/releases) include a Slim with Baikal B1. | Do not extrapolate from Slim results. Record the original unit's CUH model family before selecting host tests. A serial number is unnecessary. |

## Milestone 0.1 design

The small C++ interpreter makes the first device test inspectable and dependency-free. It implements only the forms used here of MOVZ, MOVK, ADR, ADD immediate, LDR/STR byte and word, CBZ, TBZ and B. Register 31 is supported as the zero register. Stack-pointer forms fault. HLT #0 is a test convention. Unknown instructions stop execution. See [A64 instruction encodings](https://www.scs.stanford.edu/~zyedidia/arm64/).

| Address | Contract |
| --- | --- |
| 0x80000000 | 4 KiB synthetic read/execute page, also the entry point |
| 0x80001000 | 4 KiB little-endian synthetic scratch RAM, execute disabled |
| 0x70006000 | Serial transmit, byte write |
| 0x70006014 | Line status, aligned word read. Bit 5 indicates ready |

The [Linux Tegra210 device tree](https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/da4a6f99fd04a91f5e27b829668a726df8bbf376/arch/arm64/boot/dts/nvidia/tegra210.dtsi) documents the UART base and four-byte register stride. The status register follows [8250 conventions](https://github.com/torvalds/linux/blob/master/include/uapi/linux/serial_reg.h). In 0.1 the transmitter started ready, then stayed busy for one status read per byte. In 0.2 it uses a virtual clock. That timing is invented for the test. Only two UART registers exist. All addresses are guest addresses. No physical device is accessed.

## Validation of 0.1

The initial run used GCC 14.2 on x86-64 Linux. All 19 checks passed. AddressSanitizer and UndefinedBehaviorSanitizer passed with leak detection disabled because the test environment prevented LeakSanitizer from running. No console test has been performed.

An independent development check ran the same bytes in [Unicorn](https://www.unicorn-engine.org/) 2.1.4, starting at 0x80000000 with zeroed registers and 8 KiB of mapped memory. The reference device alternated 0x60 and zero on status reads and recorded byte writes. A code hook stopped before executing HLT. All 239 address/opcode pairs including HLT matched, as did the transcript, 45 polls, register X6 and the scratch word. This checks one execution path. The reference engine is not shipped. The local verification target compares a saved trace digest and does not invoke Unicorn.

The checked-in guest bytes avoid a cross-compiler dependency for ordinary builds. To verify them with Python 3 and Zig 0.14.1, run from the repository root on an unmodified checkout.

```sh
python3 tools/assemble.py
git diff --exit-code -- guest/hello.inc guest/timer.inc guest/mmu.inc guest/mmu_low.inc
make verify
```

The generator extracts a self-contained .text section. Keep all labels local and avoid external relocations. Changes to the guest require reviewing both the expected result and trace before updating fixtures.

## Milestone 0.2 results

[Timer and interrupt delivery](timer.md) passed the second guest test. The updated suite passes 46 checks, including masked, late and repeated events. Both traces match the optional Unicorn comparison with scripted I/O and an injected IRQ. The UART trace is unchanged. AddressSanitizer and UndefinedBehaviorSanitizer passed with the same leak detection limitation.

## Milestone 0.3 results

[Virtual memory and synchronous exceptions](mmu.md) passed the third guest test. The suite now has 83 checks. All three guest traces match the optional CPU comparison under the conditions described for each experiment. The higher-address test was unresolved in this version. AddressSanitizer and UndefinedBehaviorSanitizer passed with leak detection disabled.

## Milestone 0.4 results

[Two-address validation](mmu.md) resolves the reference CPU setup problem. The C++ suite runs 128 checks. Unicorn matches all four instruction sequences. QEMU system emulation independently handles the two memory faults and returns to the expected addresses. The 0.3 lower-address trace digest is unchanged.

## Next experiments

1. **Expand exception coverage.** Compare a blocked instruction fetch and an unmapped data load against QEMU, then check how a pending timer behaves across exception return.
2. **Host feasibility.** Benchmark the same test corpus on a PC and an already available compatible Linux host. Record CPU features, memory use and throughput. A single serial loop cannot predict OS performance.
3. **Reassess feasibility.** Multiprocessor startup, full address translation, storage, display, GPU, system controllers and the required initial machine state remain unresolved. There is no OS boot estimate.

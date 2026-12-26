# 0.4 · Why the second write fails

Run `make verify` and then `./build/psxns --mmu --trace`. The [guest](../guest/mmu.S) constructs three levels of page tables in RAM, installs its own synchronous exception handler and switches on address translation. The [C++ interpreter](../src/cpu.cpp) fetches instructions and accesses data through the same [page walker](../src/mmu.hpp).

The default layout uses `0x80000000`. Pass `--mmu-low` instead of `--mmu` for the original layout at `0x40000000`. Both images come from one assembly file. The entry address sets the base register and selects the level 1 table slot. Slot 2 is used for the high address and slot 1 for the low address.

## One physical page, two permissions

| Virtual page | Physical page | Access in this demo |
| --- | --- | --- |
| `0x80000000` | `0x80000000` | Read and execute, including the handler |
| `0x80001000` | `0x80001000` | Read and write |
| `0x80002000` | `0x80001000` | Read only |

The guest writes 42 through the writable address. A load through the read-only address sees 42, proving the two mappings share storage. A store of 99 through that second address must fail before the bus sees a write.

| Trace address | What to look for |
| --- | --- |
| `80000090` | The blocked store. ELR_EL1 saves this instruction's address. |
| `80000200` | The synchronous handler reads FAR_EL1. It contains the virtual address `0x80002000`. |
| `80000204` | ESR_EL1 reports `0x9600004f`, a same-level data abort on a write with a level 3 permission fault. |
| `80000208` through `80000214` | The handler advances ELR_EL1 by four bytes and executes ERET. Skipping an instruction is specific to this test. |
| `80000094` | A load through the writable page confirms 42 survived. |

## Supported subset

The simulation accepts one EL1 configuration with 39 input address bits, 32 physical address bits, TTBR0 and 4 KiB pages. Three 9-bit indices select 64-bit descriptors in zero-initialized table RAM at `0x80004000` through `0x80006fff`. The lower 12 bits select the byte within the page. The walker checks the access flag, read-only bit and privileged execute-never bit. It reads descriptors directly from physical table memory on every access.

Missing mappings, missing access flags and denied accesses enter the guest exception vector. Unsupported table attributes, block mappings, invalid physical backing, nested exceptions and unsupported register settings stop the simulator. The interpreter saves the IRQ mask only. It has no full processor status model, EL0, TLB, cache, multiprocessor ordering, or general-purpose memory management. This experiment requires no firmware.

## What changed in the reference CPU

The 0.3 high-address test stopped at instruction fetch `0x8000007c` when translation turned on. In Unicorn 2.1.4, executing A64 instructions alone did not ensure that EL1 used the AArch64 translation regime. Setting the simulated CPU's SCR_EL3.RW bit before running the guest resolved the failure in our test. The lower-address test passed either way, so it could not detect this configuration problem alone. No physical CPU settings change.

## Optional verification

Both commands below run the normal checks first. Only the optional comparisons require Python 3. The two backends are installed separately.

### QEMU system emulation

With `qemu-system-aarch64` on PATH, run `make verify-qemu`. Use `make verify-qemu QEMU=/path/to/qemu-system-aarch64` to select a binary. Tested on Linux with QEMU 10.0.13. The [comparison](../tools/qemu_check.py) parses QEMU's CPU log, so changes in log formatting may require adjustments.

A single Cortex-A57 runs at EL1 on a flat machine. This avoids a device tree overlapping the low address. Each test loads the same image as PSXNS into zero-initialized memory. QEMU generates the exception, sets the fault registers, enters the guest vector and executes ERET without the script injecting an exception. The script compares 45 program counters and six registers, including the guest's own readings of FAR, ESR and ELR. Comparison ends at the register snapshot before HLT, which PSXNS treats as its stop marker.

| Layout | FAR_EL1 | ESR_EL1 | ELR_EL1 on entry | Return PC | Value |
| --- | --- | --- | --- | --- | --- |
| High | `0x80002000` | `0x9600004f` | `0x80000090` | `0x80000094` | 42 |
| Low | `0x40002000` | `0x9600004f` | `0x40000090` | `0x40000094` | 42 |

### Unicorn

Follow [the Python environment setup](timer.md#optional-independent-check), then run `make verify-unicorn PYTHON=.venv/bin/python`. The [Unicorn comparison](../tools/reference.py) checks addresses and opcodes for all four runs. Unicorn reports the data abort to a hook. The script supplies the saved state and fault registers to let the handler run. Use the QEMU check for separate validation of exception entry.

Both engines are software models and share QEMU ancestry. These checks exercise the demo and do not establish compatibility with a physical console or a complete operating system.

## Architecture references

- [Arm memory management and table indexing](https://developer.arm.com/-/media/Arm%20Developer%20Community/PDF/Learn%20the%20Architecture/LearnTheArchitecture-MemoryManagement-101811_0100_00_en.pdf)
- [Arm exception vectors and return](https://developer.arm.com/-/media/Arm%20Developer%20Community/PDF/Learn%20the%20Architecture/Exception%20model.pdf)
- [Arm ESR_EL1 register](https://support.arm.com/documentation/ddi0601/2026-06/AArch64-Registers/ESR-EL1--Exception-Syndrome-Register--EL1-)
- [Unicorn 2.1.4 execution width selection](https://github.com/unicorn-engine/unicorn/blob/2.1.4/qemu/target/arm/cpu.h#L2030)
- [Unicorn 2.1.4 translation parameter selection](https://github.com/unicorn-engine/unicorn/blob/2.1.4/qemu/target/arm/helper.c#L9978)

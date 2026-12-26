# 0.3 · Why the second write fails

Run `make verify` and then `./build/psxns --mmu --trace`. The [guest](../guest/mmu.S) constructs three levels of page tables in RAM, installs its own synchronous exception handler and switches on address translation. The [C++ interpreter](../src/cpu.cpp) fetches instructions and accesses data through the same [page walker](../src/mmu.hpp).

## One physical page, two permissions

| Virtual page | Physical page | Access in this demo |
| --- | --- | --- |
| `0x40000000` | `0x40000000` | Read and execute, including the handler |
| `0x40001000` | `0x40001000` | Read and write |
| `0x40002000` | `0x40001000` | Read only |

The guest writes 42 through the writable address. A load through the read-only address sees 42, proving the two mappings share storage. A store of 99 through that second address must fail before the bus sees a write.

| Trace address | What to look for |
| --- | --- |
| `40000090` | The blocked store. ELR_EL1 saves this instruction's address. |
| `40000200` | The synchronous handler reads FAR_EL1. It contains the virtual address `0x40002000`. |
| `40000204` | ESR_EL1 reports `0x9600004f`, a same-level data abort on a write with a level 3 permission fault. |
| `40000208` through `40000214` | The handler advances ELR_EL1 by four bytes and executes ERET. Skipping an instruction is specific to this test. |
| `40000094` | A load through the writable page confirms 42 survived. |

## Supported subset

The simulation accepts one EL1 configuration with 39 input address bits, 32 physical address bits, TTBR0 and 4 KiB pages. Three 9-bit indices select 64-bit descriptors in zero-initialized table RAM at `0x40004000` through `0x40006fff`. The lower 12 bits select the byte within the page. The walker checks the access flag, read-only bit and privileged execute-never bit. It reads descriptors directly from physical table memory on every access.

Missing mappings, missing access flags and denied accesses enter the guest exception vector. Unsupported table attributes, block mappings, invalid physical backing, nested exceptions and unsupported register settings stop the simulator. The interpreter saves the IRQ mask only. It has no full processor status model, EL0, TLB, cache, multiprocessor ordering, or general-purpose memory management. This experiment requires no firmware.

## Verification limits

The [optional comparison](timer.md#optional-independent-check) uses Unicorn 2.1.4 in CPU translation mode. Unicorn executes the table setup, reads the shared value and reports a data abort at the expected store. The comparison script supplies the handler entry state including FAR and ESR, then Unicorn executes the handler and returns. The comparison covers all 45 instruction addresses and opcodes. The C++ suite checks syndrome generation separately.

An earlier version at `0x80000000` stopped in Unicorn on instruction fetch at `0x8000007c` after enabling translation. The cause remains open. Only the memory demo uses the lower address. Both existing demos use their original addresses with translation disabled.

## Architecture references

- [Arm memory management and table indexing](https://developer.arm.com/-/media/Arm%20Developer%20Community/PDF/Learn%20the%20Architecture/LearnTheArchitecture-MemoryManagement-101811_0100_00_en.pdf)
- [Arm exception vectors and return](https://developer.arm.com/-/media/Arm%20Developer%20Community/PDF/Learn%20the%20Architecture/Exception%20model.pdf)
- [Arm ESR_EL1 register](https://support.arm.com/documentation/ddi0601/2026-06/AArch64-Registers/ESR-EL1--Exception-Syndrome-Register--EL1-)

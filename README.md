# PSXNS

An experiment in running Arm system software on x86-64 Linux. The long-term question is whether an original PlayStation 4 could host a machine model capable of booting Horizon OS.

**Milestone 0.3 — virtual memory.** An original AArch64 program now builds page tables, traps a read-only write and resumes execution. The serial and timer experiments remain available.

PSXNS cannot boot Horizon OS, run games or start on a stock PS4. No console is needed to try it.

## Run on Linux

Install Git, Make and a C++20 compiler. On CachyOS or Arch, the packages are `git`, `make` and `gcc`. Run as a normal user.

```sh
git clone https://github.com/SNMlooney/PSXNS.git
cd PSXNS
make test
```

Expected output after compilation

```text
83 checks passed
PSXNS | Timer IRQ acknowledged
PASS  irqs=1  resume=0x80000028  ticks=49  steps=20
PSXNS | Read-only write blocked
PASS  value=42  aborts=1  fault=0x40002000  resume=0x40000094  steps=45
PSXNS | AArch64 online
PASS  bytes=23  polls=45  steps=239
```

| Command | What you get |
| --- | --- |
| `./build/psxns --mmu --trace` | See the read-only write trigger an exception |
| `make run` | Run the serial demo |
| `./build/psxns --timer --trace` | Follow the interrupt into the handler and back |
| `make verify` | Run tests and check all three instruction traces with sha256sum |
| `./build/psxns --trace 2>build/trace` | Save instruction addresses and opcodes for inspection |
| `make clean` | Remove local build products |

## See a blocked write

Two virtual addresses point to one physical page. The guest writes 42 through one address and reads it through the other. When it tries to write 99 through the read-only address, the processor calls the guest handler. The value stays 42. [Follow the trace and read the limitations](docs/mmu.md).

## Watch the timer interrupt

Look for the jump from `80000024` to `80000280` in the timer trace. The processor enters the handler, then returns to `80000028`. See [the annotated trace and optional Unicorn comparison](docs/timer.md) for a walkthrough.

## Follow the first character

1. [The guest](guest/hello.S) reads the letter P into register W2.
2. [The CPU](src/cpu.cpp) executes a load and a bit test to check whether the transmitter is ready.
3. [The board](src/board.hpp) routes a byte store to the serial device. For the next character the first status read returns busy, forcing the guest to retry.
4. [The host](src/main.cpp) checks the transcript, the stored length and the register read back from RAM. [Tests](tests/tests.cpp) also exercise a permanently busy port.

See [research and next milestones](docs/research.md) for the hardware assumptions, sources and verification limits.

## Contributing

Use original test programs and public documentation. Include a regression test with each instruction or device change. Keep firmware, encryption keys, game files, proprietary SDK material and personal console dumps out of commits and issues.

Project lead — [SNMlooney](https://github.com/SNMlooney). Research, code and documentation assisted by Byte (OpenAI ChatGPT).

PSXNS is independent of the console manufacturers. Original PSXNS code is licensed under **GPL-3.0-only**. See [LICENSE](LICENSE).

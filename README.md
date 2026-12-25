# PSXNS

An experiment in running Arm system software on x86-64 Linux. The long-term question is whether an original PlayStation 4 could host a machine model capable of booting Horizon OS.

**Current milestone · 0.1 — first serial output.** The interpreter executes an original 92-byte AArch64 test image. It can print a line, wait for the serial transmitter and check a value in RAM. It cannot boot Horizon OS, run games or start on a stock PS4. No console is needed to try it.

## Run on Linux

Install Git, Make and a C++20 compiler. On CachyOS or Arch, the packages are `git`, `make` and `gcc`. Run as a normal user.

```sh
git clone https://github.com/SNMlooney/PSXNS.git
cd PSXNS
make test
```

Expected output after compilation

```text
19 checks passed
PSXNS | AArch64 online
PASS  bytes=23  polls=45  steps=239
```

| Command | What you get |
| --- | --- |
| `make run` | Run only the demo |
| `make verify` | Run tests and compare the whole instruction trace with the checked reference using sha256sum |
| `./build/psxns --trace 2>build/trace` | Save instruction addresses and opcodes for inspection |
| `make clean` | Remove local build products |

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

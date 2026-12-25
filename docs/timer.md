# 0.2 · Timer and interrupts

Run `make verify`, then `./build/psxns --timer --trace` to watch the processor change direction. The first column is the guest instruction address, the second is the A64 instruction word.

## What to watch

| Address | Event |
| --- | --- |
| `8000001c` | The [guest](../guest/timer.S) arms the one-shot timer for 32 virtual ticks. |
| `80000020` | DAIFClr enables IRQ delivery. |
| `80000024` | WFI waits for the timer. The virtual clock jumps to the deadline. |
| `80000280` | The handler reads the saved return address from ELR_EL1 into X7. |
| `8000028c` | The guest acknowledges the timer. Its next instruction increments W5. |
| `80000294` | ERET restores the previous IRQ mask and program counter. |
| `80000028` | The interrupted code resumes, masks interrupts and records the count in memory. |

Twenty instructions take 49 virtual ticks. The extra 29 ticks come from skipping idle time inside WFI. The result is independent of host wall time.

## Device contract

The [board](../src/board.hpp) advances the [timer](../src/timer.hpp) after each completed instruction, including the arm operation and the halt marker. A tick is a simulation unit. It has no frequency in hertz. The following aligned 32-bit registers are specific to this test board.

| Address | Read | Write |
| --- | --- | --- |
| `0x70001000` | Remaining ticks | Load countdown and clear pending. Zero cancels. |
| `0x70001004` | Pending bit | Write bit 0 as one to acknowledge. |
| `0x70001008` | Low 32 bits of total ticks | Fault |

Expiration asserts a level until acknowledged or reprogrammed. A masked IRQ wakes WFI and remains pending. With no possible wake source the demo raises a diagnostic fault. An unacknowledged line triggers another entry after ERET, bounded by the CPU instruction limit. The UART now stays busy for seven ticks per write, even if software never reads its status.

## Scope

The [CPU](../src/cpu.cpp) models one IRQ path at EL1h. The vector offset follows [Arm's exception model](https://developer.arm.com/-/media/Arm%20Developer%20Community/PDF/Learn%20the%20Architecture/Exception%20model.pdf). Only the IRQ mask is saved from processor state. There is no full SPSR, nesting, interrupt controller, architectural timer, MMU or Tegra clock model. ISB has no effect in this sequential interpreter. This is an original hardware test fixture.

## Optional independent check

Use an isolated Python environment with Unicorn 2.1.4. The normal build has no Python dependency.

```sh
make verify
python3 -m venv .venv
.venv/bin/python -m pip install unicorn==2.1.4
.venv/bin/python tools/reference.py
```

The [comparison tool](../tools/reference.py) injects an interrupt just after WFI, supplies the interrupted state to Unicorn, then lets Unicorn execute the real guest handler and ERET. It compares the address and opcode sequence, checks I/O against the expected protocol and checks the stored result. This tests guest execution with a known external event. The C++ tests separately check event scheduling, timer rollover, masked delivery, repeated interrupts and failures.

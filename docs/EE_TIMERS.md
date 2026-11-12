# Historical 0.66.0 timer milestone

Version 0.67.0 retains this timer model and adds the guest syscall path in
[SYSCALL_DISPATCH.md](SYSCALL_DISPATCH.md). The startup stop below is historical.

# 0.66.0 development: selected EE counters and INTC routing

No physical Vita candidate is selected. The standard Vita/host ELF path
remains raw; the timer bank is opt-in through the explicit bootstrap session
or Cpu::attach_timers. CPU reset detaches the process clock; rejected ELF
loads preserve it, while successful bootstrap reloads create a fresh bank.
The existing compiled graphics fixture remains the physical milestone.

## Device contract

Each of four counters has word-only COUNT, MODE and TARGET ports at
10000000 + index*800 + {0,10,20}, including direct KSEG0/KSEG1 aliases.
COUNT and TARGET retain 16 bits. Reads return zero in upper lanes.
The selected reset is COUNT=0, MODE=0, TARGET=ffff, matching the pinned
PCSX2 counter initialization; this is not a complete BIOS/power-on model.

- Three ungated clocks use EE-cycle divisors 2, 32 and 512. Divider phase
  follows the global device clock across COUNT writes, mode changes and
  pause/resume. The device's explicit advance(delta) API handles arbitrary
  64-bit deltas in constant work for four counters.
- Comparison waits for a transition to equality. Writing an equal or lower
  target does not cause an immediate match; the counter first wraps.
  Compare and overflow flags latch only with their corresponding IRQ enable.
  Reading MODE leaves flags intact; MODE bits 10/11 clear on writing one.
  Other control bits are replaced by the supplied value.
- Zero return is supported with compare IRQ enabled, including target zero,
  where comparison and overflow coincide. Counting/reset repeats even while
  an event flag remains latched.
- Newly latched flags request INTC bits 9, 10, 11 and 12 respectively.
  INTC acknowledgement and timer-flag acknowledgement are independent.
  A still-latched timer flag suppresses further requests for that condition.
  The diagnostic irq_events count records new enabled compare/overflow
  flag latches; simultaneous conditions share one INTC line.
- Only aligned 32-bit reads/writes are selected. HOLD registers, narrow/wide
  and merge accesses, external HBLANK clocks, gates and reserved mode bits
  reject. ZRET with compare IRQ disabled also rejects: the pinned counter
  header's hardware-test note and implementation differ on that combination.
  Unsupported configuration writes leave all device state untouched.

Registers, rates, reset conventions, flag semantics and target guards were
checked against the project's pinned PCSX2 revision:
[Hw.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.h),
[Counters.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Counters.h),
[Counters.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Counters.cpp),
plus timer.h from the SHA256-pinned official PS2DEV v2.0.0 archive.
This implementation is original code with a deliberately bounded contract.

## Instruction-clock lab profile

Attached CPU execution assigns **one synthetic EE cycle to each counted
instruction attempt**, including BREAK, SYSCALL and supported fetches that
later stop on a memory/unsupported operation. No cycle is assigned to an
unfetched instruction, an IRQ-only boundary, idle wall time, cancellation,
stopped execution or zero budget. Host direct bus reads/writes do not tick.

This deterministic clock is not cycle-accurate R5900 timing. Instruction
latencies, VU/IOP synchronization, H/V blank sources and a PS2 event scheduler
remain unimplemented. The qualifier records the clock explicitly as
instruction_lab_1_ee_cycle, along with timer registers, successful bus access
counts, event latches and INTC state.

The attached-timer path uses the public step boundary. The existing raw run
loop stays available when no timer bank is attached. Timer IRQs enter the
existing CPU Status/EXL/ERL, BD/EPC, vector and ERET path. An IRQ generated
after an instruction is considered at the next boundary.

## SDK evidence and next blocker

The same unmodified official Hello World executable now reads T3_MODE in
InitAlarm successfully. All four counters are genuinely disabled on entry;
no flag is preset to skip SDK initialization. It then calls setup and stops
at the still unsupported SetSyscall (116), PC 0010788c, after 11395 counted
instructions. Arguments are service number 90 and handler 00107838.
Three earlier bootstrap calls remain handled; the final SYSCALL produces
the ordinary CP0 exception. There is one timer read, no timer write/event,
no DMA and no graphics. The program has not reached main.

Raw qualification retains the 11349-instruction SetupThread stop. CI builds
the original source and Makefile, verifies both exact baselines, and retains
startup/alarm disassembly and provenance. No guest byte, PC or kernel patch
is applied by the qualification script. Next work is the kernel syscall
installation/dispatch contract needed by SDK alarm setup.

## Coverage

43 timer groups include an independent scalar per-cycle oracle across 96
counter configurations, maximum 64-bit deltas, divider phase, target/wrap
boundaries, W1C, invalid bus transactions, live INTC delivery, a guest IRQ
handler acknowledging both latches and returning by ERET, BD/EPC, masks,
reset/load ownership and run/step/budget equivalence. Four new black-box
checks inspect timer JSON and actual guest MMIO, bringing qualification
checks to 22. The complete CI suite now configures 79 CTest cases.

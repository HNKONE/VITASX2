# Optional EE idle clock — 0.91.0

The original SDK now completes both sleeps, clears its framebuffer and prints
`Hello Again, World!` in the explicit host `SdkSession::Clock::IdleEvents`
profile. The default remains `InstructionOnly`, including Vita. This is a
development branch; candidate publication is disabled and no new device test
is requested. The [0.90.0 physical result](../builds/validation-0.90.0.md)
has been accepted.

## Clock and dispatch contract

Counted EE instructions still advance one virtual EE cycle each. When every
owned EE thread is waiting or dormant, a separate idle boundary may advance
the timer bank to its next enabled, unlatched interrupt event. It does not
change the instruction count, PC, GPRs, CP0, semaphore counts or thread state.
The ordinary next CPU boundary enters the existing INTC dispatcher. Only
guest `iSignalSema` can make a waiter ready; callback return schedules that
thread, or parks again if no guest signal occurred.

The bank predicts positive compare/overflow distances using the existing
BUSCLK divisors 2/32/512 and current phase. It handles sticky compare/overflow
flags, equal-target wrap, ZRET and tied sources. All running timer banks
advance, including masked banks. Disabled/masked sources do not select the
next event; their flags can still latch while time advances.

The kernel requires its own bootstrap attachment, active root, zero current
thread, no ready/running thread, no callback frame, diagnostic exception mode,
unchanged exception epoch, no delay slot, live IE/EIE/IM2 and clear EXL/ERL.
It rejects pending IRQs before advancing, missing timer banks, unowned earliest
events and mixed simultaneous sources. The selected handler must be a valid
owned callback. Already pending timer events use the same dispatch guards;
unknown or mixed pending sources remain explicit blockers.

`SdkSession::run` budgets are attempts, not elapsed cycles or instructions.
Time jumps and callback entry each consume a boundary. A zero budget changes
nothing. The idle profile can return Budget with CPU still Blocked when event
work remains; an unsupported/terminal stop never advances further. SIF reply
and DMA work is serviced before declaring the session quiet.

This remains an unpaced virtual clock with the earlier one-cycle instruction
approximation. The SDK's sleep(5)/sleep(10) do not mean five/ten seconds of
host wall time. There is no native BIOS scheduler, H/V blank source, gated
timer model or game compatibility claim.

## Observed original SDK execution

| Boundary | Counted instructions | Idle EE cycles | Idle jumps |
| --- | ---: | ---: | ---: |
| First WaitSema park | 113201 | 0 | 0 |
| First timer event | 113201 | 31718863 | 1 |
| First guest wake | 126798 | 1474545937 | 87 |
| Second guest wake | 2611276 | 4423638035 | 262 |
| InitTLB blocker | 2612428 | 4423638035 | 262 |

The first event leaves the waiter parked at 001058b8 and asserts INTC bit 11.
At each wake the original `iSignalSema` (-67) has run inside the timer callback;
the root is Ready and current thread remains zero until interrupt return.
263 callbacks and 263 returns produce exactly two wakes. There are 264 timer
IRQ events; compare and overflow can share a source, and a timer event can
also occur during counted execution. Total virtual cycles 4426250463 equal
counted instructions plus idle cycles, using 64-bit accounting.

The second message follows the SDK's scr_clear of 80x40 cells. Its ordinary
characters begin at pixel (140,160), seven pixels apart; the final cursor is
at (0,168). The resulting complete VRAM FNV is a0a1acbc, with 3394 completed
8x8 uploads, 217216 uploaded pixels and 6789 DMA transfers. An independent
Python renderer reconstructs the full 4 MiB from the unchanged ELF's MSX font
and compares both memory and the 640x224 RGB capture byte for byte.

The next blocker is deliberately visible: InitTLB+0x4c at 0010768c, opcode
40823000, `mtc0 v0,c0_wired`. No CP0 exception event is invented and the
instruction is not skipped. Implementing the SDK's TLB cleanup requires a
separate, coherent CP0/TLB contract.

## Automated evidence

106 CTests run in Release and Debug ASan/UBSan. The new idle-clock executable
has 23 groups: an independent per-tick oracle over 160 timer configurations,
edge/phase/flag behavior, opt-in isolation, partial budgets, ownership and
CP0 guards, guest wake/return, non-waking repark and split execution.
The original-SDK executable has 15 checks over attempt budgets 1, 7 and 4096,
including first-park equality with the default session, unchanged event-jump
state, whole VRAM/GPR/counter equality and stable terminal behavior.

`tools/qualify_ps2sdk.py` rebuilds the unchanged pinned SDK source, checks
the real ELF symbols/opcode and both guest wake boundaries, and reconstructs
the second frame independently. CI saves sdk-idle.json, boundary JSONs,
sdk-idle.json.vram.bin and sdk-idle.json.ppm. Existing qualification profiles
retain their original schema and results; idle_clock is emitted only when
the new profile is explicitly enabled.

## Primary reference

Timer prediction was checked against PCSX2
[Counters.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/Counters.cpp),
blob 6b66726ddaef6ef11e62607fcb2b975154764557, particularly `_rcntSet` and
BUSCLK/INTC mapping. The bounded lab retains its own documented timer model;
this is not a wholesale port of the PCSX2 timing system. SDK commit
631461f08e9586d31972b9a88a4b1b11a93e1026 and unchanged sample/font provenance
remain pinned in ci/ps2sdk-probe.json. The image fingerprint is unchanged:
91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142.

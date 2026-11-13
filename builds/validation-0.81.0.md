# 0.81.0 validation

Development branch: `codex/dmac-reset-0.81.0`, based on published0.80.0
commit `1f4fef59d8831ab6febf173862c95ab065e1b9d7`.
Vita candidate publication stays disabled; no manual device test requested.

## Local automated evidence

- Release: all94 configured CTests executed and passed; none skipped.
- Debug ASan/UBSan: all94 configured CTests executed and passed; none skipped.
  Local execution requires `ASAN_OPTIONS=detect_leaks=0` in this workspace;
  GitHub CI uses its normal sanitizer/leak-checking configuration.
- New mandatory `dmac_reset`:20 groups passed, including decoded reset
  instructions, W1C/mask atomicity, aliases, invalid values/lanes/merge
  operations, device ownership and session/controller reset boundaries.
- Pinned unchanged PS2SDK source/archive/ELF qualification passed in both
  profiles. All20 execution JSON reports are byte-identical across profiles.
- All16 earlier prefix reports retain their complete execution state when
  the new observation-only `dmac_initialization` field is excluded. The
  former final address-error checkpoint deliberately advances normally.
- No compiler warnings or `git diff --check` failures.

The unchanged SDK executes the former failing SW at00100f68; next PC is
00100f6c after60242 instructions. It completes all five reset-slot writes
by60259 instructions, preserving armed SIF0 and D_STAT mask00200000, and
enters GetRomName at00107028 after60261 instructions through the original
JAL/delay slot.

A genuine64-byte SIF1 RPC BIND follows: handle3, source20123f00,
destination00018000, attr44, hashcccb0c76, server80000001 (FileIO). Root
thread1 waits on semaphore19; both known threads are waiting and the CPU
stops as Blocked at001058b8 after60519 instructions. No native CP0 exception
or graphics work occurs. Running again does not invent a reply or wake.

Only zero initialization is supported for the five new MMIO slots. Nonzero
configuration and unimplemented interrupt-mask commands remain failures.
Raw/legacy GIF-only mapping and the HLE entry profile retain their contracts.
This does not implement IOP FileIO, a native IOP OS or DMA9/10 scheduler,
ROM contents or BIOS/game compatibility. Contract: [DMA reset](../docs/DMAC_RESET.md).

## Remote checks

The branch workflow rebuilds the original guest reproducibly, runs both
host profiles and all pinned SDK checkpoints, and builds/validates the
real ARMv7 VPK. Exact-head CI status and VPK metadata are recorded in the
pull request after workflow completion.

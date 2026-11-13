# 0.82.0 validation

Development branch: `codex/idle-sif-rpc-0.82.0`, based on published0.81.0
commit `d7d0c4152dc91cf7e9acab3698f64fc67e2d7896`.
Vita candidate publication stays disabled; no manual device test requested.

## Local evidence

- Release: all95 configured CTests executed and passed; none skipped.
- Debug ASan/UBSan: all95 configured CTests executed and passed; none skipped.
  Local execution requires `ASAN_OPTIONS=detect_leaks=0` in this workspace;
  CI retains its normal sanitizer/leak-checking configuration.
- New mandatory `idle_dmac_rpc`:34 idle wake/repark/guard/fault/budget and
  decoded IOP response/pointer/header/boundary groups passed.
- All27 canonical SDK execution reports are byte-identical between both
  profiles. All20 prior reports are unchanged byte-for-byte from0.81.0.
  The extended fixture's nine prefixes match the ordinary scenario too.
- Pinned archive/source/ELF verification and every qualification assertion
  passed. No compiler warnings or `git diff --check` failures.

The optional original decoded IOP fixture reaches its missing-server BIND
END after242 instructions. All80 response bytes are built in IOP RAM from
actual request pointers, then delivered through the explicit SIF0 seam.

EE remains Blocked through delivery at60519 instructions. An owned idle
DMAC event then enters the SDK handler without a counted instruction.
The guest iSignalSema syscall at00105894 makes root1 ready at60636; the
callback retains CPU ownership until its return at60656. All GPR lanes
and CP0 fields match the parked context; the scheduler selects the saved
root frame. The SDK clears its client packet pointer and busy flag.

The SDK starts its actual delay at00108190 after60676 instructions, retires
all8388616 loop instructions, and ends at001081b0 after8449292 instructions.
It sends handle4/rpc_id3, still requesting FileIO server80000001, then
waits on newly created semaphore20 at001058b8 after8449484 instructions.
The retry packet hash is c8aba1b7. Exactly one waiter was woken and both
SIF0 callbacks returned. There is no native exception or graphics output.

This fixes selected HLE idle IRQ scheduling. The laboratory IOP dispatcher
truthfully returns NULL for an absent service; successful FileIO binding,
file operations, ROM contents, native IOP OS/DMA9/10 scheduling and BIOS/game
compatibility remain pending. No EE PC/register/flag edits or delay-loop
shortcuts are applied. See [the contract](../docs/IDLE_RPC_BIND.md).

## Remote checks

The branch workflow rebuilds the original guest reproducibly, runs both
host profiles and all SDK checkpoints, and builds/validates the real ARMv7
VPK. Exact-head workflow results and package metadata are recorded in the
pull request after completion.

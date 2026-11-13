# 0.80.0 validation

Development branch: `codex/sif-rpc-reply-0.80.0`, based on published
0.79.0 commit `cfd97a5802814134f4efcf80f99062b1318fd36c`.
Vita candidate publication remains disabled. No manual Vita test requested.

## Local automated evidence

- Release: all93 configured CTests executed and passed, none skipped.
- Debug ASan/UBSan: all93 configured CTests executed and passed, none skipped.
  This workspace requires `ASAN_OPTIONS=detect_leaks=0` for local sanitizer
  execution; GitHub CI retains its normal leak-checking configuration.
- New `sif_rpc_init`:17 profile/IOP protocol/negative/boundary groups passed.
- Pinned unchanged PS2SDK Hello World source/archive verification and all
  qualification assertions passed in both host profiles. All17 execution
  JSON reports are byte-identical across those profiles, including the ten
  earlier raw/diagnostic reports and seven new kernel-entry/reply reports.
- Pinned SDK ELF SHA256:
  `c9e0661572c55438d69ff90385f97a1833c0e5b3462fa1b47c4e5d5b4b909f9c`.
- No compiler warnings or `git diff --check` failures.

The original124-instruction IOP laboratory fixture builds a real wire
SET_SREG(0,1) response after receiving both actual SDK SIF1 requests. It
learns the EE packet buffer from the first request. The unchanged EE
handler writes sreg0 through its own SW in the JR delay slot at00107af8.
One SIF0 interrupt/callback returns; all GPR lanes and CP0 fields match the
interrupted frame. SDK then sets RPCINIT1 and executes main->init_scr.

The next blocker is SW zero to unmodeled GIF DMA address1000a080, original
PC00100f68, opcodeac400000, after60242 counted EE instructions. There are
zero native CP0 exception events and zero graphics output. The selected
initial Status/DMAE are established before execution and reported distinctly;
raw and diagnostic defaults retain their existing behavior.

This evidence concerns explicit bounded laboratory delivery and selected
kernel-entry HLE. It does not establish a native IOP OS/DMA9/10 scheduler,
BIOS/game compatibility or Vita display output. See
[the contract](../docs/SIF_RPC_REPLY.md) for checkpoints and limits.

## Remote checks

The branch workflow rebuilds the original guest, runs all host checks and
pinned SDK qualification in both profiles, builds the real ARMv7 VPK, and
validates its metadata and archive. Exact-head CI results and VPK metadata
will be recorded in the pull request after completion.

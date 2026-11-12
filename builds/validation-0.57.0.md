# VITASX2 0.57.0 validation — 2026-11-12

Base: `codex/gs-prmode-0.56.0`, commit
`6f5fe98b7173c23de0593749ae7e906c0cd67d61`.
New branch: `codex/gs-texture-copy-0.57.0`.

## Incoming physical 0.56.0 test

| Suite | Result in attached test-0.56.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 613/613 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| PRMODE scene | PASS |

All 1271 self-test groups pass. No failure or crash is reported. The
photo's equivalent PRIM/PRMODE columns, blended top panel, lower color/
fog panels and yellow/cyan points agree with the scene layout. The log's
full-surface verifier passes with color `bec96865`, depth `962d6998`,
texture `bef5cd25`; visible photo diagnostics agree. Photo inspection
alone cannot establish pixel equality. Input attachments are summarized
rather than redistributed.

Five timed EE runs after warm-up: median242024 us, range241726..242352 us;
median4.132 guest MIPS, range4.126..4.137. Versus0.55.0's242025 us,
-1 us: no material speed change. This is a synthetic instruction test,
not PS2 game FPS.

## New implementation and host validation

Selected TRXDIR=2 copies disjoint or exact-self rectangles within the
isolated PSMCT32 texture slot, with fixed BP128/BW1 source/destination.
Both spans fully preflight before any data/counter effects. Partial
overlap and direction flags reject; no temporary copy surface is used.
Copy history is independent of IMAGE and raster counters. Busy IMAGE
rejects copy reconfiguration/trigger; CPU reset retains data/history;
GS reset clears it. Whole DMA staging includes all copied words/counters.

Host GCC14 Debug with ASan/UBSan: **67/67 CTest PASS**,
**637/637 GIF groups PASS**, including24 new groups. LeakSanitizer is
disabled locally because process tracing prevents its operation; ASan
bounds/lifetime and UBSan remain enabled. No sanitizer findings were
reported in the passing run. CI retains its normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-copy-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-copy-ppm copy.ppm
```

Coverage: all field bits and coordinate axes, rectangle edges/overflow,
overlap rejection,4096-word self copy, dependent chains,TEX0-independent
bounds,separate color/depth/texture arrays and counters,upload/copy roles,
live IMAGE rejection,pending UV,all selected geometry/both filters,
reset,REGLIST,late normal/nested DMA rollback/retry,step/budgets1..20,
zero/stopped work and damaged verifier probes. Previous PRMODE scene and
all earlier CTest probes retain exact surface words and work counts.

The original guest uploads256 texels and performs three dependent16x16
copies to create a32x32 region of four tiles. Nearest and bilinear sprites
display the result.18 EE instructions,7 DMA tags/105 quadwords,peak CALL
depth2,empty final stack;5 GIF tags/37 values,7 vertices,4 primitives,
6561 color/Z writes,no blends,2464 samples,3 copies/768 texels. All12288
surface words,every GS register,parser/counters and selected CPU/DMA
completion are compared with independent reference equations.
Color `a56484e5`, depth `2cc96ba1`, texture `db44f1c5`.
See [exact profile](../docs/GS_TEXTURE_COPY.md).

## Vita package and physical check

Release cross-build succeeds without compiler warnings with pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass; SFO APP_VER `05.70`, Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical0.57.0 execution is pending.** Install the VPK,run startup
tests,CIRCLE,TRIANGLE,L,DOWN and LEFT. Expected:`GIF COPY SMOKE PASS`;
nearest tiled texture above,bilinear below,cyan point at lower right.
Copy counters should read3/768. Return
`ux0:data/VITASX2/test-0.57.0.log` and a photo.

This remains a bounded64x64 diagnostic lab without BIOS/game boot,
arbitrary shared/swizzled GS VRAM,overlap/direction handling,other formats,
local-to-host readback,STQ/perspective or hardware GS precision.

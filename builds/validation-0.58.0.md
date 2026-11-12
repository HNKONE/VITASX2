# VITASX2 0.58.0 validation — 2026-11-12

Base: `codex/gs-texture-copy-0.57.0`, commit
`f723edd4951b02f971235eebbda37c6f4fe98ada`.
New branch: `codex/gs-copy-directions-0.58.0`.

## Incoming physical 0.57.0 test

| Suite | Result in attached test-0.57.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 637/637 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| Local texture-copy scene | PASS |

All1295 self-test groups pass. No failure or crash is reported. The photo
agrees with the nearest/bilinear tiled texture layout and cyan point.
The full-surface verifier passes with color `a56484e5`, depth `2cc96ba1`,
texture `db44f1c5`; visible diagnostics agree. Photo inspection alone
cannot establish pixel equality. Input attachments are summarized rather
than redistributed.

Five timed EE runs after warm-up: median242371 us, range242070..242483 us;
median4.126 guest MIPS, range4.124..4.131. Versus0.56.0's242024 us,
+347 us/+0.143%; one series does not establish a material speed change.
This is a synthetic instruction test, not PS2 game FPS.

## New implementation and host validation

TRXPOS DIRX/DIRY select traversal in the existing fixed BP128/BW1/PSMCT32
slot. Overlapping reverse axes normalize following the inspected PCSX2
Move setup. Reject unsafe combinations before effects; every accepted
copy equals an immutable source snapshot. Core execution adds no temporary
surface or counters. Bounds, IMAGE restrictions, pending geometry, reset
and whole normal/nested DMA rollback remain checked. Full buffered GS page
hazards and arbitrary shared/swizzled VRAM remain excluded.

Host GCC14 Debug with ASan/UBSan: **68/68 CTest PASS**,
**661/661 GIF groups PASS**, including24 new groups. LeakSanitizer is
disabled locally because process tracing prevents its operation; ASan
bounds/lifetime and UBSan remain enabled. No sanitizer findings were
reported in the passing run. CI retains its normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-direction-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-direction-ppm direction.ppm
```

Coverage:4160 horizontal and4160 vertical copies/rejections across every
width/height1..64 and fitting destination; two-dimensional relative-position
matrices, all four flags, disjoint/self copies, normalization, atomic
failure/retry, bounds, IMAGE, pending UV, geometry/filter equivalence,
CPU/GS reset, normal/nested DMA rollback, step/budgets1..20, zero/stopped
work and damaged verifier probes. Oracles read an immutable original
surface, independently of traversal. Previous0.57.0 scene remains exact.

The original guest creates four tiles, draws the upper nearest sprite,
copies28x32 right by4 with DIRX and32x28 down by4 with DIRY, then draws
the lower bilinear sprite.18 EE instructions,7 DMA tags/111 qwords,peak
CALL depth2,empty stack;5 GIF tags/43 values,7 vertices,4 primitives,
6561 color/Z writes,no blends,2464 samples. IMAGE:64 qwords/256 texels/
one upload. Five copies/2560 texels. All12288 surface words,every GS
register,parser/counters and selected CPU/DMA completion are compared
with independent reference equations. Color `2dbeb4c9`, depth `2cc96ba1`,
texture `68d3c485`. See [exact profile](../docs/GS_COPY_DIRECTIONS.md).

## Vita package and physical check

Release cross-build succeeds without compiler warnings with pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass; SFO APP_VER `05.80`, Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical0.58.0 execution is pending.** Install the VPK,run startup
tests,CIRCLE,TRIANGLE,L,DOWN and LEFT. Expected:`GIF DIR SMOKE PASS`;
top tiles before overlap,lower bilinear tiles after right/down shifts,
cyan point at lower right. Copy counters should read5/2560. Return
`ux0:data/VITASX2/test-0.58.0.log` and a photo.

This remains a bounded64x64 diagnostic lab without BIOS/game boot,
arbitrary GS memory layouts,other texture formats,local-to-host readback,
STQ/perspective or hardware GS precision.

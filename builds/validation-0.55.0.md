# VITASX2 0.55.0 validation — 2026-11-12

Base: `codex/gs-xyzf-0.54.0`, commit
`8951381126079f12ae7f2e366316ce96816736f9`.
New branch: `codex/gs-scanmask-0.55.0`.

## Incoming physical 0.54.0 test

| Suite | Result in attached test-0.54.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 568/568 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| XYZF scene | PASS |

All 1226 self-test groups pass. No failure or crash is reported. The
photographed fog panels, gradient and yellow/cyan points agree with the
intended layout. The log's full-surface verifier passes with color
`a7413485`, depth `73776e98`, texture `bef5cd25`; visible photo diagnostics
agree. Photo inspection alone is not an exact pixel comparison. Input
attachments are summarized rather than redistributed.

Five timed EE runs after warm-up: median 242247 us, range 241906..242449 us;
median 4.128 guest MIPS, range 4.125..4.134. Compared with 0.53.0's
242237 us, +10 us/+0.004%, no material speed change in this series.
These are synthetic instruction results, not PS2 game FPS.

## New implementation and host validation

SCANMSK A+D modes 0/2/3 select all/even-suppressed/odd-suppressed rows.
Parity uses target Y after XYOFFSET and before fragment sampling or
color/depth side effects. Vertex and primitive assembly, pending
attributes and IMAGE upload data/cursor continue. Mode 1 and high bits
are unsupported by this selected strict profile. No new storage/counters.

Host GCC14 Debug with AddressSanitizer and UndefinedBehaviorSanitizer:
**65/65 CTest PASS**, **589/589 GIF groups PASS** (21 new groups).
LeakSanitizer is disabled locally because the execution environment uses
process tracing; ASan bounds/lifetime and UBSan checks remain enabled.
No sanitizer findings were reported in the passing run. CI retains its
normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-scanmask-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-scanmask-ppm scan.ppm
```

Coverage: all target rows, every high field bit, unsupported mode and
descriptor rejection, every geometry kind/flat/IIP/fog path, nearest and
bilinear textured primitives, offset/scissor, mask changes during pending
lines and triangles, AFAIL/DATE/Z/blend/FBA/FRAME, CPU/GS reset and live
IMAGE. REGLIST preflight is atomic. Late normal DMA restores changed
mask and a pre-existing pending line; late nested failure restores all
surfaces and attributes. Corrected requests commit once. Step/budgets
1..20 agree; zero/stopped work stays unchanged. Corrupt masked pixels and
mask registers fail the independent verifier. The earlier XYZF guest and
all previous CTest scenes pass unchanged.

The original nested guest: 18 EE instructions, seven DMA tags/136 quadwords,
peak CALL depth two, empty final stack. Five GIF tags, 68 values, 29
vertices, 13 primitives, 5378 color/Z writes, zero blends, 1280 samples.
All 12288 surface words, every GS register, parser/counters and selected
CPU/DMA completion state are checked against the independent reference.
Color `610d85c5`, depth `1bbcbc58`, texture `bef5cd25`.
See [profile and reference](../docs/GS_SCANMASK.md).

## Vita package and remaining physical check

Release cross-build succeeds without compiler warnings using the same
pinned official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive
SHA matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass; SFO APP_VER `05.50`, Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical 0.55.0 execution is pending.** Install the VPK, run startup
tests, CIRCLE, TRIANGLE, L, DOWN and LEFT. Expected: `GIF SCAN SMOKE PASS`.
Three columns compare all/odd/even rows in upper textures and lower fog
rectangles. The lower middle yellow point survives, the lower left point
is masked, and the lower right cyan point is unmasked. Return
`ux0:data/VITASX2/test-0.55.0.log` and a photo.

This remains a bounded 64x64 diagnostic lab without BIOS/game boot,
hardware GS precision, STQ/perspective or complete GS VRAM.

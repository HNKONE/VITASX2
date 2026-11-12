# VITASX2 0.53.0 validation — 2026-11-12

Base: `codex/gs-texture-sizes-0.52.0` at
`d63e1de122ca4c74958fa4738108e2b86862f9e3`.
New branch: `codex/gs-fog-0.53.0`.

## Incoming physical 0.52.0 test

The attached complete `test-0.52.0.log` reports:

| Suite | Result |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF/GS | 521/521 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| Built-in EE and IOP boot ROM | PASS |
| IOP ELF, merge, local and IRQ probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| Texture-size guest | PASS |

All 1179 self-test groups pass. No failed result or crash is reported.
The photographed eight panels and cyan point agree with the scene layout.
The photo's visible diagnostics agree with the attached log; the log's
full-surface verifier and three hashes match the published host reference:
color `5fb4d89d`, depth `2b15e9a1`, texture `bef5cd25`.
A photo alone cannot establish exact pixel equality.

EE benchmark: five timed runs after warm-up, median 242364 us,
range 241690..242502 us; median 4.126 guest MIPS. Compared with
0.51.0's median 242339 us, +25 us / +0.010%, no material change in
this series. This is an instruction benchmark, not PS2 game FPS.
The input attachments are summarized here rather than redistributed.

## New implementation and host validation

Selected GS fog includes FGE, FOG/FOGCOL, three FOG wire encodings,
per-vertex F latches and affine line/triangle interpolation. RGB after
TFX is mixed with FOGCOL using denominator 256; source alpha remains
unchanged before existing alpha/depth/blend/mask stages. See
[profile and exact limits](../docs/GS_FOG.md).

24 new groups bring GIF to **545/545**. Host CTest: **63/63 PASS**
with GCC 14, Debug, AddressSanitizer and UndefinedBehaviorSanitizer.
LeakSanitizer is disabled locally because the execution environment uses
process tracing; ASan bounds/use-after-free and UBSan remain enabled.
No sanitizer findings were reported in the passing run. Existing CI
continues to use its normal sanitizer configuration.

Commands:

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-fog-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-fog-ppm fog.ppm
```

Coverage includes all F bytes and 65536 RGB samples against an independent
signed-difference oracle, every padding bit, PRIM/wire combinations,
flat/IIP interpolation, reversed winding, sprites, texture functions,
alpha failures, blend/DATE, reset, suppressed strip/fan continuation,
REGLIST atomicity and late nested DMA rollback/retry. Step/budgets 1..20
agree; corrupted results are rejected. The previous size guest retains
all color/depth/texture words and work counters. All prior CTest scenes
also pass. Extracted full GIF results are saved alongside the CTest log.

The new original guest runs 18 instructions, seven DMA tags/121 quadwords
with peak CALL depth two and empty final stack. Five GIF tags, 53 values,
17 vertices, eight primitives, 6401 color and Z writes, 2304 texture samples.
Full independent surfaces: `aecf76a5` / `53a26aa1` / `bef5cd25`.

## Vita build

Built with the same pinned official VitaSDK snapshot as the repository's
CI: `sdk-snapshot-20261015.850.1`. Download SHA-256 was checked against
`801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
Release cross-build succeeds without compiler warnings. VPK ZIP CRCs and
SFO metadata were checked: Title ID `HNKVITA02`, APP_VER `05.30`.
The VPK checksum is recorded in SHA256SUMS.

**Physical 0.53.0 execution is pending.** Install the new VPK, run the
startup checks, CIRCLE, TRIANGLE, L, DOWN and LEFT. Expected LEFT result:
`GIF FOG SMOKE PASS`; four textured fog panels above, smooth triangle
fog gradient below and cyan point. Return
`ux0:data/VITASX2/test-0.53.0.log` and a photo.

This is still a bounded diagnostic emulator lab, without BIOS/game boot,
VU/VIF, complete GS VRAM/formats, STQ/perspective or hardware GS precision.

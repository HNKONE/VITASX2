# VITASX2 0.61.0 validation — 2026-11-12

Base: `codex/gs-image24-0.60.0`, commit
`4119e1697773a9311b5907719a31d72b44370ce3`.
New branch: `codex/gs-copy24-0.61.0`.

## Incoming physical 0.60.0 test

| Suite | Result in attached test-0.60.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 713/713 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| RGB24 IMAGE scene | PASS |

All1371 self-test groups pass. No failure or crash is reported. The photo
agrees with the upper gray panels,lower colored panels and cyan point.
Full-surface hashes match color `811d17ed`,depth `40b429a1`,texture
`0f8a4665`. IMAGE112 payloads/512 texels/two uploads,zero pending RGB.
Scene work counts also match. Photo inspection alone cannot establish
pixel equality. Incoming attachments are summarized,not redistributed.

Five timed EE runs after warm-up:median241954 us,range241945..242434 us;
median4.133 guest MIPS,range4.125..4.133. Versus0.59.0's242012 us,
-58 us/-0.024%; no material speed change in this series. This is a
synthetic instruction test,not PS2 game FPS.

## Implementation and host validation

Fixed-slot local copies now accept matching SPSM/DPSM=PSMCT24. Copy RGB
from source while retaining every destination high byte. Keep existing
full bounds preflight,direction normalization and traversal-safe overlap
policy. Mixed32/24 formats and full GS page-buffer hazards remain outside
the profile. No new arrays,state fields or counters. IMAGE/carry,pending
UV,reset and whole DMA staging retain their established rules.

Host GCC14 Debug with ASan/UBSan: **71/71 CTest PASS**,
**738/738 GIF groups PASS**,including25 new groups. LeakSanitizer is
disabled locally because process tracing prevents its operation;ASan
bounds/lifetime and UBSan remain enabled. No sanitizer findings were
reported in the passing run. CI retains its normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-copy24-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-copy24-ppm copy24.ppm
```

Coverage:all4096 format pairs,all source/destination alpha bytes,4160
horizontal+4160 vertical cases,2D size/position/direction matrices,
self/disjoint/bounds,unsafe atomic rejection/corrected retry,mixed32/24
copy chains,TEX0/TEXA independence,pending UV,partial IMAGE24 and live
IMAGE32 rejection,subsequent uploads,all geometry/filters/both views,
CPU/GS reset,normal/nested rollback and step/budgets1..20. Every reference
keeps immutable destination alpha and reads immutable source RGB. Prior
RGB24 IMAGE scene retains all surfaces/registers and exact work counts.

Original nested guest:seed quadrant alpha32/64/128/192,upload RGB24,
make three tile copies,draw the upper32-bit nearest snapshot,shift RGB
right/down through two overlapping copies,then draw the lower24-bit
bilinear view.18 instructions,7 DMA tags/364 qwords,peak CALL depth2,
empty stack;11 GIF tags/50 values,7 vertices,4 primitives,6561 color/Z
writes,2464 samples/blends. IMAGE304/1280/2,zero carry;five copies/2560
texels. All12288 surface words,every GS register,parser/counters and
selected CPU/DMA completion match independent snapshot/filter/blend
equations. Color `e11870a0`,depth `2cc96ba1`,texture `1c22baf5`.
See [exact profile](../docs/GS_COPY24.md).

## Vita package and physical check

Release cross-build succeeds without compiler warnings with pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass;SFO APP_VER `06.10`,Title ID `HNKVITA02`.
The locally prepared VPK SHA-256 was
`10d17d463f68aa2c6db1eea8bd14028eb978356646eb3c31ce731c2c4a246faf`.
That historical local binary is not used for this publication. GitHub Actions
rebuilt the VPK from published source commit
`f9e039cf5afa7a8cbbdf7cbeaa10e6ecd9b28a83` in successful run
[43233878505](https://github.com/HNKONE/VITASX2/actions/runs/43233878505).
The publication workflow downloads that validated package, verifies artifact
checksums, ZIP CRCs, APP_VER and TITLE_ID, and commits the actual binary as
`builds/VITASX2-0.61.0.vpk` through Git, with its checksum in `builds/SHA256SUMS`.
Host CTest logs are also retained as an artifact. The local results above
are historical; the Actions run supplies independent publication checks.

**Physical0.61.0 execution is pending.** Install the VPK,run startup tests,
CIRCLE,TRIANGLE,L,DOWN and LEFT. Expected:`GIF COPY24 SMOKE PASS`;upper
nearest32-bit tiles with different quadrant brightness,lower bilinear
24-bit tiles after RGB shifts,cyan point. Copy counts5/2560;IMAGE304/
1280/2,zero carry. Return `ux0:data/VITASX2/test-0.61.0.log` and a photo.

This remains a bounded diagnostic lab without BIOS/game boot,arbitrary
shared/swizzled VRAM,mixed transfer formats,local readback,STQ/perspective
or hardware GS precision.

# VITASX2 0.54.0 validation — 2026-11-12

Base: `codex/gs-fog-0.53.0`, commit
`64045eac995178406903a99da05e1267ca8de99f`.
New branch: `codex/gs-xyzf-0.54.0`.

## Incoming physical 0.53.0 test

| Suite | Result in attached test-0.53.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 545/545 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| Fog demo | PASS |

All 1203 self-test groups pass. No failed result or crash is reported.
The photographed four fog panels, lower gradient and cyan point agree
with the intended layout. Photo diagnostics and the complete log agree.
The full-surface verifier passes with color `aecf76a5`, depth `53a26aa1`
and texture `bef5cd25`; photo inspection alone is not a pixel comparison.
The input attachments are summarized rather than redistributed.

Five timed EE runs after warm-up: median242237 us, range242078..242393 us,
median4.128 guest MIPS, range4.126..4.131. Compared with0.52.0's242364 us,
the median falls127 us (0.052%): no material change in this series.
These are synthetic instruction results, not PS2 game FPS.

## New implementation and host checks

XYZF2/3 now accepts combined integer XY, unsigned Z24 and F through
A+D, PACKED and REGLIST. Attributes normalize to the existing shared
XYZ/FOG latches before the common vertex path. Suppressed kicks retain
assembly/attributes. Legacy XYZ2/3 preserves current F and full Z32.
No new persistent arrays or vertex storage are added.

Host GCC14 Debug with AddressSanitizer and UndefinedBehaviorSanitizer:
**64/64 CTest PASS**, **568/568 GIF groups PASS** (23 new groups).
LeakSanitizer is disabled locally because this execution environment
uses process tracing; ASan bounds/lifetime and UBSan checks remain on.
No sanitizer findings were reported in the passing run. CI retains its
normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-xyzf-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-xyzf-ppm xyzf.ppm
```

Coverage: every F byte and selected Z boundary on every wire, coordinate
extremes, every PACKED padding bit, fractional rejection, XYZF3/ADC,
legacy interleaving, all geometry kinds and flat/IIP equivalence against
separate FOG+XYZ2, nearest/bilinear texture equivalence, suppressed
strip/fan continuation, both REGLIST failure positions, reset/scissor,
AFAIL and unsigned Z24/Z32 comparison. Late normal DMA rejection restores
a pre-existing pending line; late nested rejection restores all surfaces.
Corrected requests commit once. Step/budgets1..20 agree; zero/stopped work
is preserved; corrupt work/depth/F/attachment fail verification. The
previous fog guest and every earlier CTest scene pass unchanged.

The original mixed-wire nested guest uses18 EE instructions, seven DMA
tags/112 quadwords, peak CALL depth2, empty final stack. Five GIF tags,
45 values (35 A+D/five PACKED/five REGLIST),18 vertices,nine primitives,
6402 color/Z writes,zero blends,2304 samples. All12288 surface words,
all GS registers, parser/counters and CPU/DMA completion are checked
against the independent reference. Color `a7413485`, depth `73776e98`,
texture `bef5cd25`. See [profile](../docs/GS_XYZF.md).

## Vita package

Release cross-build succeeds without compiler warnings using the pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass; SFO: APP_VER `05.40`, Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical 0.54.0 execution is pending.** Install the VPK, run startup
tests, CIRCLE, TRIANGLE, L, DOWN and LEFT. Expected graphics result:
`GIF XYZF SMOKE PASS`. Four fog panels and lower gradient remain; a yellow
point at the lower left marks Z24 max, cyan at the lower right Z32 max.
Return `ux0:data/VITASX2/test-0.54.0.log` and a photo.

This remains a bounded 64x64 diagnostic GS lab without BIOS/game boot,
STQ/perspective, hardware subpixel GS precision or complete GS VRAM.

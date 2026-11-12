# VITASX2 0.59.0 validation — 2026-11-12

Base: `codex/gs-copy-directions-0.58.0`, commit
`9d103ac3ca065c35711b03c7a9ec6803f3c49e34`.
New branch: `codex/gs-texa-0.59.0`.

## Incoming physical 0.58.0 test

| Suite | Result in attached test-0.58.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 661/661 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| Directed texture-copy scene | PASS |

All1319 self-test groups pass. No failure or crash is reported. The photo
agrees with the original upper tiles and lower shifted bilinear tiles,
plus the cyan point. Full-surface verifier hashes match color `2dbeb4c9`,
depth `2cc96ba1`, texture `68d3c485`; counters are5 copies/2560 texels.
Photo inspection alone cannot establish pixel equality. Incoming
attachments are summarized rather than redistributed.

Five timed EE runs after warm-up: median242072 us, range241993..242299 us;
median4.131 guest MIPS, range4.127..4.132. Versus0.57.0's242371 us,
-299 us/-0.123%; one series does not establish a material speed change.
This is a synthetic instruction test, not PS2 game FPS.

## Implementation and host validation

Selected TEX0 PSMCT24 reads share the existing32-bit texture words.
TEXA TA0 supplies alpha; AEM makes black RGB transparent. Expand each
addressed neighbor before filtering. Stored bytes never change; PSMCT32
ignores TEXA. TA1 is retained but unused. Packed24-bit uploads/copies,
PSMCT16 and arbitrary shared/swizzled VRAM remain outside the profile.
No new core arrays/counters. Pending geometry,raw IMAGE/copies,reset and
whole normal/nested DMA rollback remain checked.

Host GCC14 Debug with ASan/UBSan: **69/69 CTest PASS**,
**687/687 GIF groups PASS**, including26 new groups. LeakSanitizer is
disabled locally because process tracing prevents its operation; ASan
bounds/lifetime and UBSan remain enabled. No sanitizer findings were
reported in the passing run. CI retains its normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-texa-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-texa-ppm texa.ppm
```

Coverage:every TA0 and stored alpha byte,AEM,single RGB bits,TA1 retention,
all64 PSM codes,all256 bilinear weight pairs,TFX/TCC,addressing,ATST,
PABE/FBA,DATE/Z,pending UV,all geometry/both filters,active IMAGE,raw
copies,CPU/GS reset,normal/nested DMA rollback,step/budgets1..20 and
zero/stopped work. Independent preexpanded32-bit uploads validate every
geometry/filter pair. Negative scene probes detect ignored raw-alpha and
TA1 damage. Previous directed-copy scene remains exact.

Original nested guest:18 instructions,7 DMA tags/138 qwords,peak CALL
depth2,empty stack;5 GIF tags/70 values,15 vertices,8 primitives,
6017 color/Z writes,1920 texture samples/blends. IMAGE64 qwords/256 texels/
one upload,no copies. All12288 surface words,every GS register,parser/
counters and selected CPU/DMA completion agree with independent tile/
expansion/filter/blend equations. Color `351c5d0f`, depth `40b429a1`,
texture `991b3165`. See [exact profile](../docs/GS_TEXA.md).

## Vita package and physical check

Release cross-build succeeds without compiler warnings with pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass; SFO APP_VER `05.90`, Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical0.59.0 execution is pending.** Install the VPK,run startup tests,
CIRCLE,TRIANGLE,L,DOWN and LEFT. Expected:`GIF TEXA SMOKE PASS`; three
columns PSMCT32/PSMCT24 TA0=64/128,top nearest and lower bilinear with
AEM for24-bit views. Cyan point at lower right. Return
`ux0:data/VITASX2/test-0.59.0.log` and a photo.

This remains a bounded diagnostic lab without BIOS/game boot,other GS
formats,local-to-host readback,STQ/perspective or hardware GS precision.

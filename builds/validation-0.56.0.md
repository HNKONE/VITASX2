# VITASX2 0.56.0 validation — 2026-11-12

Base: `codex/gs-scanmask-0.55.0`, commit
`9bc53200a70d4f4b9f3d2c311dc9b6e35b4e2a33`.
New branch: `codex/gs-prmode-0.56.0`.

## Incoming physical 0.55.0 test

| Suite | Result in attached test-0.55.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 589/589 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| SCANMSK scene | PASS |

All 1247 self-test groups pass. No failure or crash is reported. The
photographed all/odd/even columns and surviving yellow/cyan points agree
with the intended scene. The log's complete surface verifier passes
with color `610d85c5`, depth `1bbcbc58`, texture `bef5cd25`; visible photo
diagnostics agree. A photo is not an exact pixel comparison. The input
attachments are summarized rather than redistributed.

Five timed EE runs after warm-up: median242025 us, range241883..242366 us;
median4.132 guest MIPS, range4.126..4.134. Versus0.54.0's242247 us,
-222 us/-0.092%, no material speed change in this series. These are
synthetic instruction results, not PS2 game FPS.

## New implementation and host validation

PRMODECONT and PRMODE control subsequent attribute writes. Reset AC=1;
AC=0 PRIM updates only geometry while active PRMODE updates selected
attributes. Inactive PRMODE writes are consumed without state changes;
AC transitions alone retain current effective attributes. There are no
latent banks to switch between. Existing arrays and pending attributes
are reused; no renderer or vertex storage is added.

Host GCC14 Debug with ASan/UBSan: **66/66 CTest PASS**,
**613/613 GIF groups PASS**, including 24 new groups. LeakSanitizer is
disabled locally because the environment uses process tracing; ASan
bounds/lifetime and UBSan remain enabled. No sanitizer findings were
reported in the passing run. CI retains its normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-prmode-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-prmode-ppm prmode.ppm
```

Coverage: all selected attributes, unsupported bits and unpaired TME/FST,
ignored inactive writes, no latent mux, AC transitions, all four PRIM
wire paths, geometry/IIP/TME/FGE/ABE equivalence against direct PRIM,
ignored point/sprite IIP, pending line/triangle attributes, CPU/GS reset,
bilinear/SCANMSK/AFAIL and IMAGE interactions. REGLIST rejects before
partial kind/assembly changes. Late normal DMA restores AC/effective
attributes and a pending line; late nested DMA restores all surfaces.
Corrected requests commit once. Step/budgets1..20 agree; zero/stopped
work is unchanged. Corrupted output/control/kind fails verification.

Existing full-register oracles now expect AC=1 on GS reset. Previous
scene color/depth/texture words, parser and work counters remain exact.
All earlier CTest probes pass.

The original nested guest uses18 EE instructions,7 DMA tags/149 quadwords,
peak CALL depth2,empty final stack. Five GIF tags,81 values,28 vertices,
12 primitives,6018 color/Z writes,320 blends,1280 texture samples.
All12288 surface words, every GS register, parser/counters and selected
CPU/DMA completion state are compared with the independent reference.
Color `bec96865`, depth `962d6998`, texture `bef5cd25`.
See [semantics and exact limits](../docs/GS_PRMODE.md).

## Vita package and physical check

Release cross-build succeeds without compiler warnings with pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass; SFO APP_VER `05.60`, Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical 0.56.0 execution is pending.** Install the VPK, run startup
tests, CIRCLE, TRIANGLE, L, DOWN and LEFT. Expected:
`GIF PRMODE SMOKE PASS`. The first two columns match via PRIM/PRMODE;
the third top panel blends, the third bottom interpolates color and fog.
Yellow/cyan points check full PRIM restoration. Return
`ux0:data/VITASX2/test-0.56.0.log` and a photo.

This remains a bounded 64x64 diagnostic lab without BIOS/game boot,
hardware GS precision, STQ/perspective or complete GS VRAM.

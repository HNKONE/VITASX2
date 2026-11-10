# Validation of VITASX2 0.33.0

Source base: 0.32.0 commit 508f64be5d527035b571c280599f87b6af548d85.
Prepared 2026-11-10. The new DMA guest awaits PS Vita execution testing.

## Supplied 0.32.0 device log and photo

All 370 EE / 168 IOP / 64 SIF / 56 GIF individual PASS lines exactly match
their saved host references. All 17 bundled EE ELFs, IOP ELF, boot and other
smokes passed. No FAIL/CANCELLED/REJECTED/LOG ERROR markers were found.
Complete REGLIST smoke stdout matches the host: 102 instructions, 16 quadwords,
three tags/one EOP, 20 values/five AD/15 RL/zero PRE, five primitives,
6293 pixel writes, hash 592cff65. GIF DISPLAY READY is present.
The supplied console photo visually confirms yellow/blue/pink rectangle
placement/overlap and the isolated cyan point. Exact hash/color verification
comes from the log; camera colors are not used as bytewise measurements.
The user's photo/log are not copied into the repository.

EE times: 242961, 242851, 243073, 243000, 243011 us. Median 243000 us /
4.115 MIPS; range 242851..243073 us / 4.114..4.118 MIPS. Median change from
0.31.0 is -0.09959%; this series shows no substantial speed change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 43 CTest cases passed.
New separate DMA=24/24. EE=370, IOP=168, SIF=64, GIF=56 remain unchanged;
all four selftest outputs and all three prior graphics smoke outputs match
0.32.0 byte for byte. Saved current host outputs are alongside this file.
Final host and Vita builds have no compiler warnings.

New DMA smoke: 17 EE instructions; BREAK PC=00100040; v0=1, v1=00101100,
a0=0, a1=4. CHCR=00000001, MADR=00101100, QWC=0, CTRL=1, STAT=4,
one transfer / 16 quadwords. Three GIF tags/one EOP, 20 values/15 RL,
five primitives/6293 pixel writes. Every one of 4096 pixels matches the
independent 0.32.0 coordinate/color oracle, hash 592cff65. The guest sends
the same packet with SW-triggered DMA instead of an LQ/SQ loop. Native
reference image remains assets/gif-reglist-0.32.0.png; no new visual layout.

Coverage includes exact words/aliases, missing attachments, holes/widths,
control/mode/source bounds, disabled/zero starts, completion/W1C/repeat,
late bad-value rollback including earlier raster effects, split requests,
final RAM quadword, maximum count, source/reset preservation, CPU merge/
LQ/SQ rejection, failed delay-slot SW and misaligned AdES, public step,
budgets 1..20, zero/stopped work and independent verifier negative controls.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled; LeakSanitizer locally disabled because of ptrace. CI
sanitizer settings remain unchanged; remote results are recorded in the PR.
No per-instruction DMA poll or GS work is added to the EE timed benchmark.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.30, TITLE_ID=HNKVITA02. All 20 prior ELF/ROM payloads (17 EE ELF,
one IOP ELF, two original 4 MiB ROMs) match 0.32.0 byte for byte. All prior
VPKs, native reference images and release branches remain retained.
Package size: 505210 bytes.
VPK SHA256: e74b2a0707f1ea5899326a527b6cda28b6da6d4d246949c3054b2f383bc1bd3d.

## Device check

Expect EE SELFTEST 370/370, IOP SELFTEST 168/168, SIF SELFTEST 64/64,
GIF SELFTEST 56/56 and DMA SELFTEST 24/24 PASS. Run CIRCLE, TRIANGLE, L,
DOWN and LEFT. LEFT expects GIF DMA SMOKE PASS, CHCR=1/MADR=00101100/
QWC=0/STAT=4, hash 592cff65 and GIF DISPLAY READY. Same yellow/blue/pink
rectangles and cyan point as 0.32.0. Exit START; save
ux0:data/VITASX2/test-0.33.0.log and a console photo. Compare EE with
4.115 MIPS / 243000 us from 0.32.0. DMA transport still needs device testing.

Synchronous bounded normal-mode lab only, with whole-request staging as an
explicit lab policy. Disabled/zero-count starts reject, without emulating
queued DMA or normal-mode 65536-QWC wrap. No DMA chain/MFIFO, DMAC interrupts,
cache/bus timing, new raster features, full GS VRAM/scanout or game boot added.

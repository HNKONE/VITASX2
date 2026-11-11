# Validation of VITASX2 0.36.0

Source base: 0.35.0 commit 795b77372d58ac95d35d29b98c5bc3c9ee1641bf.
Prepared 2026-11-11 (Europe/Moscow). New triangles still need PS Vita testing.

## Supplied 0.35.0 device log and photo

All 370 EE / 168 IOP / 64 SIF / 56 GIF / 56 DMA individual PASS lines match
the saved host references exactly. All 17 bundled EE ELFs, IOP ELF, boot and
other smokes pass. No FAIL/CANCELLED/REJECTED/LOG ERROR markers were found.
Complete nested CALL/RET output matches host: 18 instructions, CHCR=70000005,
MADR=00101540/QWC=0/TADR=00101500/STAT=4, ASP=0, ASR0=ASR1=0, peak=2,
one chain/seven DMAtags/16 GIF-data quadwords. GIF=three tags/one EOP,
20 values/15 RL, five primitives/6293 writes, hash 592cff65. DISPLAY READY
is present. Photo confirms rectangle placement/overlap and isolated cyan point.
Exact hash/color checks come from the log; camera colors are not treated as
bytewise measurements. User photo/log are not copied into the repository.

EE times: 242164, 242042, 242525, 241744, 241996 us. Median 242042 us /
4.132 MIPS; range 241744..242525 us / 4.123..4.137 MIPS. Median change from
0.34.0 is -0.04090%, with no substantial speed change shown by this series.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 46 CTest cases passed.
GIF=80/80 (24 new triangle groups), DMA=56, EE=370, IOP=168, SIF=64.
Prior EE/IOP/SIF/DMA selftest outputs and all six prior graphics smoke
outputs match 0.35.0 byte for byte. The first 56 individual GIF test lines
also match exactly; the total is now 80. Current stdout files are alongside
this report. Final host and Vita compiler output has no warnings.

New scene: 18 instructions, BREAK PC=00100044; nested DMA=seven tags/
20 GIF-data quadwords, peak=2/ASP=0/ASR0=ASR1=0, completion registers unchanged.
GIF=three tags/one EOP, 24 values/9 AD/15 RL, 12 vertices/five primitives,
5125 pixel writes, hash 9d9cc0c5. Every pixel matches separately written
coordinate inequalities, without using the renderer's edge walker. Triangle
pixel counts are 276/432/320, plus background=4096 and point=1. Native PPM
was exported and nearest-neighbor PNG visually inspected: three yellow/blue/
pink triangles and a cyan point. Reference assets/gif-triangles-0.36.0.png
is the actual host target, not a Vita screenshot.

Coverage includes three PRIM wire paths, all six winding/permutation orders
and side lengths 1..16 against an independent formula, shared-edge coverage
without double writes, one-pixel tie complements, flat third-vertex color,
degenerate/off-target/extreme/offset/scissor clipping, FRAME masks, independent
lists, PRIM/reset lifecycle, third-vertex retry, REGLIST and late DMA rollback,
PRE/unsupported fields, complete-frame oracle, public step/budgets 1..20,
zero/stopped work and verifier negative controls.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled; LeakSanitizer locally disabled because of ptrace. CI
sanitizer settings remain unchanged; remote results are recorded in PR.
No per-instruction GS polling/work is added to the EE benchmark.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.60, TITLE_ID=HNKVITA02. All 20 prior ELF/ROM payloads (17 EE ELF,
one IOP ELF and two original 4 MiB ROMs) match 0.35.0 byte for byte. Prior
VPKs, images and release branches remain. Package size: 542470 bytes.
VPK SHA256: 4d39af2107f7db6c8696206403c744eba43dbdce18290b4e11f30c5fc6a74fd2.

## Device check

Expect EE SELFTEST 370/370, IOP SELFTEST 168/168, SIF SELFTEST 64/64,
GIF SELFTEST 80/80 and DMA SELFTEST 56/56 PASS. Run CIRCLE, TRIANGLE, L,
DOWN and LEFT. Expect GIF TRIANGLE SMOKE PASS, DMA tags=7/qwords=20/peak=2,
ASP=0/ASR0=ASR1=0, GIF vertices=12/primitives=5/pixels=5125/hash=9d9cc0c5
and GIF DISPLAY READY. Three triangles replace the prior rectangles, with
the cyan point retained. Exit START; save ux0:data/VITASX2/test-0.36.0.log
and a console photo. Compare EE with 4.132 MIPS / 242042 us from 0.35.0.

Integer lab raster policy only: signed edge equations, pixel centers and
top/left-inclusive ties. No hardware GS subpixel accuracy, Gouraud/textures,
depth/blending, strips/fans, full VRAM/scanout, new DMA timing/IRQ or game boot.

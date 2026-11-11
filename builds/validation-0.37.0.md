# Validation of VITASX2 0.37.0

Source base: 0.36.0 commit 554c0340bbff1cd86869cca6082f7d580a171e6d.
Prepared 2026-11-11 (Europe/Moscow). New Gouraud shading awaits Vita testing.

## Supplied 0.36.0 device log and photo

All 370 EE / 168 IOP / 64 SIF / 80 GIF / 56 DMA individual PASS lines match
their saved host references. All 17 bundled EE ELFs, IOP ELF, boot and other
smokes pass; no FAIL/CANCELLED/REJECTED/LOG ERROR markers were found.
Complete triangle stdout matches host: 18 instructions, DMA seven tags/
20 quadwords/peak=2/final empty stack; GIF three tags/one EOP, 24 values/
9 AD/15 RL, 12 vertices/five primitives/5125 pixel writes, hash 9d9cc0c5.
DISPLAY READY is present. Photo confirms triangle shapes/placement and the
cyan point. Exact hash/color verification comes from the log; camera colors
are not used as bytewise measurements. User photo/log are not copied into
the repository.

EE times: 241938, 241886, 242213, 242282, 242154 us. Median 242154 us /
4.130 MIPS; range 241886..242282 us / 4.127..4.134 MIPS. Change from 0.35.0
is -0.04625%; this series shows no substantial speed change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 47 CTest cases passed.
GIF=104/104 (+24), DMA=56, EE=370, IOP=168, SIF=64 unchanged. Prior
EE/IOP/SIF/DMA selftest outputs and all seven prior graphics smoke outputs
match 0.36.0 byte for byte. Of the prior 80 GIF PASS lines, 79 are unchanged;
the old IIP rejection case is adapted because triangle IIP is now supported.
Saved current stdout files are alongside this report. Final host and Vita
compiler output has no warnings.

New guest: 18 instructions, BREAK PC=00100044; DMA seven tags/23 quadwords,
peak=2, ASP=0/ASR0=ASR1=0 and prior completion registers. GIF three tags/
one EOP, 30 values/9 AD/21 RL, 12 vertices/five primitives/5125 writes,
hash 5f02d925. Every pixel matches separately written coordinate-weight
formulas, independently of the renderer's edge equations/winding logic.
Native PPM exported; nearest-neighbor PNG visually inspected: three triangles
with color gradients and one cyan point. Coverage matches 0.36.0. Native
reference: assets/gif-gouraud-0.37.0.png, not a Vita screenshot.

New tests cover four PRIM wire/PRE paths, independent RGB/alpha formulas,
six vertex/color permutations, constant equivalence to flat, vertex cache/Q/
register preservation, all 256 values in every RGBA lane, floor rounding,
shared continuous planes, scissor/offset/extreme clipping, masks, flat-mode
switches, PRE/reset/retry, REGLIST atomicity, DMA completion of a cached-color
prefix and whole-request rollback, unsupported fields, full image, public
step/budgets 1..20, zero/stopped work and verifier negatives.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled; LeakSanitizer locally disabled because of ptrace. CI
sanitizer settings remain unchanged; remote results are recorded in PR.
No per-instruction GS work or polling enters the EE timed benchmark.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.70, TITLE_ID=HNKVITA02. All 20 prior ELF/ROM payloads (17 EE ELF,
one IOP ELF and two original 4 MiB ROMs) match 0.36.0 byte for byte. Prior
VPKs, native images and release branches remain. Package size: 553911 bytes.
VPK SHA256: eee7e10687d0c2e336fa502c4345507118aff23a6ea62f7d56c9a2099be784bd.

## Device check

Expect EE SELFTEST 370/370, IOP SELFTEST 168/168, SIF SELFTEST 64/64,
GIF SELFTEST 104/104 and DMA SELFTEST 56/56 PASS. Run CIRCLE, TRIANGLE, L,
DOWN and LEFT. Expect GIF GOURAUD SMOKE PASS, DMA tags=7/qwords=23/peak=2,
final empty stack, GIF values=30/vertices=12/primitives=5/pixels=5125,
hash 5f02d925 and GIF DISPLAY READY. Three gradient triangles replace the
prior flat-color scene, with the cyan point retained. Exit START; save
ux0:data/VITASX2/test-0.37.0.log and a console photo. Compare EE with
4.130 MIPS / 242154 us from 0.36.0.

Deterministic integer lab policy only: raw RGBA barycentrics at pixel centers,
floor per channel and no Q input. No hardware GS interpolation/subpixel
accuracy claim, textures/perspective, depth/blending, strips/fans, VRAM/scanout,
new DMA timing/IRQ or game boot support.

# Validation of VITASX2 0.30.0

Source base: 0.29.0 commit aae083196225aecbb1661c43830e0bbbf803c3a4.
Prepared 2026-11-10. This version awaits PS Vita execution/display testing.

## Supplied 0.29.0 device log

370/370 EE, 168/168 IOP and 64/64 SIF groups exactly match saved host results.
IOP ELF: ten instructions, PC=00010024, v0=12345679; verified PASS. All 17 EE
ELF programs, IOP ELF, EE boot, six IOP smokes and SIF exchanges passed.
No failures, cancellations, rejections or log errors. EE median 242382 us /
4.126 MIPS, range 242094..242525 us / 4.123..4.131 MIPS. Median change from
0.28.0 is -0.05735%, no demonstrated material speed change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 39 CTest cases passed.
EE remains 370/370, IOP 168/168, SIF 64/64; new GIF suite 24/24.
Guest-generated graphics: 132 EE instructions, fault PC=0010002c,
v0 low=00c00300/high=5. GIF qwords=21, tags=1, EOP=1, AD=20, remaining=0.
GS has nine vertices/five primitives, 6145 pixel writes; frame hash e806e93d.
All 4096 pixels match an independent coordinate/color reference. Exported
native PPM, enlarged with nearest-neighbor and visually inspected the PNG:
dark background, red/green/blue rectangles and isolated yellow point.
The preview is the host software target, not a PS Vita screenshot.

24 groups cover bounds/packet/register validation, NREG=16, zero/multiple tags,
transactional rejection and prefix retry, integer/scissor/mask coverage,
CPU SQ lanes/aliases/align-down, unsupported access isolation, ownership/reset,
slots, zero/stopped work, public step/budgets 1..32 and verifier negatives.
Read-only pixel view is deliberately perturbed in a negative control without
changing counters to independently confirm full-image verification.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings unchanged. Remote results recorded in PR. No compiler warnings in
final host/Vita builds. The timed EE benchmark has no GS work attached.

## Vita package

Release with pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=03.00, TITLE_ID=HNKVITA02. All prior 18 ELF files (17 EE + one IOP)
and both 4 MiB ROMs match 0.29.0 byte for byte. No new firmware or game data.
Package size: 469655 bytes.
VPK SHA256: c2d6edb03a5f7ba04e22252b818ee0e39ae7bd47231adc15eae9098e30660628.

## Device check

Install over 0.29.0. Expect SELFTEST 370/370 PASS, IOP SELFTEST 168/168 PASS,
SIF SELFTEST 64/64 PASS and GIF SELFTEST 24/24 PASS. Run CIRCLE, TRIANGLE, L,
DOWN, then LEFT. LEFT should report GIF SMOKE PASS/hash e806e93d and
GIF DISPLAY READY, with red/green/blue rectangles and a yellow point at 4x
scale. Display READY confirms the blit path, not an observed physical panel.
A console photo helps verify scanout. Exit START; keep
ux0:data/VITASX2/test-0.30.0.log. Compare EE with 4.126 MIPS / 242382 us.

Selected PACKED A+D/integer point/sprite lab only. No GS VRAM/swizzle,
textures/triangles, depth/blending, DMA/path arbitration, GS interrupts,
PS2 scanout/clock model, BIOS/game boot or hardware-accuracy claim.
Prior versions retained; helper attachments restored before benchmark.

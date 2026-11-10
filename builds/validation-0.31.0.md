# Validation of VITASX2 0.31.0

Source base: 0.30.0 commit 1790638a5c765a2a885c0b4121d73bc63995307a.
Prepared 2026-11-10. New packed scene awaits PS Vita execution/display testing.

## Supplied 0.30.0 device log and photo

370/370 EE, 168/168 IOP, 64/64 SIF and 24/24 GIF groups exactly match host.
Original GIF smoke output also exactly matches host: 132 instructions, 21
quadwords, five primitives, 6145 pixel writes, hash e806e93d. All 17 EE ELFs,
IOP ELF, boot and other smokes passed; no failures/cancellations/rejections.
Supplied console photo visually confirms the red/green/blue rectangle placement,
overlap, yellow point and native display output. Camera color/brightness was
not treated as a bytewise color measurement; exact hash comes from the log.
The user photo is not copied into the repository.

EE median 242714 us / 4.120 MIPS, range 242468..242867 us / 4.117..4.124 MIPS.
Median change from 0.29.0 is -0.13679%.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 40 CTest cases passed.
EE=370, IOP=168, SIF=64 unchanged; GIF now 40/40 (16 new groups).
Original --gif-smoke output is byte-for-byte identical to saved 0.30.0 output.
New mixed probe: 138 instructions, fault PC=0010002c, v0 low=0000034000000380 /
high=0, 22 quadwords, three tags/one EOP, 19 payloads/four AD/one PRE,
nine vertices/five primitives, 6273 pixel writes, remaining/index=0,
NREG=3/descriptor=510. Every one of 4096 pixels matches independent reference;
RGBA hash a5795375. Exported native PPM and visually inspected enlarged PNG:
orange/purple/teal rectangles and isolated white point on dark background.

New groups cover mixed cycling, PRE validation before effects, zero-loop PRE,
all RGBA bytes/Q independence/reserved lanes, XYZ lane/clipping/Z/ADC rejects,
PRIM/NOP, paused cycles across CPU reset, SQ aliases/delay-slot errors,
public step/budgets 1..32 and independent verifier negative controls.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings unchanged. Remote results recorded in PR. Final host/Vita builds have
no compiler warnings. No GS work is added to the EE timed benchmark.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.10, TITLE_ID=HNKVITA02. All prior 18 ELF files (17 EE + one IOP)
and both 4 MiB ROMs match 0.30.0 byte for byte. Previous images/VPKs retained.
Package size: 481359 bytes.
VPK SHA256: 4e1b5d0ae0a886a771d5f84ad32bd24c5b35d2c37535e3bc08705ebc6a0d73a2.

## Device check

Expect SELFTEST 370/370 PASS, IOP SELFTEST 168/168 PASS, SIF SELFTEST 64/64 PASS,
GIF SELFTEST 40/40 PASS. Run CIRCLE, TRIANGLE, L, DOWN, then LEFT.
LEFT: GIF PACKED SMOKE PASS / hash a5795375 / GIF DISPLAY READY; orange,
purple, teal rectangles and white point at 4x scale. New image is a host
reference and still needs physical display confirmation. Exit START; keep
ux0:data/VITASX2/test-0.31.0.log and preferably a console photo.
Compare EE with 4.120 MIPS / 242714 us.

Strict PACKED PRIM/RGBA/XYZ2/A+D/NOP profile only. No STQ/nonzero Z/ADC skip,
textures/depth/blending, DMA/path arbitration, GS VRAM/scanout/hardware timing
or game-boot claim. Prior integer raster policy remains unchanged.

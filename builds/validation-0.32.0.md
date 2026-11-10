# Validation of VITASX2 0.32.0

Source base: 0.31.0 commit 8a85bb8c34e62472342c37e36209ab5818e839f1.
Prepared 2026-11-10. The new REGLIST scene awaits physical PS Vita testing.

## Supplied 0.31.0 device log and photo

370/370 EE, 168/168 IOP, 64/64 SIF and 40/40 GIF individual PASS lines
exactly match their host reference files. All 17 EE ELFs, IOP ELF, boot and
smoke tests pass; no FAIL/CANCELLED/REJECTED/LOG ERROR markers were found.
The complete PACKED smoke output matches host: 138 instructions, 22 quadwords,
three tags/one EOP, 19 payloads/four AD/one PRE, five primitives, 6273 pixel
writes, hash a5795375. GIF DISPLAY READY is present. The supplied photo
confirms rectangle placement/overlap and the isolated white point, consistent
with the native orange/purple/teal reference. Exact color/hash validation
comes from the log; camera colors are not used as a bytewise measurement.
The user's photo/log are not copied into the repository.

EE times: 242470, 242815, 242926, 242758, 242676 us. Median 242758 us /
4.119 MIPS; range 242470..242926 us / 4.116..4.124 MIPS. Median change from
0.30.0 is -0.01813%, with no substantial speed change in this series.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 41 CTest cases passed.
EE=370, IOP=168, SIF=64 unchanged; GIF=56/56 (16 new groups).
Saved EE/IOP/SIF selftest outputs and both prior A+D/PACKED smoke outputs
are byte-for-byte identical to 0.31.0. Separate current host outputs are
stored alongside this file. No compiler warnings in host or Vita builds.

New guest: 102 instructions, BREAK PC=0010002c, v0 low=0000000003400380 /
high=ffffffffffffffff. GIF=16 quadwords, three tags/one EOP, 20 values,
five AD/15 REGLIST/zero PRE, nine vertices/five primitives, 6293 pixel writes.
Final format=1, NREG=3/descriptors=510, remaining/index=0; packet closed.
All 4096 pixels match an independent coordinate/color oracle; RGBA hash
592cff65. Exported PPM and visually inspected enlarged native PNG confirm
yellow/blue/pink rectangles and cyan point. PNG is 2004 bytes, generated
from the actual host target with nearest-neighbor enlargement.

New tests cover both raw halves, odd-NREG cross-loop pairing, final odd
padding, ignored PRE for empty/nonempty REGLIST, all NREG counts/bounds,
unsupported headers/descriptors, invalid first or second value, prevention
of first-half raster writes when second-half validation fails, retained
prefix/retry, raw RGBAQ versus PACKED Q=1.0, NOP, SQ aliases/delay slots,
public step/budgets 1..32, zero/stopped work and verifier negative controls.
Pure preflight validation avoids copying the framebuffer for every write.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings unchanged. Remote CI results are recorded in the pull request.
No GS work is added to the timed EE benchmark.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.20, TITLE_ID=HNKVITA02. All 20 prior ELF/ROM payloads (17 EE ELF,
one IOP ELF and two 4 MiB ROMs) match 0.31.0 byte for byte. Prior VPKs,
native images and release branches are retained.
Package size: 491162 bytes.
VPK SHA256: 719aa32d16032b5bfeeb1e03cc3bf23c0e215e84da41840869eb38013667fd43.

## Device check

Expect SELFTEST 370/370 PASS, IOP SELFTEST 168/168 PASS, SIF SELFTEST 64/64 PASS,
GIF SELFTEST 56/56 PASS. Run CIRCLE, TRIANGLE, L, DOWN, then LEFT.
LEFT: GIF REGLIST SMOKE PASS / hash 592cff65 / GIF DISPLAY READY; yellow,
blue, pink rectangles and cyan point at 4x scale. New image is a host
reference and still needs physical display confirmation. Exit START; keep
ux0:data/VITASX2/test-0.32.0.log and preferably a console photo.
Compare EE against 4.119 MIPS / 242758 us from 0.31.0.

Strict selected PACKED/REGLIST profile only. No STQ/nonzero Z/ADC skip,
textures/depth/blending, DMA/path arbitration, full GS VRAM/scanout/timing
or game-boot claim. Per-quadword rejection is lab policy, not a hardware
atomicity claim; raster and native display policies are unchanged.

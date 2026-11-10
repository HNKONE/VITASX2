# Validation of VITASX2 0.34.0

Source base: 0.33.0 commit 4da6fbdd4de7435e53966f7989b83c9db8f95d52.
Prepared 2026-11-11 (Europe/Moscow). The new chain guest awaits PS Vita testing.

## Supplied 0.33.0 device log and photo

All 370 EE / 168 IOP / 64 SIF / 56 GIF / 24 DMA individual PASS lines match
their saved host references exactly. All 17 bundled EE ELFs, IOP ELF, boot
and other smokes pass; no FAIL/CANCELLED/REJECTED/LOG ERROR markers were found.
Complete normal DMA smoke stdout matches host: 17 instructions, 16 quadwords,
CHCR=1, MADR=00101100, QWC=0, CTRL=1, STAT=4, one transfer. GIF: three tags,
20 values/15 RL, five primitives/6293 pixel writes, hash 592cff65.
GIF DISPLAY READY is present. The supplied photo confirms rectangle placement/
overlap and the isolated cyan point, consistent with the native reference.
Exact hash/color checks come from the log; camera colors are not treated as
bytewise measurements. The user's photo/log are not copied into the repo.

EE times: 242344, 242250, 242317, 242003, 242149 us. Median 242250 us /
4.128 MIPS; range 242003..242344 us / 4.126..4.132 MIPS. Median change from
0.32.0 is +0.30960%; this is not a graphics-speed or game-FPS measurement.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 44 CTest cases pass.
DMA now 40/40 (16 additional chain groups); EE=370, IOP=168, SIF=64 and
GIF=56 are unchanged. All four unchanged CPU/SIF/GIF selftest outputs and
all four prior graphics smoke outputs, including normal DMA, match 0.33.0
byte for byte. DMA selftests were extended for newly mapped TADR and chains.
Final host/Vita compiler output has no warnings. Saved current host outputs
are alongside this file.

New chain guest: 16 instructions, BREAK PC=0010003c; v0=70000005,
v1=00101540, a0=0, a1=4, a2=00101500. Final CHCR=70000005,
MADR=00101540, QWC=0, TADR=00101500, CTRL=1, STAT=4. One chain,
four DMAtags, 16 GIF-data quadwords; GIF sees three tags/one EOP,
20 values/15 RL, five primitives/6293 pixel writes. Every one of 4096 pixels
matches the independent prior coordinate/color oracle, hash 592cff65.
The existing assets/gif-reglist-0.32.0.png remains the native target reference.
The guest uses CNT/REF/NEXT/END with nonzero high tag halves and reads back
completion; neither DMAtag half is forwarded to GIF with TTE off.

Tests cover all five selected tag IDs and distinct source/TADR transitions,
tag halves, aliases/widths, fields/modes, physical tag/source bounds, final
RAM tag, late tag and raster failure rollback/retry, cycles and exact tag
limit, aggregate data limit, normal/chain/SQ packet continuation, lifecycle,
successful/failed CPU delay slots, public step/budgets 1..20, zero/stopped
work and verifier negatives. Pure routing uses the existing heap staging
once per request. No per-instruction DMA poll or GS work enters the EE benchmark.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled; LeakSanitizer locally disabled because of ptrace.
CI sanitizer settings remain unchanged; remote results are recorded in PR.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.40, TITLE_ID=HNKVITA02. All 20 prior ELF/ROM payloads (17 EE ELF,
one IOP ELF and two original 4 MiB ROMs) match 0.33.0 byte for byte. Prior
VPKs, native images and release branches are retained.
Package size: 517817 bytes.
VPK SHA256: fab1b21e70a205b6fc983f0e7a7868c29f65e7655c171fcbd06c8bb0433c82e8.

## Device check

Expect EE SELFTEST 370/370, IOP SELFTEST 168/168, SIF SELFTEST 64/64,
GIF SELFTEST 56/56 and DMA SELFTEST 40/40 PASS. Run CIRCLE, TRIANGLE, L,
DOWN and LEFT. LEFT expects GIF CHAIN SMOKE PASS, CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0, STAT=4, chains=1/tags=4/qwords=16,
hash 592cff65 and GIF DISPLAY READY. Same yellow/blue/pink rectangles and
cyan point as 0.33.0. Exit START; save ux0:data/VITASX2/test-0.34.0.log
and a console photo. Compare EE with 4.128 MIPS / 242250 us from 0.33.0.

Synchronous selected source-chain lab only, at most 64 DMAtags and 1024
data quadwords. Whole-request staging and strict rejected fields are lab
policy, not hardware timing/atomicity. No CALL/RET/REFS, TTE/TIE/IRQ, MFIFO,
asynchronous scheduling, bus/cache timing, new raster features or game boot.

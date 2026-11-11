# Validation of VITASX2 0.35.0

Source base: 0.34.0 commit 0bb1a1b3fa8b7d86596bdbcaf35943ce1288e7c6.
Prepared 2026-11-11 (Europe/Moscow). Nested CALL/RET still needs PS Vita testing.

## Supplied 0.34.0 device log and photo

All 370 EE / 168 IOP / 64 SIF / 56 GIF / 40 DMA individual PASS lines match
their host references exactly. All 17 bundled EE ELFs, IOP ELF, boot and
other smokes pass. No FAIL/CANCELLED/REJECTED/LOG ERROR markers were found.
Complete four-tag chain output matches host: 16 instructions, CHCR=70000005,
MADR=00101540, QWC=0, TADR=00101500, STAT=4, one chain/four tags/16 data
quadwords. GIF: three tags/one EOP, 20 values/15 RL, five primitives,
6293 pixel writes, hash 592cff65. GIF DISPLAY READY is present.
The photo confirms rectangle placement/overlap and the isolated cyan point.
Exact hash/color verification comes from the log; camera colors are not used
as bytewise measurements. User photo/log are not copied into the repository.

EE times: 242288, 241923, 241930, 242493, 241943 us. Median 241943 us /
4.133 MIPS; range 241923..242493 us / 4.124..4.134 MIPS. Median change from
0.33.0 is +0.12689%, with no substantial change established by this series.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 45 CTest cases passed.
DMA=56/56 (16 new CALL/RET groups); EE=370, IOP=168, SIF=64, GIF=56 unchanged.
All four unchanged CPU/SIF/GIF selftest outputs and all five prior graphics
smoke outputs match 0.34.0 byte for byte. DMA selftests were updated for
newly mapped ASRs and expanded. Saved current host outputs are alongside
this file. Final host and Vita compiler output has no warnings.

Nested guest: 18 instructions, BREAK PC=00100044. CHCR=70000005,
MADR=00101540, QWC=0, TADR=00101500, CTRL=1, STAT=4. ASP=0,
ASR0=ASR1=0, diagnostic peak=2, one chain/seven DMAtags/16 GIF-data quadwords.
GIF sees three tags/one EOP, 20 values/15 RL, five primitives/6293 pixel
writes. Every one of 4096 pixels matches the independent coordinate/color
oracle, hash 592cff65. The retained native reference image is
assets/gif-reglist-0.32.0.png; this release changes transport/stack behavior.

New tests cover nested/inline CALL and RET data, exact saved return addresses,
early END/REFE with outstanding stack, empty RET with unused nonzero ASRs,
physical/field restrictions, third-call overflow after staged raster work,
bad RET data/return destinations, rollback/retry, ASR words/aliases/widths,
guest SW/LW and merge/LQ/SQ rejection, manual ASP resume rejection, repeated
calls and tag limit, source/reset lifecycle, CPU delay slots, public step,
budgets 1..20, zero/stopped work and verifier negatives.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled; LeakSanitizer locally disabled because of ptrace. CI
sanitizer settings remain unchanged; remote results are recorded in PR.
No per-instruction DMA polling or GS work is added to the EE timed benchmark.

## Vita package

Pinned VitaSDK 20261015.850.1 / GCC 15.2, Release; ZIP CRC valid.
APP_VER=03.50, TITLE_ID=HNKVITA02. All 20 prior ELF/ROM payloads (17 EE ELF,
one IOP ELF and two original 4 MiB ROMs) match 0.34.0 byte for byte. Prior
VPKs, images and release branches are retained. Package size: 527431 bytes.
VPK SHA256: ba0b3f180d10215b6a31ed01edb965219f9495df7fff390d2ff7a2528c701048.

## Device check

Expect EE SELFTEST 370/370, IOP SELFTEST 168/168, SIF SELFTEST 64/64,
GIF SELFTEST 56/56 and DMA SELFTEST 56/56 PASS. Run CIRCLE, TRIANGLE, L,
DOWN and LEFT. Expect GIF CALLRET SMOKE PASS, CHCR=70000005,
MADR=00101540/TADR=00101500/QWC=0/STAT=4; ASP=0/ASR0=ASR1=0/peak=2,
chains=1/tags=7/qwords=16, hash 592cff65 and GIF DISPLAY READY. Same yellow/
blue/pink rectangles and cyan point as 0.34.0. Exit START and save
ux0:data/VITASX2/test-0.35.0.log plus a console photo. Compare EE with
4.133 MIPS / 241943 us. The nested guest still needs physical execution.

Synchronous bounded source-chain lab. Two-entry overflow rejects the whole
request as explicit lab policy; empty RET/early END behavior follows the
selected pinned PCSX2 rules. No ASP resumes, TTE/TIE, REFS/MFIFO, DMAC IRQ,
asynchronous scheduling, bus/cache timing, new raster features or game boot.

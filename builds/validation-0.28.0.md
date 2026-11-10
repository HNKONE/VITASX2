# Validation of VITASX2 0.28.0

Source base: 0.27.0 commit e55c998be9eba9a8abdf6658eecb750e8ea839d2.
Prepared 2026-11-10. This version awaits testing on a PS Vita.

## Supplied 0.27.0 device log

370/370 EE, 120/120 IOP and 64/64 SIF groups exactly match saved host results.
The complete joint runner output exactly matches host, including 22/17 polling
instructions and IRQ 24/24 instructions plus one entry attempt, reply 12345679,
empty flags/raw CTRL/queue and one acknowledged event. All 17 ELF programs,
EE boot, five IOP smokes and all SIF exchanges passed. No failures,
cancellations, rejections or log errors. EE median 241908 us / 4.134 MIPS,
range 241686..242301 us / 4.127..4.138 MIPS. Median change from 0.26.0 is
+0.03720%, no demonstrated material speed change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 35 CTest cases passed.
EE remains 370/370 groups, SIF 64/64; IOP now passes 144/144.
New local-stack function: 16 guest instructions, BREAK PC=00010028,
v0=12345679, a0=1234, SP=1f800ff0, RA=00010020. Guards a5a5a5a5/5a5a5a5a
preserved around saved return/argument/result. No exception or IRQ.

24 new groups cover the full 4 KiB local page, all byte values/aliases,
strict spans and holes, scalar/merge byte rules, actual alignment EPC/BD,
partial pair completion, reset/ROM ownership, RAM/ROM/INTC/SIF isolation,
local fetch/edge stops, guest call stack, IRQ stack saves, zero/stopped work,
public step/budgets 1..24 and verifier negatives. Existing SIF runner passes.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings are unchanged. Remote results are recorded in the pull request.
Final host/Vita builds contain no compiler warnings.

## Vita package

Release with pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=02.80, TITLE_ID=HNKVITA02. All 17 ELF files and both 4 MiB ROMs match
0.27.0 byte for byte. Package size: 438864 bytes.
SHA256: e92b7a7cf3a2bc5031ca4ff15b47755060d2707af11acf5aba7c2c8c8b08a37b.

## Device check

Install over 0.27.0. Expect SELFTEST 370/370 PASS, IOP SELFTEST 144/144 PASS,
and SIF SELFTEST 64/64 PASS. Run CIRCLE, TRIANGLE, L and DOWN. DOWN now adds
IOP LOCAL SMOKE PASS before the SIF exchanges. Exit with START and retain
ux0:data/VITASX2/test-0.28.0.log. Compare EE with 4.134 MIPS / 241908 us.

Only page 0 of the pinned IOP default hardware-memory path is selected:
1f800000..1f800fff with strict KSEG aliases. This is not the entire 64 KiB
hardware region or a complete physical scratchpad/cache model. No new DMA,
controller, BIOS/game boot or cycle accuracy is claimed. Timed EE benchmark
has no IOP work. Previous versions are retained.

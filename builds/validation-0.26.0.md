# Validation of VITASX2 0.26.0

Source base: 0.25.0 commit 106a69e5825a2d27e2f5542584e55f6f4ad655d0.
Prepared 2026-11-10. This version awaits testing on a PS Vita.

## Supplied 0.25.0 device log

370/370 EE, 96/96 IOP and 48/48 SIF groups exactly match saved host results.
The new SIF IRQ smoke output also exactly matches the saved host output:
EE=15, IOP=22, one acknowledged SBUS IRQ, both results 12345679, empty queue.
All 17 ELF programs, EE boot, four IOP smokes and both SIF exchanges passed.
No failures, cancellations, rejections or log errors. EE median 242178 us /
4.129 MIPS, range 241900..242439 us / 4.125..4.134 MIPS. Median change from
0.24.0 is -0.04955%, no demonstrated material speed change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 33 CTest cases passed.
EE remains 370/370 groups, SIF 48/48; IOP now passes 120/120.
The original new unaligned copy uses 18 guest instructions, BREAK PC=00010044,
v0=v1=89abcdef, a0=0; final guarded words at 300/304/404/408 are
abcdefa5 / 5a5a5a89 / abcdef44 / 55667789. No exception or IRQ.

24 new groups cover LWL/LWR/SWL/SWR: all offsets and byte-lane values against
an independent byte oracle, mirrors/aliases, signed offsets/wrap, r0 and
repeated registers, pairs in both orders, first-half commit on second-half
fault, RAM/ROM boundaries and absent ROM, all selected INTC/SIF words without
side effects, delay slots, immediate loads, zero/stopped work, public step,
budgets 1..24 and verifier negatives. Prior IOP IRQ and SIF exchanges pass.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings are unchanged. Remote results are recorded in the pull request.
Final host/Vita builds contain no compiler warnings.

## Vita package

Release with pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=02.60, TITLE_ID=HNKVITA02. All 17 ELF files and both 4 MiB ROMs match
0.25.0 byte for byte. Package size: 419069 bytes.
SHA256: 26be19b31fe83974f85977807963af731cea7c6cdbf0372a266bdecc092a3f17.

## Device check

Install over 0.25.0. Expect SELFTEST 370/370 PASS, IOP SELFTEST 120/120 PASS,
and SIF SELFTEST 48/48 PASS. Run CIRCLE, TRIANGLE, L and DOWN. DOWN adds
IOP MERGE SMOKE PASS before both SIF exchanges. Exit with START and retain
ux0:data/VITASX2/test-0.26.0.log. Compare EE with 4.129 MIPS / 242178 us.
New merge expected IOP=18 instructions, PC=00010044, v0=v1=89abcdef, a0=0.

Merge loads use RAM/installed ROM; stores use writable RAM only. MMIO rejects
before reading. Pairs are independent transactions. The selected immediate-load
profile remains; no hardware load-delay, new devices, DMA, cycle scheduler,
PS2 BIOS boot or game compatibility is implied. Prior versions are retained.

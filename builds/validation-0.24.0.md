# Validation of VITASX2 0.24.0

Source base: 0.23.0 commit 3698615c347ffd90baa2add6069f0ee680a16a17.
Prepared 2026-11-10. The new release has not been tested on a PS Vita yet.

## Supplied 0.23.0 device log

370/370 EE groups and 96/96 IOP groups exactly match saved host results.
All 17 ELF programs, EE boot and four IOP smokes passed; no failures,
cancellations or rejections. EE median 242068 us / 4.131 MIPS, range
241910..242417 us / 4.125..4.134 MIPS. Change from 0.22.0 is -0.0975%,
which does not demonstrate a material change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 31 CTest cases passed. EE remains
370/370 groups, IOP 96/96; the separate new SIF suite passes 24/24 groups.
Both guest programs exchange through shared registers: EE 13 instructions,
IOP 11, both v0=12345679. Final MSCOM=12345678, SMCOM=12345679, flags=0.
The tests also validate polling with IOP starting first, ownership, faults,
partial-access rejection, explicit resets, delay slots and work budgets.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings are unchanged. Remote results are recorded in the pull request.

## Vita package

Release with pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=02.40, TITLE_ID=HNKVITA02. All 17 ELF files and both 4 MiB ROMs match
0.23.0 byte for byte. Package size: 398826 bytes.
SHA256: 131cb45d90dc23cb0e392b955b0f8f4116f99e890176ea4e1c212fdd204b7aa3.

## Device check

Install over 0.23.0. Expect SELFTEST 370/370 PASS, IOP SELFTEST 96/96 PASS,
and SIF SELFTEST 24/24 PASS. Run CIRCLE, TRIANGLE, L and DOWN. DOWN appends
SIF SMOKE PASS after four IOP-only smokes. Exit with START and retain
ux0:data/VITASX2/test-0.24.0.log. Compare EE with 4.131 MIPS / 242068 us.

Only four exact word mailboxes/flags are connected. There is no SIF CTRL,
DMA/FIFO, SBUS interrupt source, RPC/HLE/IRX, BIOS boot or cycle scheduler.
CPU RAM remains separate. The phase driver is a test fixture. Prior bus
attachments are restored after the tests, including before the EE benchmark.

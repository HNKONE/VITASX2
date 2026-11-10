# Validation of VITASX2 0.25.0

Source base: 0.24.0 commit 2d75671b2948b793550fda148b4386a9d20fd28d.
Prepared 2026-11-10. This version awaits testing on a PS Vita.

## Supplied 0.24.0 device log

370/370 EE, 96/96 IOP and 24/24 SIF groups exactly match saved host results.
All 17 ELF programs, EE boot, four IOP smokes and the polled SIF exchange passed.
No failures, cancellations, rejections or log errors. EE median 242058 us /
4.131 MIPS, range 241742..242379 us / 4.126..4.137 MIPS. Median change from
0.23.0 is +0.0041%, effectively unchanged.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 32 CTest cases passed.
EE remains 370/370 groups, IOP 96/96; the SIF suite now passes 48/48.
The new IRQ exchange executes EE 15 and IOP 22 guest instructions, one SBUS
interrupt entry, RAM handler acknowledgement and JR/RFE return. Both results
are 12345679; final command 12345678, response 12345679, both flags and raw
SIF CTRL zero, queue empty. IOP STAT=0, MASK=2, CTRL=1, live Cause=0,
last Cause=400, EPC=00010020, Status=401, one event.

Additional groups cover forced read masks, group control, atomic unsupported
PS1 reset rejection, widths/merges, queue ownership, reset/detach behavior,
all IRQ gates, RAM/ROM vectors, delay slots, repeated requests, budgets 0..32
and verifier negative controls. Existing polling exchange remains unchanged.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings are unchanged. Remote results are recorded in the pull request.

## Vita package

Release with pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=02.50, TITLE_ID=HNKVITA02. All 17 ELF files and both 4 MiB ROMs match
0.24.0 byte for byte. Package size: 409270 bytes.
SHA256: 385418015aebfab9d88563e3f08b8b77563535a1ed2a9334b9acadc7acf48c02.

## Device check

Install over 0.24.0. Expect SELFTEST 370/370 PASS, IOP SELFTEST 96/96 PASS,
and SIF SELFTEST 48/48 PASS. Run CIRCLE, TRIANGLE, L and DOWN. DOWN appends
SIF SMOKE PASS and SIF IRQ SMOKE PASS after four IOP-only smokes. Exit with
START and retain ux0:data/VITASX2/test-0.25.0.log. Compare EE with 4.131 MIPS /
242058 us. New exchange expected EE=15, IOP=22, v0=12345679 and one SBUS IRQ.

Only five exact SIF words and selected control commands are connected.
No DMA/FIFO, reverse IRQ, PS1 reset, RPC/HLE/IRX, BIOS boot or common cycle
scheduler. CPU RAM remains separate. The phase driver is a test fixture.
Previous bus attachments are restored after tests, including before benchmark.

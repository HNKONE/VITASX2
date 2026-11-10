# Validation of VITASX2 0.27.0

Source base: 0.26.0 commit 90dc05013b8196582ede1dc85a4e25c8b79c85f4.
Prepared 2026-11-10. This version awaits testing on a PS Vita.

## Supplied 0.26.0 device log

370/370 EE, 120/120 IOP and 48/48 SIF groups exactly match saved host results.
IOP MERGE SMOKE output exactly matches host: 18 instructions, PC=00010044,
v0=89abcdef, a0=0. All 17 ELF programs, EE boot, five IOP smokes and both
SIF exchanges passed. No failures, cancellations, rejections or log errors.
EE median 241998 us / 4.132 MIPS, range 241718..242142 us / 4.130..4.137 MIPS.
Median change from 0.25.0 is +0.07438%, no demonstrated material speed change.

## Local host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 34 CTest cases passed.
EE remains 370/370 groups, IOP 120/120; SIF now passes 64/64.
New joint default EE-first exchanges complete without scripted phases:
- Polling EE=22 / IOP=17 instructions; work counts 22/17.
- IRQ EE=24 / IOP=24 instructions; work counts 24/25, one IRQ entry.
Both results are 12345679; command=12345678, response=12345679, empty flags,
raw CTRL and pending queue. IRQ IOP: STAT=0, MASK=2, CTRL=1, Status=401,
EPC=00010020, live Cause=0, last Cause=400, fault PC=0001002c, one event.

16 new groups cover zero work, alternating fairness, both starting cores,
completed peers, huge work ceilings, terminal faults/cancellation, last-step
faults, delay diagnostics, polling/IRQ exchanges with identical state/counts
across budgets 1..32, public step equivalence, infinite polling bounds, queued
signals while a peer has BREAK, explicit reset/resume and verifier negatives.
IOP-first IRQ legitimately retains Cause.BD after an entry before a delay slot;
the verifier preserves this CPU history rather than requiring it to clear.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan enabled. LeakSanitizer locally disabled because of ptrace; CI
settings are unchanged. Remote results are recorded in the pull request.
Final host/Vita builds contain no compiler warnings.

## Vita package

Release with pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=02.70, TITLE_ID=HNKVITA02. All 17 ELF files and both 4 MiB ROMs match
0.26.0 byte for byte. Package size: 428801 bytes.
SHA256: 45ca620245cf0c5a3265e86b7a8209ba427cfeaca292c960215e391702172a05.

## Device check

Install over 0.26.0. Expect SELFTEST 370/370 PASS, IOP SELFTEST 120/120 PASS,
and SIF SELFTEST 64/64 PASS. Run CIRCLE, TRIANGLE, L and DOWN. The final DOWN
block adds SIF RUNNER POLL PASS, SIF RUNNER IRQ PASS, SIF RUNNER SMOKE PASS.
Exit with START and retain ux0:data/VITASX2/test-0.27.0.log. Compare EE with
4.132 MIPS / 241998 us. Existing phased smokes and merge smoke remain.

The cooperative runner counts work attempts, not PS2 cycles. It has no
hardware CPU frequency ratio or peripheral event timing. No DMA, BIOS/game
boot or cycle accuracy is implied. Test helpers restore previous SIF
attachments before the timed EE benchmark. Prior versions are retained.

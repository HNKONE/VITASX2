# Validation of VITASX2 0.23.0

Source base: 0.22.0 commit dc3a0a6f2b97db6c533aed546e0498c9e7f4e314.
Prepared 2026-11-10. Version 0.23.0 has not been run on a PS Vita yet.

## Supplied 0.22.0 device log

370/370 EE groups and 72/72 IOP groups exactly match saved host results.
All 17 ELF programs, EE boot ROM and three IOP smokes passed, including the
44-instruction file-backed IOP boot. No failure/cancellation/rejection messages.
EE median 241832 us / 4.135 MIPS, range 241755..242164 us / 4.129..4.136 MIPS.
The median differs by +0.1497% from 0.21.0, with no material change demonstrated.

## Host tests

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 29 CTest cases passed, including
370/370 EE and 96/96 IOP groups, four IOP smokes, 17 ELF tests, both ROM file-I/O
suites, EE boot and the integer benchmark. The new IRQ fixture completes in
16 guest instructions plus one non-instruction IRQ-entry step: v0=3579,
a0/last Cause=400, live Cause=0, Status=401, one acknowledged event.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

ASan/UBSan are enabled; LeakSanitizer is disabled locally due to ptrace.
CI sanitizer settings are unchanged. Remote CI results are reported in the PR.

## Vita package

Release, pinned VitaSDK 20261015.850.1 / GCC 15.2. ZIP CRC valid.
APP_VER=02.30, TITLE_ID=HNKVITA02. All 17 ELF payloads and both 4 MiB ROMs
match the 0.22.0 VPK byte for byte. VPK bytes: 383016.
VPK SHA256: 966f5751696e45e952c0deb3b3bc879a1e6713edf314fbe3665238989fa875c1.

## Device check and scope

Install over 0.22.0; expect SELFTEST 370/370 PASS and IOP SELFTEST 96/96 PASS.
Run CIRCLE, TRIANGLE, L and DOWN. DOWN runs four IOP smokes; the last should
report IOP IRQ SMOKE PASS (16 instructions, v0=00003579). After guest
acknowledgement STAT=0, MASK=4, CTRL=1, live Cause=0 and last-event Cause=400.
Exit with START and retain ux0:data/VITASX2/test-0.23.0.log. Compare EE with
4.135 MIPS / 241832 us from 0.22.0.

This is a selected word INTC and instruction-boundary IRQ profile. It adds
no real source routing, subword INTC, software IRQ dispatch, device timing,
DMA/SIF or EE scheduler. Source references and boundaries are in IOP_SUBSET.md.
Each release is retained in a separate branch and versioned VPK file.

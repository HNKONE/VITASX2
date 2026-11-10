# Validation of VITASX2 0.21.0

Source base: HNKONE/VITASX2 main at 81cc8cc0b444563d79747dd0f2eccd8821495c5a.
Prepared and built on 2026-11-10. This build has not been run on a PS Vita yet.

## Host

GCC 14.2, Debug, VITASX2_SANITIZERS=ON. All 25 CTest cases passed, including
370/370 EE groups, 48/48 IOP groups, both IOP smokes, 17 ELF tests, the EE
benchmark, boot ROM and ROM file I/O checks. Saved self-test and system-smoke
outputs are included in this directory.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

AddressSanitizer and UndefinedBehaviorSanitizer were enabled. LeakSanitizer
was disabled locally because the execution environment uses ptrace, which
LeakSanitizer does not support. The repository CI sanitizer settings were
left unchanged. No remote CI run was triggered by this work.

## Vita package

Cross-compiled Release with VitaSDK snapshot 20261015.850.1 (GCC 15.2).
SDK archive SHA256: 801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
VPK ZIP CRC check passed. param.sfo: TITLE_ID=HNKVITA02, APP_VER=02.10.
All 17 ELF payloads match the 0.20.0 repository files byte for byte.
The original 4 MiB boot ROM SHA256 is unchanged:
655f6847d02b1b6043117c6570684548311c2d2489845cd49125c0fe173fe602.

VITASX2-0.21.0.vpk: 360416 bytes.
SHA256: 7660b8347bc656bdc9b0163301b450f99353ae6be3dd1e4dc7a5c2136907bb84.

## Device check

Install the VPK over 0.20.0. Expect SELFTEST 370/370 PASS and
IOP SELFTEST 48/48 PASS. Run CIRCLE, TRIANGLE, L and DOWN. DOWN should report
IOP SMOKE PASS and IOP SYSTEM SMOKE PASS (9 instructions, v0=00001235).
Exit using START and retain ux0:data/VITASX2/test-0.21.0.log.
Compare the EE benchmark with 0.20.0's 4.131 guest MIPS / 242067 us median.
No new device speed or game-compatibility claim is made.

## Scope

Adds selected IOP CP0, synchronous exceptions and JR/RFE return. IOP remains
independent: no IOP BIOS, IRQ controller, peripherals, SIF/DMA or EE scheduler.

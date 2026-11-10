# Validation of VITASX2 0.22.0

Source base: HNKONE/VITASX2 0.21.0 at 1df271e4b82db38b05f9dee40d735be96f3d77d6.
Prepared 2026-11-10. Version 0.22.0 has not been tested on a Vita yet.

## Supplied device log for 0.21.0

370/370 EE groups and 48/48 IOP groups match the saved host results.
All 17 ELF programs, EE boot ROM, IOP smoke and IOP system smoke passed.
No failure/cancellation/rejection messages. EE median 242194 us / 4.129 MIPS;
range 241833..242424 us / 4.125..4.135 MIPS. The median differs by -0.0524%
from 0.20.0, which does not demonstrate a material speed change.

## Local host validation

GCC 14.2, Debug, VITASX2_SANITIZERS=ON: all 28 CTest cases passed, including
370/370 EE groups, 72/72 IOP groups, three IOP smokes, two ROM file-I/O suites,
17 ELF programs, the EE benchmark and EE boot tests. IOP boot completed in
44 instructions, v0=00002469, one BEV exception through bfc00180 and JR/RFE return.

Command: ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --test-dir build-host --output-on-failure

AddressSanitizer and UBSan are enabled. LeakSanitizer is disabled locally due
to the ptrace environment. CI sanitizer settings are unchanged; remote results
are reported separately in the pull request.

## Vita package

Release cross-build with pinned VitaSDK 20261015.850.1 (GCC 15.2).
ZIP CRC valid. TITLE_ID=HNKVITA02; APP_VER=02.20. All 17 ELF payloads and the
EE boot ROM match the 0.21.0 VPK byte for byte. Both 4 MiB ROM entries match
their generated host files. IOP ROM SHA256:
7c95d00326a034140adb71a8037532de9ab15557f6904a57bd1c3711bc724648.
VPK size: 374334 bytes. VPK SHA256: 53bbf623bbd4085122bdb13e4f3f12fddad1d5082afb156bbf6d19936c8f4aed.

## Device check and scope

Install over 0.21.0; expect SELFTEST 370/370 PASS and IOP SELFTEST 72/72 PASS.
Run CIRCLE, TRIANGLE, L and DOWN. DOWN runs the two existing IOP smokes and the
new file-backed IOP BOOT ROM PASS. Exit with START and retain
ux0:data/VITASX2/test-0.22.0.log. Compare EE speed with 4.129 MIPS / 242194 us.

IOP ROM and CPU boot profile are independent of EE. No IOP BIOS compatibility,
IRX/HLE, devices, IRQ controller, SIF/DMA or EE scheduler is claimed.

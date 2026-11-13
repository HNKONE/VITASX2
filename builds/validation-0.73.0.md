# 0.73.0 development validation — 2026-11-13

Release and Debug ASan/UBSan each passed all 86 configured CTest cases without
failed, skipped or missing cases. The new mandatory branch/link regression
passed 37 groups, including 240 condition/displacement cases. Black-box report
coverage passed 54 checks. Existing OSD, scheduler/semaphore, EE/IOP/SIF/GIF
and compiled graphics tests remain enabled. Both host builds were warning-free.
Local LeakSanitizer was disabled for the workspace; CI keeps normal settings.

Both profiles rebuilt and qualified the unchanged Hello World source/Makefile
from the checksum-pinned PS2DEV 2.0.0 archive. Raw mode retains the original
SetupThread blocker after 11349 instructions. The explicit HLE bootstrap now
passes BAL in `_init` and reaches the original SIF0 CHCR read in sceSifInitCmd:
PC 00107c3c, opcode 8c420000, address 1000c000, 37217 instructions, 126 handled
services, six cache syncs. There are zero CPU exceptions and graphics writes;
main has not executed. An unimplemented device read is not changed to zero.

An additional independent checkpoint immediately after the original BAL/NOP
slot requires 36529 instructions, PC/RA 0011e378 and both counted trace entries.
The qualifier verifies `_init+8`, the actual opcode, CRT call order and the
original LUI/ORI/LW sequence at sceSifInitCmd+134. Checkpoint detail is included
in the uploaded provenance. Root/worker, all 18 semaphores, OSD, CP0, INTC,
timers, handlers and original guest-copied work hash fb32452b are checked exactly.

Core changes implement BLTZAL/BGEZAL/BLTZALL/BGEZALL with unconditional links
and correct likely annulment. JAL/JALR now share PCSX2's zero-extended 32-bit
virtual-link convention for KSEG aliases; independent upper 64 lanes remain.
Tests include backward/zero/extreme displacements, full 64-bit signs,
delay-slot exceptions/interrupts, preserved EPC/BD/link, branch-in-slot guards,
undefined source 31 rejection, JALR target/link overlap, zero destination and
step/run/budget equivalence with/without timers. No guest PC/opcode patch,
BIOS stub, new hardware register or compiler workaround is introduced.

Candidate publish remains false. Normal Vita ELF launch still uses raw mode;
this intermediate version does not request a physical device test. Branch
Actions independently rebuild the guest, execute both host/SDK profiles and
cross-build/check a VPK with application version 07.30. CI logs/reports and
package artifacts carry the actual results; the milestone publisher is skipped.

Contract and source references: [BRANCH_LINK](../docs/BRANCH_LINK.md).

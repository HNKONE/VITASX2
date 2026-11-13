# 0.76.0 development validation — 2026-11-13

Local Release and Debug ASan/UBSan each passed all 89 configured CTest cases
without failed, skipped or missing cases. New SIF register coverage passed 23
groups; black-box qualification passed 79 checks. Existing DMA/DMAC, INTC,
threads/semaphores, EE/IOP/SIF and compiled graphics checks remain mandatory.
Both builds were warning-free. Local LeakSanitizer was disabled for the
workspace; GitHub CI retains its normal settings.

Both profiles rebuilt the unchanged official PS2DEV 2.0.0 Hello World from the
checksum-pinned archive. Its normal bootstrap run now genuinely polls SMFLAG
for IOP CMDINIT: 50000 instructions, PC 001079b8, 1545 intercepted services,
1416 SIF reads/no writes, all three software registers and physical flags zero.
There are zero CPU exceptions, IRQ callbacks, graphics writes and DMA packets.
The baseline checks the original polling branch and bounded wait state.

A second mandatory SDK probe resumes that same ELF only after seven original
IOP fixture instructions post SMCOM 18000/SMFLAG 20000 through decoded stores.
The SDK itself reads SUBADDR and stores software SUBADDR 18000/MAINADDR 00124f40.
Its next actual blocker is CACHE 0x18 in sceSifWriteBackDCache: PC00107a18,
opcode bd180000, 50104 cumulative EE instructions, 104 resumed attempts,
1418 SIF reads/two writes. The qualifier independently matches the original
opcode, symbols and complete state. IOP has seven instructions/no exceptions;
there is no IOP runtime, DMA9 producer, SIFCMD server or RPC success claim.

Both SDK outcomes and the register-peer evidence are preserved in the existing
SDK provenance artifact. Original source/Makefile/ELF are unchanged; no host EE
PC/opcode or mailbox patch is applied. The original raw SetupThread 11349 and
BAL/NOP 36529 checkpoints remain required, as do exact root/worker, 18 semaphores,
OSD, timers/INTC/DMAC and work hash fb32452b.

Tests verify hardware/syscall bus identity, three independent software slots,
signed 32 and independent upper 64 returns, EE/IOP flag directionality, stale
ownership and process lifetime, invalid IDs/privilege/delay guards, custom
handler precedence and protected DMAC callback use. A decoded bilateral
EE/IOP handshake succeeds with either initial core and several runner budgets.

Candidate publication remains false: ordinary device ELF launch is raw and no
new physical Vita test is selected. Branch Actions independently run both host/
SDK profiles and cross-build/check the intermediate VPK (application 07.60).
Actual results are in CI reports/logs/artifacts; the milestone publisher is skipped.

Contract and references: [SIF_REGISTERS](../docs/SIF_REGISTERS.md).

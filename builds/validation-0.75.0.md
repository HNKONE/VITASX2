# 0.75.0 development validation — 2026-11-13

Local Release and Debug ASan/UBSan each passed all 88 configured CTest cases
without failed, skipped or missing cases. New mandatory DMAC coverage passed 36
groups; black-box qualification passed 70 checks. Existing SIF0 packet, EE branch,
INTC, scheduler/semaphore, IOP/SIF and compiled graphics coverage stays enabled.
Both builds were warning-free. Local LeakSanitizer was disabled for this
workspace; CI retains its normal settings.

Both profiles rebuilt the unchanged checksum-pinned PS2DEV 2.0.0 Hello World.
It now registers `_SifCmdIntHandler` and enables the channel 5 mask, then stops
at sceSifGetReg 122/SIF_SYSREG_SUBADDR: PC 001079b4, opcode 0000000c,
37265 instructions, 129 handled calls, six cache syncs and one syscall exception.
Main/graphics have not executed. Exact state requires one DMAC handler/update/
mask change, address 001087e0, GP 0012a270, arg 00125020, D_STAT 00200000,
pending 0 and zero IRQ/callback events. SIF0 remains armed 184 with no packets;
D_CTRL remains 0. There is no fabricated IOP-ready value or completed transfer.

The qualifier independently verifies the original AddDmacHandler/_EnableDmac/
sceSifGetReg stub opcodes, handler/GP/opaque-arg symbols, full queue/controller
state and prior real BAL/NOP checkpoint. Root/worker,18 semaphore records,
OSD, timers/INTC and work hash fb32452b remain checked. Raw SetupThread is still
11349 instructions. No guest source/PC/opcode patch is applied.

Tests deliver actual complete SIF0 packets into EE RAM and an actual GIF DMA
payload, then execute guest callbacks through the separate DMAC IP1 route.
They verify uncounted IRQ entry, selected DMAE/IE/EIE/IM1/EXL/ERL gates,
native Stop/Vector/BEV entry, preserved EPC/BD/BadVAddr, native acknowledgement
and ERET, and mixed INTC/DMAC/channel fallback without hidden acknowledgements.
HLE tests cover bounded ordered queues, masks and stale IDs, full 128-bit CPU
restoration, negative callback returns, mutations during callbacks, protected
return on exceptions, nested syscalls and process lifetime. An interrupt-safe
semaphore wake defers scheduling until the exact interrupted delay slot has
executed, including without a clock. Whole runs, small budgets and step agree.

Candidate publication remains false. Normal Vita ELF launch still uses the raw
legacy controller profile; this intermediate stage requests no physical device
test. Branch Actions independently run both host/SDK profiles and cross-build/
check the intermediate VPK (application 07.50). Reports/logs/package artifacts
carry actual CI results; the milestone publisher remains skipped.

Contract and references: [DMAC_INTERRUPTS](../docs/DMAC_INTERRUPTS.md).

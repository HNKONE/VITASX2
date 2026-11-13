# 0.74.0: bounded SIF0 receive device

Historical limit:0.75.0 adds separate DMAC interrupt routing and guest handlers,
then reaches sceSifGetReg. See [DMAC_INTERRUPTS](DMAC_INTERRUPTS.md).

The opt-in ELF bootstrap now owns an SIF0 channel 5 receiver. Its registers
hold state, start commands leave STR armed while waiting for input, and a
bounded packet API can deliver supplied payloads to EE RAM. No input bytes,
IOP-ready flags or completion events are synthesized to advance the SDK.
This is an explicit whole-packet laboratory seam; IOP DMA9/FIFO execution,
native DMAC interrupt delivery and SDK RPC/IOP startup remain unimplemented.

## Registers and ownership

| Register | Physical address | Selected behavior |
| --- | --- | --- |
| D5_CHCR | 1000c000 | Normal/destination-chain mode, TIE, STR and cached TAG |
| D5_MADR | 1000c010 | Aligned physical main-RAM destination |
| D5_QWC | 1000c020 | At most 1024 payload quadwords |
| D_CTRL | 1000e000 | Shared GIF/SIF0 DMAE bit only |
| D_STAT | 1000e010 | Shared channel 2/5 completion bits and mask commands |

Channel accesses are exact aligned 32-bit words, including unmapped KSEG0/1
aliases. Unknown registers, other widths and merge accesses remain rejected;
merge loads/stores cannot apply RAM read/modify/write semantics to the bus.
DMA destination fields are physical addresses, not CPU KSEG aliases; scratchpad,
SPR, MMIO, ROM, misalignment, wraparound and out-of-RAM transfers reject.

Normal start requires a nonzero programmed QWC and a complete RAM span. Chain
start requires QWC zero; preloaded/resumed chains are outside the selected
subset. DIR, ASP, TTE and interleave/reserved mode bits reject. An active channel
cannot be restarted or have MADR/QWC replaced. Explicit STR-clear stops it
without fabricating completion, retaining MADR/QWC for inspection/reprogramming.
Arming is allowed with DMAE clear; receiving is deferred until DMAE is enabled.

`DmacRegisters` is the shared control/status owner used by GIF and SIF0. The
bootstrap profile permits status bits 2/5 (W1C) and mask bits 18/21 (XOR commands).
Writing a mask does not create a completion flag, acknowledge another channel
or deliver an INTC interrupt. Other global commands are unsupported. The legacy
GIF-only profile keeps its prior strict contract: DMAE 0/1 and GIF W1C bit 2 only.
Existing raw compiled graphics retains that profile and its expected state.

Each bootstrap load allocates a fresh receiver and controller shared with its
GIF channel. Raw ELF loads do not attach SIF0. Rejected loads preserve the active
process and devices; accepted reload replaces them. CPU reset detaches the
process receiver, and session destruction restores the caller's prior receiver
and graphics attachments. Detached receivers and mismatched controllers cannot
deliver into the current CPU. The pre-existing SIF mailbox attachment is not
replaced by this change.

## Whole-packet transfer contract

`Sif0Dma::receive` accepts a vector of 128-bit quadwords from an explicit caller.
It requires the currently attached armed receiver, its matching GIF/controller
owner and DMAE enabled. A normal transfer consumes exactly programmed QWC data
quadwords. A destination chain consumes tag/payload quadwords with CNT(ID1)
and END(ID7); TIE plus an IRQ-tagged CNT may terminate early. IRQ without TIE
continues to END. The tag's upper 64 bits are discarded as alignment/junk data,
as in the pinned upstream receiver, and never enter guest memory.

CNTS(ID0) requires stall/D_STADR semantics and remains unsupported, as do
source-chain tags, PCE/reserved tag bits and SPR destinations. A valid complete
chain must terminate with no missing or trailing input. Limits are 64 tags,
1024 aggregate payload quadwords and 1088 total input quadwords. Zero-QWC END
is valid: it consumes an actual tag and can complete without writing RAM.

The receiver allocates bounded staging and validates every tag, payload length
and complete destination span before its first RAM write. A late malformed
destination leaves earlier payload bytes, channel/global registers and all
transfer counters unchanged. Overlapping valid destinations commit in stream
order. Accepted payloads copy all 128 bits in little-endian order, advance final
MADR, clear QWC/STR, retain the last cached tag and set shared D_STAT bit 5.
The device records one packet and exact tag/payload counts. No CPU instructions,
timer ticks, INTC latches or CP0 exception entries are invented by this host API.
Partial FIFO delivery, asynchronous scheduling and native DMAC IRQ entry are
future integration work; mask bits are observable state only at this stage.

## Selected syscall and SDK evidence

`sceSifSetDChain`(120) and the exact `isceSifSetDChain`(-120) now write 184 to
the attached channel's CHCR through the regular bus path. Both are void and
preserve both return-register lanes. A root process is required. The normal
variant rejects interrupt ownership; the negative variant works inside an
actual protected HLE callback. Existing custom handlers retain precedence.
Missing ownership, active-channel restart and common EXL/ERL/delay guards
retain native syscall exceptions with no partial device effect.

The unchanged checksum-pinned PS2DEV 2.0.0 Hello World now executes the original
LW at sceSifInitCmd+13c, observes CHCR zero, calls its original SetDChain stub
and arms 184. Its next stop is AddDmacHandler(18), PC 00108654, after 37235 counted
instructions and 127 handled calls, before main. The qualifier independently
checks the original LUI/ORI/LW sequence, both syscall stubs, handler argument
`_SifCmdIntHandler`, the channel 5 argument and the full device report.

Observed SIF0 has CHCR 00000184, MADR/QWC zero, one read/write/start, no stops,
no packets/tags/payload and D_CTRL/D_STAT zero. It is waiting, with no claimed
IOP communication or completed DMA. The original root/worker, 18 semaphores,
OSD, INTC, timers and work-window hash fb32452b remain checked. Raw SetupThread
still stops after 11349 instructions; the independent real BAL/NOP checkpoint
at 36529 instructions remains in provenance. Qualification adds `sif0_dma`
(null in raw mode), with explicit profile and `native_irq_routed:false`.

## Validation and references

The mandatory new host test covers 42 groups: normal/CNT/END/IRQ-tag transfers,
all 128 payload bits, exact boundaries/limits, malformed late packets, inactive
or disabled receivers, abort/rearm, lifetime guards, shared status/mask commands,
an actual GIF transfer sharing the controller, merge-bus rejection, real normal/interrupt
syscall execution and run/step/budget equivalence. Black-box checks validate
guest register loads, waiting state, raw unmapped accesses and report counters.

Primary behavioral references:

- [Pinned PCSX2 SIF0 receive/tag processing](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Sif0.cpp)
- [Pinned PCSX2 DMA definitions](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Dmac.h)
- [PS2SDK SIF command initialization](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/src/sifcmd.c)
- Pinned installed SDK headers `ee_regs.h`, `syscallnr.h`, `kernel.h` and its
  original sample ELF/disassembly; no SDK source/PC/opcode changes are applied.

There is no new physical Vita test. Normal device ELF launch remains raw;
the whole SDK is still blocked before main. CI builds/checks the intermediate
VPK with candidate publication disabled. DMAC handlers/IRQ routing and a native
IOP packet producer are the next integration work.

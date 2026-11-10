# Shared SIF mailbox and SBUS control in 0.30.0

This is the first optional bus shared by the EE and IOP lab cores. The same
SifRegisters object owns command/flag words, selected CTRL state and a queued
EE-to-IOP SBUS signal. CPU RAM, ROM and interrupt controllers remain separate.
No DMA, FIFO, PS1 reset mode, reverse IRQ, BIOS/IRX/HLE/RPC or hardware clock
scheduler is implemented here.

## Selected mapping

| Word | EE address | IOP address | EE write | IOP write |
|---|---|---|---|---|
| MSCOM | 1000f200 | 1d000000 | Assign command | Ignore |
| SMCOM | 1000f210 | 1d000010 | Unsupported | Assign response |
| MSFLG | 1000f220 | 1d000020 | OR selected bits | Clear selected bits |
| SMFLG | 1000f230 | 1d000030 | Clear selected bits | OR selected bits |
| CTRL | 1000f240 | 1d000040 | Assign bit 8 / signal bit 18 | Selected group control |

Both ports read the same four mailbox/flag words without consuming them. CTRL
has the different forced read bits described below. The exact
addresses also work through KSEG0/KSEG1: EE 9000f2xx/b000f2xx, IOP
9d0000xx/bd0000xx. Wider upstream mirrors and adjacent address holes are not
selected. Only aligned 4-byte transactions are supported. Invalid width,
address or unsupported write returns failure before register effects; read
failure preserves the caller's output. IOP MSCOM write-ignore follows the
pinned word handler. EE SMCOM stores are explicitly outside this lab subset;
the lab does not infer their hardware behavior from generic upstream stores.

## Attachment and resets

Each CPU can attach the same shared_ptr<SifRegisters>. Access is absent until
attached. A shared owner prevents dangling bus pointers when the host drops
its handle or one CPU detaches. Separate bus instances stay isolated. One bus
represents one EE/IOP pair; a queued signal is consumed by that IOP port.

CPU reset preserves the attachment and all bus words so that resetting one
processor cannot destroy its peer's command. The pending bridge signal also
survives CPU reset. Explicit bus reset clears all words, CTRL and the queue.
It does not clear a source already latched in the separate IOP INTC. This is a lab lifecycle choice; a complete
console reset sequence is not modeled. Mutations are single-threaded and not
thread-safe. The four words provide immediate visibility, not atomic host
thread synchronization or guest memory barriers.

The EE owner is placed after existing cold state, preserving the earlier
offsets of its hot registers/RAM pointer. SIF reads/writes are attempted only
after normal memory resolution fails. Test helpers restore prior attachments
on exit; automatic SIF testing allocates one 2 MiB IOP alongside the existing
EE, rather than another 32 MiB EE. No SIF work is added to the timed benchmark.

## CPU access rules

Guest EE LW/LWU retain sign/zero extension, writable r0 rules, high 64-bit GPR
lanes and address evaluation before repeated source/destination writes.
LWC1/SWC1 pass raw word bits. IOP LW/SW use their existing 32-bit rules.
Misaligned scalar accesses still raise real AdEL/AdES, with delay-slot EPC/BD.

Byte/halfword, merge and wide transactions are rejected before effects. In
particular, EE merge stores cannot apply RAM read/modify/write to flag commands.
Instruction fetch never consults SIF on either CPU. EE memory-map queries can
recognize these data words; ELF loading remains restricted to main RAM. IOP
mapped/writable_mapped continue to describe backing RAM/ROM, excluding MMIO.

Writes to flags alone generate no interrupt. In 0.25.0 the selected EE CTRL
command queues the SBUS source described below; IOP CTRL writes and CTRL reads
do not generate reverse or local IRQs. The existing INTC gates still apply.

## Selected CTRL and boundary delivery

EE reads return `raw | 0xf0000102`; IOP reads return `raw | 0xf0000002`.
Non-consuming reports expose raw CTRL separately. EE writes assign raw bit 8.
Writing EE bit 18 queues an IOP SBUS request. Other EE command bits are ignored,
except PS1 reset bit 19: any command containing it rejects before changing raw
CTRL or queueing a signal. This avoids a partially modeled machine/device reset.

IOP writes select `value & 0xf0`. If any selected bit is set, all selected bits
clear; otherwise they all set. This differs from independent bitwise XOR when
only some selected bits were already set. Values containing 0x20 or 0x80 first
replace raw bits 12..15 with 0x2000, preserving other raw fields. These are the
selected pinned PCSX2 word rules, without importing broader reset/device logic.

The queue is one coalescing notification, not a counter or DMA FIFO. At the
next advancing IOP step boundary, it is consumed into INTC source 1. STAT
therefore latches even while IRQ is masked. Existing I_MASK/I_CTRL/IEc/IM2 then
gate delivery, before instruction fetch. A zero budget or stopped CPU cannot
consume the queued signal. Detach preserves it until the port reconnects.

Once latched, IRQ remains an INTC matter: guest AND acknowledgement clears it;
a level left pending retriggers after RFE without another bridge notification.
A new EE signal after acknowledgement re-latches source 1, including inside a
handler. Bus reset drops a queued signal but does not acknowledge IOP STAT.
This is a boundary profile, not hardware latency or a common cycle scheduler.

## Original guest exchange

The EE program publishes command 12345678 in MSCOM and sets MSFLG bit 0. The
IOP program polls that flag, reads the command, adds one, writes 12345679 into
SMCOM, clears MSFLG and sets SMFLG. The EE polls SMFLG, reads the response and
clears SMFLG. Both programs reach the lab BREAK with v0=12345679.

The reproducible smoke uses three bounded host phases: EE 7 instructions,
IOP 11, then EE 6 more. Expected total EE=13, IOP=11; final MSFLG=SMFLG=0,
MSCOM=12345678, SMCOM=12345679, no exceptions or INTC requests. This phase
driver is a test fixture, not the future cycle/event scheduler.

The independent polling test also starts IOP first and interleaves one step
per core, confirming progress through real guest polling loops. Its counts
depend on that test ordering and are not a hardware timing reference.

Automatic/CROSS tests expect SIF SELFTEST 64/64 PASS, separately from EE's 370
and IOP's 168 groups. Groups cover ports/aliases, boundaries, widths, all 65536
low-word flag commands, lifetimes/reset, CPU loads/stores, faults, slots,
zero work and chunks 1..16, interleaving and verifier negative controls.
The 24 additional CTRL/SBUS groups cover reads/writes, grouped bits, atomic
rejection, queue ownership, all IRQ gates, RAM/ROM handlers, delay slots, repeated
requests, budgets 0..32 and verifier negatives. CTest has 39 cases. DOWN appends
SIF SMOKE PASS and SIF IRQ SMOKE PASS after the six IOP smokes and bundled IOP ELF.

```sh
build-host/vitasx2_host --sif-selftest
build-host/vitasx2_host --sif-smoke
build-host/vitasx2_host --sif-irq-smoke
```

## Primary references

Separately implemented from selected behavior in PCSX2 revision
8253ca6ca3508347b09bae31112be734214127b6:

- [Hw.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.h): EE word addresses/names.
- [HwWrite.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwWrite.cpp): selected EE command/flag writes.
- [IopMem.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.cpp): IOP word views and complementary command/flag writes.

Only the five exact words above are selected. No additional upstream function,
DMA code or proprietary firmware is imported. Programs and test vectors are
original. Passing the exchange is not a BIOS or game-compatibility verdict.

## Original IRQ-driven exchange

The new smoke first executes 8 IOP setup instructions to enable source 1 and
IRQ entry. EE then executes 9 instructions, publishing 12345678 and writing
CTRL bit 18. The IOP accepts one SBUS IRQ. Its RAM handler reads the command,
writes reply 12345679, updates flags, acknowledges I_STAT and returns through
JR/RFE. The interrupted IOP instruction sets a marker. Finally EE reads the
reply and clears its flag. The host phases are bounded test scheduling only.

Expected totals: EE=15, IOP=22 guest instructions plus one IRQ-entry step.
Both v0=12345679, EE fault PC=00100038, IOP fault PC=00010024. IOP has one event,
last Cause=400, live Cause=0, EPC=00010020, Status=401, STAT=0, MASK=2, I_CTRL=1.
MSCOM=12345678, SMCOM=12345679, both flags and raw SIF CTRL are zero, queue empty.
The verifier checks the interrupted marker, controller, event, counts, PCs and
bus state. No host-side payload copying substitutes for guest instructions.

Additional CTRL references at the same pinned revision are HwRead.cpp (EE read
mask), HwWrite.cpp (bit 8, SBUS source 1 and PS1 reset boundary), IopMem.cpp (IOP
read mask and grouped control writes), and IopIrq.cpp (INTC latch). Queued
handoff is separately implemented for this single-threaded lab; it does not
import the upstream scheduler or claim its exact timing.


## Joint execution in 0.27.0

CooperativeRunner now alternates runnable cores without a phase script. The
original phase smokes remain unchanged. The new joint IRQ IOP program waits
in a guest BEQ/NOP loop until its handler has produced v0, so either core can
start. With EE first: polling EE=22 / IOP=17 guest instructions; IRQ EE=24 /
IOP=24 plus one IRQ-entry attempt. Both exchanges return 12345679 with empty
flags/queue. Counts are deterministic for this work ordering, not hardware
timing. The IOP-first IRQ test legitimately enters before a delay slot and
retains Cause.BD after acknowledgement; the verifier checks that history.

16 additional groups bring SIF to 64. They check work ceilings, fairness,
completion, fault/cancel propagation, chunk equivalence for both starting cores,
public step equivalence and queued signals while a peer is stopped.
DOWN and --sif-runner-smoke append SIF RUNNER POLL PASS, SIF RUNNER IRQ PASS
and SIF RUNNER SMOKE PASS. See COOPERATIVE_RUNNER.md for execution policy.

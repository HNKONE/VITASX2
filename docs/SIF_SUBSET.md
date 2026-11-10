# Shared SIF word mailbox in 0.24.0

This is the first optional bus shared by the EE and IOP lab cores. The same
SifRegisters object owns four 32-bit words. CPU RAM, ROM and interrupt
controllers remain separate. No DMA, FIFO, SIF CTRL, SBUS interrupt routing,
BIOS/IRX/HLE/RPC or hardware clock scheduler is implemented here.

## Selected mapping

| Word | EE address | IOP address | EE write | IOP write |
|---|---|---|---|---|
| MSCOM | 1000f200 | 1d000000 | Assign command | Ignore |
| SMCOM | 1000f210 | 1d000010 | Unsupported | Assign response |
| MSFLG | 1000f220 | 1d000020 | OR selected bits | Clear selected bits |
| SMFLG | 1000f230 | 1d000030 | Clear selected bits | OR selected bits |

Both ports read the same four words without consuming them. The exact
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
its handle or one CPU detaches. Separate bus instances stay isolated.

CPU reset preserves the attachment and all bus words so that resetting one
processor cannot destroy its peer's command. The host explicitly calls bus
reset to clear all four words. This is a lab lifecycle choice; a complete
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

Writes to flags alone generate no interrupt. SIF CTRL and actual SBUS source
routing are separate hardware functions and remain unmapped. The existing
INTC/IRQ models retain their behavior without fake mailbox notifications.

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

Automatic/CROSS tests expect SIF SELFTEST 24/24 PASS, separately from EE's 370
and IOP's 96 groups. Groups cover ports/aliases, boundaries, widths, all 65536
low-word flag commands, lifetimes/reset, CPU loads/stores, faults, slots,
zero work and chunks 1..16, interleaving and verifier negative controls.
CTest has 31 cases. DOWN appends SIF SMOKE PASS after the four IOP smokes.

```sh
build-host/vitasx2_host --sif-selftest
build-host/vitasx2_host --sif-smoke
```

## Primary references

Separately implemented from selected behavior in PCSX2 revision
8253ca6ca3508347b09bae31112be734214127b6:

- [Hw.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.h): EE word addresses/names.
- [HwWrite.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwWrite.cpp): selected EE command/flag writes.
- [IopMem.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.cpp): IOP word views and complementary command/flag writes.

Only the four exact words above are selected. No additional upstream function,
DMA code or proprietary firmware is imported. Programs and test vectors are
original. Passing the exchange is not a BIOS or game-compatibility verdict.

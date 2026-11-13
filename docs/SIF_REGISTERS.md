# 0.76.0: SIF register services and a decoded IOP peer

The historical CACHE stop below is advanced in [0.77.0](EE_CACHE_HIT.md):
coherent hit maintenance now reaches the genuine sceSifSetDma syscall.

The bootstrap implements `sceSifSetReg`(121) and `sceSifGetReg`(122).
Physical EE/IOP mailboxes and the kernel's three software registers are separate
state. All begin at zero in a fresh bootstrap process; no IOP-ready flag,
receive address or RPC-initialized response is invented.

| Register ID | Meaning | Selected access |
| --- | --- | --- |
| 1 | MAINADDR / MSCOM | Read; EE store replaces the word |
| 2 | SUBADDR / SMCOM | Read; writes belong to IOP |
| 3 | MSFLAG | Read; EE writes OR selected bits |
| 4 | SMFLAG | Read; EE writes clear selected bits |
| 80000000 | Cached software SUBADDR | Read/write independent 32-bit word |
| 80000001 | Software MAINADDR | Read/write independent 32-bit word |
| 80000002 | Software RPCINIT | Read/write independent 32-bit word |

Hardware IDs use the existing `SifRegisters` bus through ordinary CPU reads/
writes. IOP MMIO, EE MMIO and syscall views therefore observe the same words
and flag commands. Software IDs are three bounded process-owned values and
never dereference their opaque contents. In particular, cached SUBADDR does
not silently become live SMCOM. Getter results sign-extend 32 bits into low 64
v0; the selected setter returns zero. Independent upper 64 v0 lanes survive.

A root and its exact bound bridge are required. Unknown IDs, EE writes to
IOP-owned SMCOM, a detached/replaced bridge and common HLE privilege/delay
guards retain a native syscall exception before counters/state change.
Unsupported IDs cannot alias CTRL, a guest pointer or a larger software bank.
Positive guest syscall overrides retain precedence. These nonblocking services
can also run inside the existing protected DMAC callback; their shared bus/
software effects persist after CPU context restoration.

Bootstrap ELF loads create a fresh bridge and software bank. Rejected reloads
preserve both; accepted reloads replace them. Session exit restores the caller's
prior bridge. Raw sessions preserve an explicitly attached caller bridge but
do not enable HLE services. A CPU-only reset retains the pre-existing shared
hardware-bus convention while detaching its process kernel. An IOP sharing a
previous process's bridge must be explicitly rebound after an accepted reload.

Qualification adds `sif_registers` (null in raw mode): bound status, HLE read/
write counters, last ID, all three software values and non-consuming physical
mailbox/flag/control/notification state. Reporting does not consume an IOP IRQ
notification or increment service-read counters.

## Unchanged SDK, absent and responding peer

The pinned original Hello World now reaches its actual SIFCMD polling loop.
With no IOP peer, qualification deliberately observes 50000 instructions:
PC 001079b8, 1545 handled services, 1416 SIF reads and zero writes. All software
registers and mailboxes/flags remain zero. The original branch at
sceSifInitCmd+194 returns to SIF_REG_SMFLAG until CMDINIT(bit17) arrives.
There are no CPU exceptions, IRQ callbacks, graphics writes or DMA packets.
This is a bounded observation of guest waiting, not a fabricated blocked syscall.

A separate required SDK check resumes that same unmodified ELF after seven
original fixture instructions execute on `IopCpu`. Decoded IOP stores post
SMCOM 18000 and SMFLAG 20000 through the shared physical bridge. The host writes
the fixture into IOP RAM; it never writes those mailbox values or changes an EE
PC/opcode. SDK code then exits its polling loop, reads SUBADDR and writes its
own software SUBADDR 18000/MAINADDR 00124f40, leaving RPCINIT zero.

The next real stop is unsupported `CACHE 0x18`, opcode bd180000, at 00107a18
(`sceSifWriteBackDCache+38`). EE has executed 50104 cumulative instructions;
the resumed qualification phase has 104 attempts. The report entry is the
saved resume PC 001079b8, not a newly loaded executable. SIF counters are 1418
reads/two writes; native IRQ events and DMA packet counts remain zero.
The qualifier matches this state and original opcode/SDK symbols independently.

The fixture is a register peer, not an IOP runtime, DMA9 producer, SIFCMD server
or RPC implementation. Main remains unreached. Both absent-peer and responding-
peer results, plus IOP instruction/exception counts, are included in the existing
uploaded SDK provenance. Earlier raw SetupThread and real BAL/NOP checks remain.

## Validation and references

The new mandatory host test covers 23 groups: independent banks, signed/upper
return lanes, physical/software ID boundaries, decoded IOP loads/stores,
directional OR/W1C flags, native failure/guard/override behavior, a real DMAC
callback, reset/reload ownership and step/run/budget equivalence. A bilateral
EE-syscall/IOP-instruction handshake completes with either core first and across
multiple cooperative runner budgets. It is not a claimed hardware cycle ratio.

- [PS2SDK register IDs and software-bank distinction](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/include/sifdma.h)
- [Original SDK initialization and CMDINIT loop](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/src/sifcmd.c)
- [Selected syscall integer return ABI](https://github.com/jpd002/Play-/blob/master/Source/ee/PS2OS.cpp)
- Pinned installed headers and unchanged sample ELF/disassembly. Existing
  `SifRegisters` MMIO semantics and its prior independent tests are retained.

No manual Vita test is requested. Normal Vita ELF launch remains raw. CI
cross-builds/checks the intermediate VPK with candidate publication disabled.
The next instruction boundary is CACHE 0x18; native IOP DMA production remains
further integration work.


[0.78.0](SIF_DMA_SUBMISSION.md) adds a separate bounded transport for actual
SIF DMA descriptors/bytes. It shares this bridge identity but does not alter
mailbox ownership or synthesize command/RPC readiness.

# Independent IOP lab in 0.36.0

IopCpu is a new, separately written 32-bit processor subset with its own RAM.
It can optionally share word SIF registers and an EE-to-IOP SBUS signal; the CPUs
can now alternate through a bounded cooperative runner. Hardware cycle/event
scheduling is not implemented. It does not boot
an IOP BIOS, load IRX modules or implement a complete R3000A system. The existing
EE class, 370 EE groups, benchmark and 17 ELF programs retain their behavior.

## State and memory

There are 32 unsigned 32-bit GPRs, separate 32-bit HI/LO, PC/next-PC, a pending
branch-slot flag, an instruction count and diagnostic stop/fault records. r0 is
zero before/after instruction execution. Reset clears this state and its own
2 MiB RAM plus the selected 4 KiB local page, and selects lab entry 0x00010000. This is a test reset, not the real
IOP reset vector/status sequence. The selected CP0 state and last-event snapshot
are also cleared; exception mode returns to diagnostic stop and PRId reads 0x1f.
An installed ROM survives this reset. The separate `reset_boot()` requires ROM
and selects PC=bfc00000, next-PC=bfc00004, Status=00400000 and vector mode,
after clearing CPU/RAM. Without ROM it rejects without any state mutation.
This is a selected CPU reset profile, without device reset or cache behavior.

| Virtual window | Backing |
|---|---|
| `00000000–007fffff` | Four mirrors of the same 2 MiB RAM |
| `80000000–807fffff` | KSEG0 views of those four mirrors |
| `a0000000–a07fffff` | KSEG1 views of those four mirrors |
| `1f800000–1f800fff`, `9f800000–9f800fff`, `bf800000–bf800fff` | Shared views of one 4 KiB local page |
| `1fc00000–1fffffff` | Installed 4 MiB read-only ROM |
| `9fc00000–9fffffff`, `bfc00000–bfffffff` | The same ROM through KSEG0/KSEG1 |
| Other addresses | Explicit address-error stop |

Both instruction fetch and data use these windows. No blanket masking of other
address regions is performed. Only the selected word INTC ports and attached SIF words are mapped as MMIO. ROM is
readable only while explicitly installed; absent ROM never aliases RAM or reads zero. Host RAM spans must fit one 2 MiB
backing bank; spans across a mirror edge reject atomically. Separate aligned
guest fetches can wrap into the next mirror. Host debug reads/writes support
1/2/4 bytes and little-endian values; host unaligned spans inside a bank are
allowed. Guest scalar halfword/word/fetch alignment is checked before memory effects.
Merge operations instead select an aligned backing word using address & ~3.

IOP allocation is 2 MiB in addition to the existing EE RAM, not another 32 MiB
EE instance. It is created only for IOP tests/smoke, then released. The suite
checks that IOP operations do not change the existing EE state and RAM markers.
No IOP work or allocation is added to the timed EE benchmark. An optional
4 MiB owned ROM allocation is scoped to IOP tests/smoke. The lab does not yet
share an immutable BIOS backing with EE, unlike the full PCSX2 bus.

## Selected 61 forms

| Category | Forms |
|---|---|
| Nontrapping ALU/immediate | ADDU, SUBU, AND, OR, XOR, NOR, SLT, SLTU, ADDIU, SLTI, SLTIU, ANDI, ORI, XORI, LUI |
| Shifts | SLL, SRL, SRA, SLLV, SRLV, SRAV |
| HI/LO | MFHI, MTHI, MFLO, MTLO, MULT, MULTU, DIV, DIVU |
| Branch/link | J, JAL, JR, JALR, BEQ, BNE, BLEZ, BGTZ, BLTZ, BGEZ, BLTZAL, BGEZAL |
| Scalar memory | LB, LBU, LH, LHU, LW, SB, SH, SW |
| Backing-memory byte merges | LWL, LWR, SWL, SWR |
| Checked arithmetic / syscall | ADD, ADDI, SUB, SYSCALL |
| Selected CP0 | MFC0, MTC0, RFE |
| Lab completion | BREAK |

Arithmetic wraps at 32 bits where defined for these nontrapping forms. Variable
shifts use the low five count bits; arithmetic right shift uses explicit sign
fill. Multiplication retains the full 64-bit product in HI/LO. Division handles
zero divisors and signed INT_MIN/-1 without host overflow. No multiply/divide
pipeline latency is modeled. Canonical reserved fields are checked before writes.

Loads become visible immediately in the selected PCSX2-style interpreter
profile. **Hardware load-delay/load-use latency is not modeled.** This must not
be presented as cycle-accurate PS1/IOP behavior. The load-unit group explicitly checks
the selected immediate visibility. Neither it nor the smoke is a hardware timing test.

Taken and untaken ordinary branches both have one delay slot; there are no
branch-likely forms. Links use the branch address plus eight, including untaken
REGIMM link forms. Jump source values are captured before a JALR link write,
including rd=rs. A branch inside a delay slot rejects without a nested link or
target. Work budgets preserve pending branch state between calls.

## CP0 and exceptions

MFC0 reads indices 8 (BadVAddr), 12 (Status), 13 (Cause), 14 (EPC), and 15
(constant PRId=0x1f). MTC0 writes only Status and EPC. Other indices, writes
to Cause/BadVAddr/PRId, CFC0/CTC0 and nonzero transfer low fields reject before
state writes. Status stores raw bits. IEc/IM2 now gate the selected INTC line;
privilege checks, cache isolation and coprocessor-enable gating are not implemented.

SYSCALL (including its software code field) raises ExcCode 8. ADD/ADDI/SUB use
signed 64-bit intermediates and raise ExcCode 12 on 32-bit overflow without
writing a destination, including r0. Misaligned instruction fetches and data
loads raise AdEL=4; misaligned stores raise AdES=5. BadVAddr changes only for
these alignment exceptions. Fetch faults count no instruction; each run budget
bounds step attempts, so vector dispatch cannot create an unbounded work loop.

Entry records EPC=the faulting instruction, or its branch address with Cause.BD
for a delay-slot fault, and discards the pending branch target. A non-slot entry
clears old BD. The KU/IE stack is pushed as `(Status & ~0x3f) | ((Status & 0xf) << 2)`.
Nested entries push again and overwrite EPC; there is no EE-style EXL/ERL gate.
The separate last-event snapshot remains intact when a handler edits CP0.

`ExceptionMode::Stop` is the reset default and records CP0 while stopping with
`Stop::Exception` or `Stop::AddressError`. `ExceptionMode::Vector` redirects to
0x80000080, or BEV 0xbfc00180. Installed ROM can contain the BEV handler.
Without ROM a BEV dispatch records one event, then stops on the unmapped
fetch without inventing another exception. RFE only pops the low KU/IE fields; it does not change PC.
The conventional return is MFC0 EPC, adjust the return address as appropriate,
JR, RFE in the delay slot. A BD handler must account for both branch and slot;
the delay tests explicitly skip both to verify that the original target is discarded.

BREAK remains a diagnostic completion convention, even in vector mode; real
breakpoint exceptions are not supported. Unmapped ROM/MMIO and unknown forms
stop explicitly without fabricating CP0 exceptions. COP2, LWL/LWR/SWL/SWR,
Other IRQ lines, caches, privilege enforcement, device timing, DMA, SIF CTRL/RPC, GTE, HLE/IRX hooks
and EE scheduling are not implemented. Host mutation is not thread-safe.

## Read-only ROM and boot fixture

`load_rom` requires exactly 4 MiB of non-null input and copies it into owned
storage before replacing the previous image. Rejection leaves CPU, RAM and ROM
unchanged. `load_rom_file(IopCpu&, ...)` uses the same exact-size, complete-read
checks as EE, with no state change on file errors. `clear_rom` unmaps all aliases.
`mapped` includes RAM and installed ROM; `writable_mapped` includes RAM only.
Host writes and guest aligned SB/SH/SW to ROM reject before effects. These stops
are diagnostic lab boundaries, not invented AdES/bus exceptions. Real alignment
faults still record AdEL/AdES before memory access, including r0 and delay slots.

ROM spans may not cross a region edge. After the final word in the 9fc alias,
PC=a0000000 legitimately fetches RAM; after the other two aliases it is unmapped.
Fake aliases, unsupported widths and oversized spans reject. Byte-merge
loads are now supported as described below; merge stores to ROM still reject.

`tools/make_iop_boot_rom.py` generates an original 4 MiB image, independently
matched by the CPU fixture/verifier. It starts at bfc00000, copies four words
from ROM offset 100 to IOP RAM 10000, enters that RAM program, dispatches SYSCALL
to ROM bfc00180, then returns via JR/RFE and reaches the lab BREAK. Expected:
44 instructions, fault PC=0001000c, v0=00002469, a0/Cause=00000020,
Status=00400000, EPC=00010004, one dispatched exception. RAM contents, PC flow,
copy-loop registers and ROM presence are also checked, including negative controls.
It contains no Sony firmware and does not establish BIOS compatibility.

## Selected word INTC and IRQ profile

| Register | Physical address | Selected word behavior |
|---|---|---|
| I_STAT | 1f801070 | Read latched bits; write `STAT &= value` |
| I_MASK | 1f801074 | Read/write full 32-bit mask by assignment |
| I_CTRL | 1f801078 | Write full word; guest read returns it and clears it |

The three registers are also visible through 9f80xxxx / bf80xxxx aliases.
Only exact aligned 32-bit accesses are implemented. Byte/halfword, merge and
unsupported widths stop before device effects; misaligned LW/SW retain real
AdEL/AdES. Register holes and fake aliases do not become RAM. `mapped` and
`writable_mapped` describe backing memory only, excluding these MMIO registers.
Instruction fetch always uses backing memory and cannot consume I_CTRL.

Host `read` is a non-consuming inspector, including I_CTRL; `bus_read` applies
bus side effects and is used by guest loads. A guest LW to r0 still consumes
I_CTRL. Non-consuming getters expose STAT/MASK/CTRL for reporting and verifiers.
Lab and boot resets clear all three registers and the raw interrupt line.

`request_intc(bit)` latches a synthetic bit 0..31; repeated requests coalesce,
and invalid indices reject. CTRL is enabled by any nonzero stored word in this
selected upstream-style profile. The raw line requires nonzero CTRL and overlap
between STAT/MASK. It owns Cause.IP2 (bit 10), refreshed on controller changes
and step boundaries, independently of IEc. I_STAT acknowledgement is pure AND;
the lab has no peripheral sources that synthesize new requests on acknowledgement.

Delivery additionally requires Status.IEc (bit 0) and IM2 (bit 10). IRQ entry
precedes instruction fetch, consumes one bounded step attempt, and counts no
guest instruction. It raises ExcCode=0 at 80000080 or BEV bfc00180, with precise
EPC/BD and the R3000A KU/IE stack. IEc is cleared on entry. A level left pending
retriggers after RFE; acknowledging STAT or consuming CTRL deasserts live IP2.
The immutable event snapshot retains its original Cause after live Cause changes.
An IRQ before a delay slot records the branch EPC; a conventional return replays
that branch. Activation in a completed slot delivers at the target without BD.

This is instruction-boundary behavior, not the upstream event scheduler or
hardware latency. No software IRQ dispatch, real source routing, DMA/SIF, device
timing or EE synchronization is added. The registers/handlers are separately
implemented; the pinned PCSX2 all-ones compatibility latch is outside this pure
synthetic-source profile.

## Checks and controls

EE keeps `SELFTEST 370/370 PASS`. Automatic/CROSS tests additionally expect the
separate `IOP SELFTEST 168/168 PASS`. The first 24 groups cover RAM reset/mirrors/bounds,
ALU aliases, shift counts 0–255, multiply/divide edges, HI/LO, loads/stores,
branch/link/slot rules, zero-register faults, unsupported encodings, budgets,
mirror fetch, EE isolation and verifier negative controls. Another 24 groups cover CP0, all 64 RFE stack values, exceptions, precise
slot handling, nested entry, aliases, work budgets and verifier negative controls.
A further 24 groups cover ROM aliases, boundaries, protection, ownership,
reset profiles, ROM handlers, budgets 1..48 and boot-verifier negative controls.
Another 24 groups cover INTC word rules, all low-half STAT/MASK commands,
CTRL read effects, IRQ gates, precise slots, handlers, bounded retriggering,
step/budget equivalence and verifier negative controls.
The merge, local-page and ELF additions bring IOP to 168 groups. The SIF suite has
64 separate groups; total CTest cases are 46, including shared
mailbox/IRQ exchanges and ROM file I/O.

Press DOWN for the original compiled-in IOP smoke, with no BIOS or external file.
It sums 1–100, stores 5050 in IOP RAM at 0x300, reads it through byte/half/word
loads and stops. Expect `IOP SMOKE PASS`, 409 instructions, fault PC=00010030,
v0=000013ba, a0=000000bb and HI=LO=0. The verifier also checks RAM and PC/next-PC.
The same result is tested across one-instruction budgets. This is separate from
TRIANGLE's 17 EE ELF programs; SQUARE remains an EE ELF loader.

DOWN then runs `IOP SYSTEM SMOKE PASS`: 9 instructions, fault PC=0001000c,
v0=00001235, a0/Cause=00000020, Status=1, EPC=00010004 and one dispatched
exception through RAM vector 80000080. It returns through JR/RFE and stops at BREAK.

Finally DOWN reads `app0:iop_boot.rom` from the VPK and runs the 44-instruction
boot fixture above. Expect `IOP ROM FILE loaded` followed by `IOP BOOT ROM PASS`.

DOWN then runs `IOP IRQ SMOKE PASS`: 16 instructions, fault PC=00010024,
v0=00003579, a0/last-event Cause=00000400, live Cause=0 after acknowledgement,
Status=00000401, EPC=00010020, one event, STAT=0, MASK=4, CTRL=1, no pending IRQ.
The RAM program enables mask/control/Status; a synthetic request enters a RAM
handler, clears STAT through guest SW and returns with JR/RFE before the next
program instruction. The verifier checks controller, CPU and event state.

```sh
build-host/vitasx2_host --iop-selftest
build-host/vitasx2_host --iop-smoke
build-host/vitasx2_host --iop-system-smoke
build-host/vitasx2_host --iop-interrupt-smoke
build-host/vitasx2_host --iop-boot-smoke
build-host/vitasx2_host --iop-boot-file-check build-host/iop_boot.rom
```

## Primary references

The design was checked against PCSX2 revision
8253ca6ca3508347b09bae31112be734214127b6:

- [R3000AOpcodeTables.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000AOpcodeTables.cpp): instruction slots, arithmetic, division boundaries and immediate load transfers.
- [R3000AInterpreter.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000AInterpreter.cpp): branch/link forms; its event scheduling and IRX/debug hooks are omitted.
- [IopMem.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.cpp) and [IopMem.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.h): mirrored 2 MiB RAM and read-only main ROM mapping; other BIOS ROM regions/devices are omitted.
- [R3000A.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000A.cpp): selected PC/Status/PRId reset values, exception vectors and KU/IE stack; device reset is omitted.

No additional upstream functions are mechanically imported. The lab's stricter
unknown-memory/encoding stops and omitted operations are deliberate boundaries,
not claims that the original hardware lacks them. No PS2 BIOS or game data is used.

CP0 transfers/RFE, vectors and stack entry are separately implemented with the
pinned sources as references. The lab additionally checks arithmetic overflow,
alignment and precise non-slot BD clearing; the selected upstream interpreter
is not used as an oracle for every hardware exception edge. No new upstream
function is mechanically imported.

The 0.23.0 INTC design also uses pinned `IopHw.h` addresses,
`ps2/Iop/IopHwRead.cpp` CTRL read behavior, `ps2/Iop/IopHwWrite.cpp` selected
AND/assignment semantics, and `IopIrq.cpp` latching. `R3000A.cpp` informs the
controller-enabled/pending test, vectors and KU/IE stack. The lab explicitly
models one IP2 line with IEc/IM2 gates and instruction-boundary timing, rather
than importing the upstream scheduler or compatibility side effects.

In 0.24.0 an optional shared SifRegisters attachment connects the selected four
word mailbox/flag registers to EE; see SIF_SUBSET.md. The IOP backing-memory
fetch path never resolves SIF, so mailbox data cannot execute as instructions.
The attachment survives IOP reset. The bus has a separate explicit reset. Version 0.25.0 adds selected SIF CTRL
and one queued SBUS signal into IOP source 1. DMA remains unsupported; unrelated
IOP devices stay unmapped.
DOWN also runs the shared EE/IOP SIF smoke after the six IOP-only smokes.

In 0.25.0 IOP step admits a pending SIF SBUS notification before checking IRQ
and fetching an instruction. Zero budgets/stopped CPUs leave it queued. CTRL
read masks/group operations and the two SIF exchanges are in SIF_SUBSET.md.
DOWN adds SIF IRQ SMOKE PASS: EE 15 instructions, IOP 22, one acknowledged IRQ,
both results 12345679. Original 96 IOP-only groups remain separately reported.


## IOP merge operations in 0.26.0

LWL/LWR select the word at effective_address & ~3, routing bytes into the
high/low part of the existing destination without sign extension. SWL/SWR
replace the corresponding RAM bytes and preserve the rest of that word.
All shifts are unsigned with counts 0..24. The effective address and old
register are captured before destination writes, including rs=rt. r0 loads
still validate/read the backing; r0 stores supply zero bytes. These operations
accept any byte offset and do not raise an alignment exception.

Loads support RAM mirrors, the selected local page and installed read-only ROM through their existing
physical/KSEG aliases. Stores preflight a full writable main/local RAM word. MMIO is
excluded before reading: merging cannot consume I_CTRL, acknowledge I_STAT,
modify SIF command flags or synthesize an interrupt. This restriction is a lab
boundary; it does not claim upstream device behavior for partial operations.
Unmapped backing stops with AddressError at the original effective address,
records diagnostic fault_delay in a slot, and leaves CP0/exception_count alone.
Scalar LW/SW alignment exceptions are unchanged. A pair is two instructions:
its first completed access remains committed if the second faults. Each access
must fit one backing bank, but separate accesses can cross a RAM mirror edge.

The existing immediate-load profile also applies to LWL/LWR; no hardware
load-delay or cycle accuracy is claimed. Work budgets and public step preserve
the same results, including operations executed in a branch delay slot.

24 new IOP groups (120 total) cover all offsets, a separate byte-routing oracle,
every 8-bit lane value, RAM/ROM aliases and edges, signed immediates/wrap, r0,
repeated registers, pairs in either order, partial completion, MMIO isolation,
delay slots, zero/stopped work, budgets 1..24 and verifier negative controls.
The 370 EE and 64 SIF groups remain separate. CTest now has 46 cases.

DOWN and --iop-merge-smoke run an original 18-instruction unaligned copy.
Expected IOP MERGE SMOKE PASS, PC=00010044, v0=v1=89abcdef, a0=0,
no exception or IRQ. Guarded RAM words: 300=abcdefa5, 304=5a5a5a89,
404=abcdef44, 408=55667789. The smoke writes and reads a straddling word in
both instruction orders, without host copying the result.

Primary reference: [R3000AOpcodeTables.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000AOpcodeTables.cpp),
psxLWL/psxLWR/psxSWL/psxSWR and opcode table at the pinned revision.
The implementation is separate; no new upstream functions are extracted.


## Cooperative execution in 0.27.0

CooperativeRunner can run EE/IOP in alternating one-attempt turns. IRQ entry
consumes a work attempt without increasing IOP.instructions. Budget state is
runnable on the next turn; BREAK is lab completion and is never automatically
woken. Fault/cancel in either core blocks further execution of both. A queued
SIF signal still follows the existing IOP step-boundary rules, even if IOP is
skipped after BREAK. Explicit reset can make that core runnable again.

The joint IRQ fixture waits in a guest loop until the handler replies, then
sets its interrupted marker and completes. EE-first output: EE=24 and IOP=24
instructions, IOP work=25, one event, EPC=00010020, fault PC=0001002c.
IOP-first may enter before a delay slot; live Cause.BD is retained while IP2
clears. No CPU exception semantics were changed for the runner.
See COOPERATIVE_RUNNER.md. This is work scheduling, not PS2 clock accuracy.


## Local memory page in 0.28.0

The 4 KiB page at 1f800000..1f800fff is now independently backed, with the
existing strict physical/KSEG0/KSEG1 alias rules. Host 1/2/4-byte access, guest
scalar/merge operations and the selected interpreter fetch path use it. Spans
must fit the page; no mirror or fall-through into other hardware pages occurs.
Local access never reads consuming INTC ports or SIF commands. CPU reset clears
it; ROM installation/clear preserves it; successful boot reset clears it and
absent-ROM rejection preserves it. This remains a lab reset policy.

24 added groups cover all byte values and aliases, bounds/oversized spans,
endianness, scalar signs/r0/repeated registers, alignment EPC/BD, byte-merge
oracle and both pair orders, partial completion at page edges, RAM/ROM/bus
isolation, reset/ROM ownership, fetch boundaries, a local stack guest function,
IRQ handler stack saves, work budgets and verifier negatives. Total IOP is now 168 after the 0.29.0 ELF groups.

DOWN/--iop-local-smoke expect IOP LOCAL SMOKE PASS: 16 instructions,
fault PC=00010028, v0=12345679, a0=1234, SP=1f800ff0, RA=00010020.
See IOP_LOCAL_PAGE.md for the selected upstream source path and limitations.


## Static IOP ELF programs in 0.29.0

The overloaded load_elf/load_elf_file accept a strict standalone MIPS-I/O32
ET_EXEC subset, not EE ELFs, dynamic images or IRX. All loads must fit main
RAM, excluding local page/ROM/MMIO. Overlap comparison folds all four RAM
mirrors and KSEG aliases. Entry requires four file-backed executable bytes.
Validation is complete before reset or copy. Success clears ROM and core/main/
local memory, zeroes BSS, and retains SIF attachment/peer data. SP/GP begin at
zero and guest startup is responsible for setting them.

24 more groups bring IOP to 168, plus a 12-case native file suite and five CLI
cases. CTest has 46 cases. DOWN loads the generated original iop_smoke.elf:
10 instructions, fault PC=00010024, v0=12345679, v1=1234, a0=0,
SP=1f800ff0. RIGHT loads ux0:data/VITASX2/iop.elf on a fresh standalone IOP,
with SELECT cancellation and a one-million-attempt ceiling. See IOP_ELF.md.

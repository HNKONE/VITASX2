# Independent IOP lab in 0.22.0

IopCpu is a new, separately written 32-bit processor subset with its own RAM.
It is **not connected to EE execution or the PS2 device bus**. It does not boot
an IOP BIOS, load IRX modules or implement a complete R3000A system. The existing
EE class, 370 EE groups, benchmark and 17 ELF programs retain their behavior.

## State and memory

There are 32 unsigned 32-bit GPRs, separate 32-bit HI/LO, PC/next-PC, a pending
branch-slot flag, an instruction count and diagnostic stop/fault records. r0 is
zero before/after instruction execution. Reset clears this state and its own
2 MiB RAM and selects lab entry 0x00010000. This is a test reset, not the real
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
| `1fc00000–1fffffff` | Installed 4 MiB read-only ROM |
| `9fc00000–9fffffff`, `bfc00000–bfffffff` | The same ROM through KSEG0/KSEG1 |
| Other addresses | Explicit address-error stop |

Both instruction fetch and data use these windows. No blanket masking of other
address regions is performed. IOP MMIO at 1f80xxxx remains unmapped. ROM is
readable only while explicitly installed; absent ROM never aliases RAM or reads zero. Host RAM spans must fit one 2 MiB
backing bank; spans across a mirror edge reject atomically. Separate aligned
guest fetches can wrap into the next mirror. Host debug reads/writes support
1/2/4 bytes and little-endian values; host unaligned spans inside a bank are
allowed. Guest halfword/word/fetch alignment is checked before memory effects.

IOP allocation is 2 MiB in addition to the existing EE RAM, not another 32 MiB
EE instance. It is created only for IOP tests/smoke, then released. The suite
checks that IOP operations do not change the existing EE state and RAM markers.
No IOP work or allocation is added to the timed EE benchmark. An optional
4 MiB owned ROM allocation is scoped to IOP tests/smoke. The lab does not yet
share an immutable BIOS backing with EE, unlike the full PCSX2 bus.

## Selected 57 forms

| Category | Forms |
|---|---|
| Nontrapping ALU/immediate | ADDU, SUBU, AND, OR, XOR, NOR, SLT, SLTU, ADDIU, SLTI, SLTIU, ANDI, ORI, XORI, LUI |
| Shifts | SLL, SRL, SRA, SLLV, SRLV, SRAV |
| HI/LO | MFHI, MTHI, MFLO, MTLO, MULT, MULTU, DIV, DIVU |
| Branch/link | J, JAL, JR, JALR, BEQ, BNE, BLEZ, BGTZ, BLTZ, BGEZ, BLTZAL, BGEZAL |
| Scalar memory | LB, LBU, LH, LHU, LW, SB, SH, SW |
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
state writes. Status stores raw bits; privilege checks, cache isolation, IRQ
mask effects and coprocessor-enable gating are not implemented by this lab.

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
IRQs, caches, privilege enforcement, device timing, DMA, SIF, GTE, HLE/IRX hooks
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
Fake aliases, unsupported widths/merge operations and oversized spans reject.

`tools/make_iop_boot_rom.py` generates an original 4 MiB image, independently
matched by the CPU fixture/verifier. It starts at bfc00000, copies four words
from ROM offset 100 to IOP RAM 10000, enters that RAM program, dispatches SYSCALL
to ROM bfc00180, then returns via JR/RFE and reaches the lab BREAK. Expected:
44 instructions, fault PC=0001000c, v0=00002469, a0/Cause=00000020,
Status=00400000, EPC=00010004, one dispatched exception. RAM contents, PC flow,
copy-loop registers and ROM presence are also checked, including negative controls.
It contains no Sony firmware and does not establish BIOS compatibility.

## Checks and controls

EE keeps `SELFTEST 370/370 PASS`. Automatic/CROSS tests additionally expect the
separate `IOP SELFTEST 72/72 PASS`. The first 24 groups cover RAM reset/mirrors/bounds,
ALU aliases, shift counts 0–255, multiply/divide edges, HI/LO, loads/stores,
branch/link/slot rules, zero-register faults, unsupported encodings, budgets,
mirror fetch, EE isolation and verifier negative controls. Another 24 groups cover CP0, all 64 RFE stack values, exceptions, precise
slot handling, nested entry, aliases, work budgets and verifier negative controls.
A further 24 groups cover ROM aliases, boundaries, protection, ownership,
reset profiles, ROM handlers, budgets 1..48 and boot-verifier negative controls.
Total CTest cases: 28, including separate IOP ROM file I/O/CLI tests.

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

```sh
build-host/vitasx2_host --iop-selftest
build-host/vitasx2_host --iop-smoke
build-host/vitasx2_host --iop-system-smoke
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

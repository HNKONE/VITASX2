# Independent IOP lab in 0.20.0

IopCpu is a new, separately written 32-bit processor subset with its own RAM.
It is **not connected to EE execution or the PS2 device bus**. It does not boot
an IOP BIOS, load IRX modules or implement a complete R3000A system. The existing
EE class, 370 EE groups, benchmark and 17 ELF programs retain their behavior.

## State and memory

There are 32 unsigned 32-bit GPRs, separate 32-bit HI/LO, PC/next-PC, a pending
branch-slot flag, an instruction count and diagnostic stop/fault records. r0 is
zero before/after instruction execution. Reset clears this state and its own
2 MiB RAM and selects lab entry 0x00010000. This is a test reset, not the real
IOP reset vector/status sequence. No CP0 register bank is present yet.

| Virtual window | Backing |
|---|---|
| `00000000–007fffff` | Four mirrors of the same 2 MiB RAM |
| `80000000–807fffff` | KSEG0 views of those four mirrors |
| `a0000000–a07fffff` | KSEG1 views of those four mirrors |
| Other addresses | Explicit address-error stop |

Both instruction fetch and data use these windows. No blanket masking of other
address regions is performed. In particular, IOP MMIO at 1f80xxxx and ROM at
bfc00000 do not alias RAM or silently read zero. Host spans must fit one 2 MiB
backing bank; spans across a mirror edge reject atomically. Separate aligned
guest fetches can wrap into the next mirror. Host debug reads/writes support
1/2/4 bytes and little-endian values; host unaligned spans inside a bank are
allowed. Guest halfword/word/fetch alignment is checked before memory effects.

IOP allocation is 2 MiB in addition to the existing EE RAM, not another 32 MiB
EE instance. It is created only for IOP tests/smoke, then released. The suite
checks that IOP operations do not change the existing EE state and RAM markers.
No IOP work or allocation is added to the timed EE benchmark.

## Selected 50 forms

| Category | Forms |
|---|---|
| Nontrapping ALU/immediate | ADDU, SUBU, AND, OR, XOR, NOR, SLT, SLTU, ADDIU, SLTI, SLTIU, ANDI, ORI, XORI, LUI |
| Shifts | SLL, SRL, SRA, SLLV, SRLV, SRAV |
| HI/LO | MFHI, MTHI, MFLO, MTLO, MULT, MULTU, DIV, DIVU |
| Branch/link | J, JAL, JR, JALR, BEQ, BNE, BLEZ, BGTZ, BLTZ, BGEZ, BLTZAL, BGEZAL |
| Scalar memory | LB, LBU, LH, LHU, LW, SB, SH, SW |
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

BREAK is a diagnostic completion convention, matching the EE lab's convention.
It does not enter a real IOP exception handler. Data/fetch faults and unknown
instructions stop explicitly with fault PC/address and a diagnostic slot flag.
These are not CP0 Cause/EPC/BadVAddr records. Trapping ADD/ADDI/SUB, SYSCALL,
CP0/COP2, LWL/LWR/SWL/SWR, IRQs, exception vectors and caches are unsupported.
No scheduler, device timing, DMA, SIF, IOP hardware registers, GTE or HLE/IRX
import hooks are implemented. Host mutation during execution is not thread-safe.

## Checks and controls

EE keeps `SELFTEST 370/370 PASS`. Automatic/CROSS tests additionally expect the
separate `IOP SELFTEST 24/24 PASS`. The 24 groups cover RAM reset/mirrors/bounds,
ALU aliases, shift counts 0–255, multiply/divide edges, HI/LO, loads/stores,
branch/link/slot rules, zero-register faults, unsupported encodings, budgets,
mirror fetch, EE isolation and verifier negative controls. Total CTest cases: 24.

Press DOWN for the original compiled-in IOP smoke, with no BIOS or external file.
It sums 1–100, stores 5050 in IOP RAM at 0x300, reads it through byte/half/word
loads and stops. Expect `IOP SMOKE PASS`, 409 instructions, fault PC=00010030,
v0=000013ba, a0=000000bb and HI=LO=0. The verifier also checks RAM and PC/next-PC.
The same result is tested across one-instruction budgets. This is separate from
TRIANGLE's 17 EE ELF programs; SQUARE remains an EE ELF loader.

```sh
build-host/vitasx2_host --iop-selftest
build-host/vitasx2_host --iop-smoke
```

## Primary references

The design was checked against PCSX2 revision
8253ca6ca3508347b09bae31112be734214127b6:

- [R3000AOpcodeTables.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000AOpcodeTables.cpp): instruction slots, arithmetic, division boundaries and immediate load transfers.
- [R3000AInterpreter.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000AInterpreter.cpp): branch/link forms; its event scheduling and IRX/debug hooks are omitted.
- [IopMem.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.cpp) and [IopMem.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.h): mirrored RAM mapping, here restricted to a selected 2 MiB RAM-only configuration.
- [R3000A.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000A.cpp): real reset/exception state, intentionally not claimed by the lab reset.

No additional upstream functions are mechanically imported. The lab's stricter
unknown-memory/encoding stops and omitted operations are deliberate boundaries,
not claims that the original hardware lacks them. No PS2 BIOS or game data is used.

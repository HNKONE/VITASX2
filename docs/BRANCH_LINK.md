# 0.73.0: EE conditional branch and link

Historical SDK blocker:0.74.0 adds SIF0 reception/arming and reaches
AddDmacHandler. See [SIF0_DMA](SIF0_DMA.md).

The ordinary EE decoder now executes all four REGIMM link branches. `BAL` is
the assembler alias of BGEZAL with source register zero; it needs no separate
opcode or ELF-specific handling.

| Instruction | REGIMM rt | Taken condition on source low 64 | Delay slot |
| --- | ---: | --- | --- |
| BLTZAL | 16 | Signed value <0 | Always executed |
| BGEZAL / BAL | 17 | Signed value >=0 | Always executed |
| BLTZALL | 18 | Signed value <0 | Executed only when taken |
| BGEZALL | 19 | Signed value >=0 | Executed only when taken |

Every supported instruction writes its return link even when its condition is
false. Conditions use all 64 low-lane bits; neither bit 31 alone nor the upper 64
lane determines the sign. The signed 16 immediate is multiplied by four and
added to the branch PC+4 modulo 32. Positive, negative and zero displacements
use the existing PC/next-PC/delay-slot machinery.

The low 64 return lane receives the zero-extended 32-bit virtual PC+8, and the
independent upper 64 lane is preserved. This follows `_SetLink` in the project's
pinned PCSX2 revision. JAL and JALR now use that same convention: earlier code
sign-extended a KSEG virtual return address. Links from ordinary low RAM are
unchanged. JALR still captures its target before writing an overlapping link
register, and rd=0 suppresses the link write.

An ordinary untaken branch still executes its slot with the branch's EPC/BD
provenance. An untaken likely branch skips the slot completely: no fetch,
decode, register/MMIO effect, exception, instruction count or timer tick.
The existing instruction laboratory clock remains one tick per counted
instruction, not a native instruction-latency model.

Nested control transfers in delay slots remain visibly unsupported. The four
new branches participate in that guard before PC/link changes or instruction
counting. The EE ISA also leaves source register 31 undefined for this family;
the selected decoder rejects it without changing architectural state. This is
a diagnostic unsupported stop, not a fabricated native Reserved Instruction
exception. Annulled slots are never inspected by either guard.

## Unchanged SDK observation

The original PS2DEV 2.0.0 Hello World now passes `04110001` at`0011e370`
(`_init+8`). An independent budget checkpoint stops after the actual delay
slot at 36529 instructions, PC/RA`0011e378`. Its bounded trace contains the
counted original branch and counted NOP slot. The qualifier verifies these
against the original ELF symbol/opcode and saves the checkpoint in provenance.
It also verifies the CRT's calls to `_init` and then `main` in the original ELF.

Execution subsequently reaches `sceSifInitCmd+13c` at`00107c3c`, opcode`8c420000`.
This is the actual LW from SIF0 channel 5 CHCR (`1000c000`) after 37217 counted
instructions, 126 intercepted services and six cache syncs. The preceding
original LUI/ORI instructions and the faulting LW are independently checked
against the ELF. The loaded address stays in v0; there is no invented zero
register value or successful DMA initialization. The stop is an unsupported
device access, with zero CPU exception events, before main and graphics.

The root remains current 1; child 2 is still waiting on semaphore 1 with two
context switches and one blocking wait. All 18 semaphore records, OSD state,
registered handlers and work-window hash`fb32452b` remain checked. The raw
profile still stops at SetupThread after 11349 instructions. SIF0 is the next
integration boundary; this change adds no SIF DMA registers or IOP service.

## References and tests

The implementation is original code. Behavioral references:

- [Pinned PCSX2 branch interpreter](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Interpreter.cpp)
- [Pinned PCSX2 32-bit link macro](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R5900.h)
- [EE instruction reference, pages33–34 and41–42](https://docs.alexrp.com/mips/ee_insns.pdf)
- [PS2 hardware branch observations](https://github.com/unknownbrackets/ps2autotests/blob/master/tests/cpu/ee/branch.expected)

The new mandatory host regression exercises 37 groups, including 240 signed
condition/displacement cases. It covers all four opcodes, unconditional links,
full 64-bit signs, return-lane preservation, target/delay-slot progression,
BAL/JR return, native faults/interrupts, annulment, nested-branch guards,
undefined r31 sources, RAM/KSEG aliases, JAL/JALR links and run/step/budget
equivalence with/without a timer. Black-box report checks observe actual
guest-loaded links, annulled trace entries and counted/uncounted stops.

There is no new manual Vita test. Ordinary device ELF launch still uses raw
mode; the full SDK remains blocked before main. CI cross-builds/checks an
intermediate VPK, while the milestone publisher remains disabled.

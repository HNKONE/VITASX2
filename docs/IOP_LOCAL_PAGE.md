# Selected IOP local page in 0.28.0

This selects one 4 KiB backed page from the pinned PCSX2 IOP hardware window.
It is not a blanket mapping of its 64 KiB ports or a complete physical
scratchpad/cache model. The lab names it local memory to state this scope.

| View | Inclusive addresses |
|---|---|
| Physical | 1f800000..1f800fff |
| KSEG0 | 9f800000..9f800fff |
| KSEG1 | bf800000..bf800fff |

All views share one zero-initialized byte array owned by IopCpu. It has no
extra dynamic allocation. Main RAM, ROM, INTC and SIF backing remain distinct.
Only the existing strict alias rules apply; fake regions are not masked into
valid memory. A span starting outside, crossing the page end or larger than
its remaining bytes rejects before effects. Adjacent 1f801000 stays unmapped;
selected INTC words further into that page retain their prior MMIO behavior.

Host read/write accepts 1/2/4 little-endian bytes, including unaligned spans
within the page. Guest scalar halfword/word alignment still raises AdEL/AdES
with precise EPC/BD and r0 validation. Merge commands select a full aligned
word in the page; pairs are two independently committed instructions. An
unmapped second half does not undo the first. MMIO merges remain rejected.

The interpreter fetch path can also read the backed page, matching the selected
pinned interpreter access path. This does not claim hardware instruction-cache
behavior. Fetch beyond the page stops without aliasing an unknown device page.
CPU reset clears the array; installed ROM and SIF attachment remain retained.
Successful boot reset clears it; absent-ROM rejection preserves all state.
Installing/clearing ROM never clears local bytes. Cache isolation/control,
privilege, physical SRAM capacity and timing outside this subset are unmodeled.

## Original stack program

The guest initializes SP=1f800ff0, allocates 16 bytes, writes argument 12345678,
and JALs a RAM function. The delay slot saves RA=00010020 to local memory.
The function loads the argument, adds one, stores the result and returns via
JR with an LH delay slot. Main reloads RA, restores SP and reaches BREAK.
All data/return operations are guest instructions; no host copies a result.

Expected IOP LOCAL SMOKE PASS, 16 instructions, BREAK PC=00010028,
v0=12345679, a0=1234, SP=1f800ff0, RA=00010020. No exception or IRQ.

| Local offset | Final word |
|---|---|
| fdc | a5a5a5a5, lower guard |
| fe0 | 00010020, saved return |
| fe4 | 12345678, argument |
| fe8 | 12345679, result |
| fec | 5a5a5a5a, upper guard |

The 24 local-page groups are retained; with static ELF tests in 0.29.0, IOP
now has 168 groups, separately from EE=370 and SIF=64. CTest has 39 cases after the GIF/GS additions. Tests cover both page ends, aliases/all byte values,
strict spans and holes, scalar/merge byte routing, actual alignment faults,
reset/ROM isolation, consuming-MMIO isolation, fetch and edge stops, function
stack and IRQ stack saves, zero/stopped work, public step/budgets 1..24 and
verifier negative controls. Host: --iop-local-smoke. Vita: DOWN, before SIF.

## Primary source

PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [IopMem.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/IopMem.cpp): t==0x1f80 default psxHu8/16/32 read/write path; specialized pages 1/3/8 are outside this selection.
- [R3000AInterpreter.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R3000AInterpreter.cpp): execI fetch through iopMemRead32.

Implementation and tests are separate lab code; no new upstream function is
imported. Strict aliases, bounds and CPU-only reset lifecycle remain explicit
lab choices. No BIOS image or proprietary program is bundled.

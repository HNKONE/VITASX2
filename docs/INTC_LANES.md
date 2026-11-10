# INTC scalar lanes in 0.19.0

The lab models two command registers. INTC_STAT has 32 raw latch positions;
writing one clears that position. INTC_MASK has 16 writable bits; writing one
toggles that mask bit. Both reset to zero. Only naturally aligned 1-, 2- and
4-byte data accesses within one register word are accepted.

| Register | Physical | KSEG0 | KSEG1 |
|---|---|---|---|
| STAT | `1000f000` | `9000f000` | `b000f000` |
| MASK | `1000f010` | `9000f010` | `b000f010` |

| Access | Offsets in word | Selected bits |
|---|---|---|
| Byte | 0, 1, 2, 3 | 0–7, 8–15, 16–23, 24–31 |
| Halfword | 0, 2 | 0–15, 16–31 |
| Word | 0 | 0–31 |

Reads select the little-endian lane without acknowledging requests. LB/LH
sign-extend into the low 64 GPR bits, LBU/LHU zero-extend, and upper GPR bits
remain unchanged. A destination r0 discards the result after normal access
checks. Existing word/COP1 transfer behavior is retained.

Writes first truncate the source to the access width, then shift it by the
byte offset. All other command lanes contain zeroes. For example, SB of 1 at
STAT+1 clears only bit 8; SB of 1 at MASK+1 toggles only bit 8. The operation
must not merge the old register value into the command: doing so would clear
or toggle unrelated bits. Upper MASK bytes and its high half read zero and
ignore writes. SH at STAT+2 can clear high STAT bits normally.

This separately written profile follows pinned PCSX2 revision
`8253ca6ca3508347b09bae31112be734214127b6`:

- [HwRead.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwRead.cpp): word reads and byte/halfword lane selection.
- [HwWrite.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwWrite.cpp): special INTC shifted subword commands, STAT W1C and low-16 MASK XOR.

Guest halfword/word misalignment raises the existing AdEL/AdES with EPC/BD and
BadVAddr before register access, including r0 destinations. Host read/write
helpers reject such MMIO accesses without mutation. Cross-word, unsupported
size, unaligned merge, 64-bit and quadword accesses remain unsupported. Data
mapping does not allow instruction fetch, ELF entry/PT_LOAD or bulk RAM writes.

Raw-line changes update the existing cached line. A guest SB/SH that activates
MASK makes the scalar-store decoder yield; run() polls before the next
instruction with the same work-budget semantics as SW. High-lane no-ops do not
create a request. Live Status gates and IRQ Cause/EPC/BD/ERET behavior retain
their earlier profile. See [CPU_SUBSET.md](CPU_SUBSET.md).

Fourteen new lane groups plus two differential groups bring the total to 370.
They cover all 256 byte commands and all 65536 halfword commands, each half of
STAT/MASK, little-endian reads, sign boundaries, aliases, r0/repeated operands,
input truncation, access bounds, misalignment and delayed/annulled stores.
SB/SH activation is compared with public-step execution for every budget 0–24.

The seventeenth bundled program, intc_lanes.elf, receives synthetic raw STAT
positions 0, 7, 15, 23 and 31 (0x80808081). It executes 40 instructions, checks
48 scratchpad bytes and finishes at PC=0x0010009c with STAT=0, MASK/a0=0x300,
pending=false and v0=0. These positions do not identify real peripheral sources.
All 16 prior ELF and original boot.rom bytes are retained. CTest has 22 cases.

This expands a standalone diagnostic subset. No live devices, counter timing,
event scheduler, PS2 BIOS boot or game compatibility are implemented by it.

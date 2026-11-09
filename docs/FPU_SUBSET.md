# EE Lab 0.6.0: COP1 control, bit operations and comparisons

This release adds 15 instructions to the existing MFC1/MTC1/LWC1/SWC1
transfers. It does not implement general floating-point arithmetic or PS2 boot.

| Family | Instructions |
|---|---|
| Control transfer | CFC1, CTC1 |
| Conditional branches | BC1F, BC1T, BC1FL, BC1TL |
| Raw unary operations | ABS.S, MOV.S, NEG.S |
| Raw minimum/maximum | MIN.S, MAX.S |
| Comparisons | C.F.S, C.EQ.S, C.LT.S, C.LE.S |

## Registers and flags

All 32 FPRs, including f0, store writable 32-bit bit patterns. FCR31 stores
control/status bits and the condition bit C (`0x00800000`). FPRs and FCR31 are
zero on lab reset; this is not a PS2 power-on-state model.

CFC1 reads `0x00002e00` from control index 0, the current full FCR31 from index
31, and zero from other indices. It sign-extends the result to the GPR's lower
64 bits and preserves the upper 64 bits; GPR r0 discards writes. CTC1 writes
all low 32 GPR bits to index 31; other indices are ignored, matching the pinned
PCSX2 interpreter. Transfer reserved bits must be zero.

ABS.S clears the sign bit, NEG.S toggles it, and MOV.S copies every bit.
Payload bits, exponent-255 encodings and denormal encodings are preserved.
ABS.S/NEG.S/MIN.S/MAX.S clear only current overflow/underflow bits O/U
(`0x0000c000`). MOV.S preserves every FCR31 bit. Sticky flags, condition,
invalid/divide bits and unrelated bits are retained by these operations.

MIN.S/MAX.S order raw encodings as in PCSX2 `fp_min`/`fp_max`: positive bits
increase with magnitude, negative bits decrease with magnitude, and -0 is
below +0. They return an original operand, including its payload bits, without
normalization. Unary encodings require ft=0; comparison encodings require fd=0.

## Comparisons and branches

Comparisons follow pinned PCSX2 `fpuDouble` input normalization: exponent-zero
inputs become signed zero and exponent-255 inputs become signed Fmax
(`0x7f7fffff`/`0xff7fffff`). Zero signs compare equal. Consequently, IEEE NaN
encodings are not treated as unordered IEEE NaNs here. C.F.S clears C; the
other comparisons update C and preserve all other FCR31 bits and all FPRs.

The core implements comparison with integer normalization and sortable keys,
without host floating-point arithmetic or dependence on ARM floating-point
control settings. This follows the selected interpreter behavior; it does not
establish complete PS2 FPU hardware accuracy.

BC1F/T branch when C is false/true. FL/TL additionally annul the delay-slot
instruction when the branch is not taken. Taken and ordinary untaken branches
execute their delay slot. Signed displacements are relative to branch PC+4.
The target is decided before the delay slot; changing C in the slot does not
retarget a pending branch. Budgets can stop/resume between the branch and slot.
Branches in delay slots remain explicitly unsupported. Exceptions in executed
slots capture branch EPC and BD; annulled instructions cannot cause exceptions.

## Source and validation

`third_party/pcsx2/FPU.cpp` is byte-identical to PCSX2 revision
`8253ca6ca3508347b09bae31112be734214127b6`, SHA-256
`204dcb290f9f56e9112622ab313ef12d2192eda5b43d24efcf2dbc8ca3fa7344`.
The extractor selects eight functions (ABS_S, MOV_S, NEG_S, MAX_S, MIN_S,
C_F, CFC1, CTC1), includes required fp_min/fp_max helpers, passes explicit Cpu
references and binds control-register references to `Cpu::fcr31`. Other
selected operation logic is unchanged. Comparison/branch dispatch is separate
VITASX2 code based on that source and the same revision's opcode tables.

The 26 new groups bring the total to 170. They cover all 400 pairs of 20 edge
encodings plus 256 deterministic random pairs with eight register combinations,
f0/f31 writes, flags, all control indices, all branch conditions, likely annul,
backward offsets, budget splits, delay exceptions, reset and unsupported controls.
The comparison oracle reconstructs exact values with binary64 significands and
exponents, independently of the core's integer key method. Separate known
vectors check signed zeros, denormals and exponent-255 normalization.

`cop1.elf` executes 34 instructions and checks scalar results, FCR31, FPRs and
24 scratchpad bytes. Invalid instructions occupy skipped/annulled positions.
Expected completion is BREAK at `0x00100094`, v0=7, a0/FCR31=`0x00830078`.

ADD/SUB/MUL/DIV, square root, accumulator arithmetic, conversions, FPU exception
dispatch, coprocessor-enable/privilege checks, pipeline hazards and exact cycle
timing remain unimplemented. This subset cannot execute ordinary PS2 games.

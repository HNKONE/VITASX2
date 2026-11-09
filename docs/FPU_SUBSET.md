# EE Lab 0.7.0: COP1 control, bit operations, comparisons and conversions

The lab supports 17 instructions beyond the existing MFC1/MTC1/LWC1/SWC1
transfers: 15 added in 0.6.0 and two conversions in 0.7.0. It does not implement
general floating-point arithmetic or PS2 boot.

| Family | Instructions |
|---|---|
| Control transfer | CFC1, CTC1 |
| Conditional branches | BC1F, BC1T, BC1FL, BC1TL |
| Raw unary operations | ABS.S, MOV.S, NEG.S |
| Raw minimum/maximum | MIN.S, MAX.S |
| Comparisons | C.F.S, C.EQ.S, C.LT.S, C.LE.S |
| Numeric conversions | CVT.S.W, CVT.W.S |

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

## Numeric conversions added in 0.7.0

CVT.S.W interprets the source FPR's 32 bits as a signed integer and constructs
the binary32 result with fixed rounding toward zero. For example, integer
16777219 (`0x01000003`) becomes float bits `0x4b800001` (16777218), rather
than a nearest-rounded value. INT_MAX becomes `0x4effffff`; INT_MIN is exact
as `0xcf000000`. Integer zero becomes positive zero.

CVT.W.S truncates toward zero and clamps results outside the signed 32-bit
range. Fractions with magnitude below one, denormals and both zero signs
produce integer zero. Exponent-255 inputs saturate to INT_MAX or INT_MIN
according to sign; they are not passed through a host float-to-integer cast.
All conversions write raw bits to fd, including f0, and preserve every FCR31
bit, all unrelated FPRs and GPRs. In-place fs=fd is supported. ft must be zero.

The implementation uses integer shifts and unsigned magnitudes, including
INT_MIN, and has no dependence on ARM floating-point rounding/flush settings.
The lab deliberately models fixed chop/zero for CVT.S.W and truncation for
CVT.W.S. Stored FCR31 low rounding-mode bits do not select other rounding
policies. This follows pinned PCSX2's default FPU configuration and conversion
paths; it is not a claim of complete hardware FCR31 behavior.

The conversion code was written separately after checking the pinned
[FPU.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/FPU.cpp),
[Pcsx2Config.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Pcsx2Config.cpp)
default ChopZero setting and
[x86/iFPU.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/x86/iFPU.cpp)
conversion paths. The number of mechanically imported FPU operations remains eight.

## Source and validation

`third_party/pcsx2/FPU.cpp` is byte-identical to PCSX2 revision
`8253ca6ca3508347b09bae31112be734214127b6`, SHA-256
`204dcb290f9f56e9112622ab313ef12d2192eda5b43d24efcf2dbc8ca3fa7344`.
The extractor selects eight functions (ABS_S, MOV_S, NEG_S, MAX_S, MIN_S,
C_F, CFC1, CTC1), includes required fp_min/fp_max helpers, passes explicit Cpu
references and binds control-register references to `Cpu::fcr31`. Other
selected operation logic is unchanged. Comparison/branch dispatch is separate
VITASX2 code based on that source and the same revision's opcode tables.

The 26 groups added in 0.6.0 brought the total to 170. They cover all 400 pairs of 20 edge
encodings plus 256 deterministic random pairs with eight register combinations,
f0/f31 writes, flags, all control indices, all branch conditions, likely annul,
backward offsets, budget splits, delay exceptions, reset and unsupported controls.
The comparison oracle reconstructs exact values with binary64 significands and
exponents, independently of the core's integer key method. Separate known
vectors check signed zeros, denormals and exponent-255 normalization.

`cop1.elf` executes 34 instructions and checks scalar results, FCR31, FPRs and
24 scratchpad bytes. Invalid instructions occupy skipped/annulled positions.
Expected completion is BREAK at `0x00100094`, v0=7, a0/FCR31=`0x00830078`.

Version 0.7.0 adds ten groups, totaling 180: known conversion vectors,
all 65536 signed 16-bit integers through both conversions, neighborhoods of
every 32-bit power of two, all exponents/signs with mantissa boundaries,
16384 deterministic random words through both conversions, FCR31 preservation,
aliases/f0/f31, delay slots, malformed encodings and benchmark-verifier controls.
Conversion oracles use binary64 frexp/scaling or numeric truncation, independently
of the core's bit-shift methods. `convert.elf` checks 29 decoded instructions,
32 scratchpad bytes, FPRs and unchanged FCR31; expected BREAK PC=`0x00100070`,
v0=`0x01000002`, a0=`0xffffffffa583c07b`, FCR31=`0xa583c07b`.

ADD/SUB/MUL/DIV, square root, accumulator arithmetic, other conversions, FPU exception
dispatch, coprocessor-enable/privilege checks, pipeline hazards and exact cycle
timing remain unimplemented. This subset cannot execute ordinary PS2 games.

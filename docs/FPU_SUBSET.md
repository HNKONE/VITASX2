# EE Lab 0.10.0: COP1 subset and arithmetic profile

The lab supports 30 instructions beyond the existing MFC1/MTC1/LWC1/SWC1
transfers: 15 added in 0.6.0, two conversions in 0.7.0 and six arithmetic
operations in 0.8.0, DIV.S/SQRT.S in 0.9.0 and five composed operations in
0.10.0. It implements a limited arithmetic profile and no PS2 boot.

| Family | Instructions |
|---|---|
| Control transfer | CFC1, CTC1 |
| Conditional branches | BC1F, BC1T, BC1FL, BC1TL |
| Raw unary operations | ABS.S, MOV.S, NEG.S |
| Raw minimum/maximum | MIN.S, MAX.S |
| Comparisons | C.F.S, C.EQ.S, C.LT.S, C.LE.S |
| Numeric conversions | CVT.S.W, CVT.W.S |
| Arithmetic to FPR | ADD.S, SUB.S, MUL.S |
| Arithmetic to ACC | ADDA.S, SUBA.S, MULA.S |
| Divide unit | DIV.S, SQRT.S |
| Multiply/accumulate | MADD.S, MSUB.S, MADDA.S, MSUBA.S |
| Composed divide unit | RSQRT.S |

## Registers and flags

All 32 FPRs, including f0, store writable 32-bit bit patterns. FCR31 stores
control/status bits and the condition bit C (`0x00800000`). FPRs and FCR31 are
zero on lab reset; this is not a PS2 power-on-state model.
The separate 32-bit FPU ACC is also zero on reset; it is unrelated to EE HI/LO.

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

## Arithmetic profile added in 0.8.0

ADD/SUB/MUL.S write fd; ADDA/SUBA/MULA.S overwrite the separate FPU ACC and
preserve every FPR. The ACC variants require fd=0. Neither family performs
multiply-accumulate or fused operations. Sources are snapshotted before writes,
supporting fs=ft, fd=fs/ft and writable f0/f31.

Inputs use the same normalization as the lab's comparisons: exponent-zero
encodings become signed zero; exponent-255 encodings become signed Fmax.
Berkeley SoftFloat performs binary32 addition/subtraction/multiplication with
rounding toward zero. Signed zero is preserved according to that rounding
profile; exact cancellation of nonzero values produces positive zero.

Nonzero subnormal results and underflow-to-zero results become signed zero
and set current U (`0x4000`) plus sticky SU (`0x8`). Backend overflow clamps
to signed Fmax and sets current O (`0x8000`) plus sticky SO (`0x10`). Every
arithmetic operation clears the previous current O/U before setting its own
current flags, while retaining previous sticky SO/SU. Condition, I/D, other
sticky flags and unrelated FCR31 bits are preserved. Input normalization is
quiet. Backend IEEE inexact flags are not mapped to a guest exception.

This flag policy is explicitly part of the lab profile, validated against an
independent exact-rational oracle. Exact PS2 FPU extended-exponent behavior,
hardware multiplication quirks, pipeline/ACC hazards and complete flag accuracy
are unverified. The retained PCSX2 host-float routines are references for
instruction roles, input normalization and flag layout; arithmetic is not
mechanically extracted from them.

The backend uses unmodified Berkeley SoftFloat 3e files at revision
`07ebd29db0cfb55723a79fbbffe99103ef38e305`. ADD/SUB/MUL/DIV/SQRT and necessary
helpers are compiled. Composed operations reuse these primitives rather than
calling fused multiply-add. Original file hashes are checked against the vendored
manifest at every build. Its license is retained and included in the VPK.
Rounding, tininess and exception state are saved/restored around each call;
the lab supports one executing CPU/thread, with no concurrent SoftFloat users.
No host floating-point arithmetic or ARM FP control changes are used by this backend.

## Divide-unit profile added in 0.9.0

DIV.S uses fs/ft and writes fd. SQRT.S uses the EE ft field (bits 20..16),
writes fd and accepts only fs=0 encodings in this lab. This follows execution
in the retained FPU.cpp and the pinned x86/iFPU.cpp SQRT path; the generic
MIPS assembler table is not used to encode the bundled tests.

Both operations normalize inputs as above and use SoftFloat nearest-even
rounding, independently of stored FCR31 rounding bits. ADD/SUB/MUL continue
using chop/zero. For example 1/3 gives `0x3eaaaaab` and sqrt(2) gives
`0x3fb504f3`. The rounding choice follows the pinned PCSX2 divide/sqrt JIT
paths rather than relying on ambient host floating-point settings.

Every divide-unit operation clears current I/D (`0x30000`) while preserving
all sticky bits, O/U and C. Division by normalized zero returns signed Fmax,
with sign from fs XOR ft. A nonzero numerator sets D/SD (`0x10020`); zero/zero
sets I/SI (`0x20040`). SQRT of normalized signed zero returns the same zero
sign quietly. A negative nonzero root operand sets I/SI and returns the root
of its absolute value. Normal operations do not clear existing sticky SI/SD.

Overflowing division results clamp to signed Fmax; subnormal results flush
to signed zero. These output adjustments do not modify O/U/SO/SU. Nearest
rounding can promote a value just below the normal boundary to min-normal,
which remains normal. FPU ACC and unrelated FPRs/GPRs are preserved.
FPU conditions only update FCR31; no CP0 FPU exception is dispatched.
These are explicit lab policies; complete PS2 divide-unit hardware behavior
and extended-exponent accuracy remain unverified.

## Composed profiles added in 0.10.0

MADD.S writes ACC + fs*ft to fd; MSUB.S writes ACC - fs*ft. MADDA.S/MSUBA.S
write the corresponding value back to ACC and require fd=0. All source bits,
including the old ACC, are used before the destination is changed.

The multiplication stage uses the 0.8.0 chop profile, including normalization,
finite overflow clamping and signed-zero flushing of tiny results. Its flags
are discarded. The final add/subtract stage normalizes ACC and the rounded
product, uses chop rounding, and supplies the current O/U and sticky SO/SU
updates. Other FCR31 bits are retained. This explicitly defined two-stage
profile does not use fused FMA or carry unrounded product bits into the sum.
For example `(1+2^-23)*(1-2^-24)` first chops to 1; adding ACC=-1 then gives
zero. A single exact/fused expression would retain a nonzero residual.

RSQRT.S computes fs / sqrt(abs(ft)) in two stages: nearest-even binary32
square root, then nearest-even binary32 division by that rounded root. It
preserves ACC, O/U/SO/SU and unrelated flags, clearing current I/D like the
other divide-unit operations. A negative nonzero ft sets I/SI. A normalized
zero ft returns Fmax with ft's sign and sets D/SD regardless of numerator;
this includes zero/zero and negative zero. This special rule follows the
retained PCSX2 RSQRT_S control flow. Existing sticky I/D bits are retained.

These models make composed operations deterministic and testable on ARMv7.
Full PS2 multiplier/ACC precision, per-stage flags, instruction hazards and
RSQRT hardware rounding accuracy remain unverified. The arithmetic profile is
not an assertion that all PCSX2 host-float implementation corner cases match.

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

Version 0.8.0 adds 20 groups, totaling 200. For each ADD/SUB/MUL operation,
400 edge pairs and 256 deterministic random pairs have independent expected
bits and O/U/SO/SU flags generated by Python Fraction arithmetic. The same
corpora run through FPR and ACC opcodes with seven register combinations and
three initial flag states. Directed cases cover overflow, exact/inexact tiny
results, signed zeros, exponent gaps, sticky flags, normalization, ACC reset,
reserved fields, delay-slot budgets and backend environment restoration.
Corpus generation and upstream hashes are checked without network access.

`arithmetic.elf` executes 33 instructions, checking all six new opcodes,
36 scratchpad bytes, scalar/FPR results, ACC and flag transitions through
overflow, underflow and a normal result. Expected BREAK PC=`0x00100080`,
v0=2, a0/FCR31=`0x18`, ACC=`0x40340000` (2.8125).

Version 0.9.0 adds 16 groups, totaling 216, with 656 DIV and 788 SQRT
reference vectors. Division uses exact rational quotients and nearest-even
quantization; roots use integer bit-pattern search and exact squared-midpoint
comparisons, without Python/host floating-point square roots. Corpora cover
aliases, zero signs, exponent extremes, all exponent/sign pairs for SQRT and
initial flags. Directed cases check I/D/SI/SD, O/U preservation, environment
restoration, canonical SQRT fields and delay-slot budgets.
`divide_unit.elf` checks 34 executed instructions, 48 scratchpad bytes and
successive divide/root flags. Expected BREAK PC=`0x00100084`,
v0=`0x3eaaaaab`, a0/FCR31=`0x60`, ACC=0.

Version 0.10.0 adds 20 groups, totaling 236. Three corpora of 656 vectors
provide separate MADD, MSUB and RSQRT expectations, calculated by composing
the independent exact-rational/rounded-root oracles. The four MAC opcodes and
RSQRT run with seven alias combinations and three initial flag states.
Directed cases distinguish staged rounding from fused evaluation, quiet product
overflow/underflow, final-stage flags, ACC normalization, signed-zero RSQRT,
reserved fields, delay slots and backend environment preservation.
`composed.elf` executes 35 instructions and checks 40 scratchpad bytes,
MAC/RSQRT results, ACC and flag transitions. Expected BREAK PC=`0x00100088`,
v0=3, a0/FCR31=`0x60`, ACC=`0x40300000` (2.75).

Other conversions/formats, FPU exception
dispatch, coprocessor-enable/privilege checks, pipeline hazards and exact cycle
timing remain unimplemented. This subset cannot execute ordinary PS2 games.

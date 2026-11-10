# EE Lab 0.20.0: MMI and accumulator operations

The lab implements 99 selected functions from PCSX2's MMI.cpp: 27 logical,
pack/unpack, permutation and HI/LO moves, the 40 operations below, and 27
accumulator/shift/move operations added in 0.5.0 and three horizontal/shift
operations added in 0.11.0 and two signed word accumulators in 0.12.0.
These are integer CPU operations; this MMI subset
does not provide graphics or FPU arithmetic.

| Family | Added operations |
|---|---|
| Wraparound lane arithmetic | PADDW, PSUBW, PADDH, PSUBH, PADDB, PSUBB |
| Signed comparisons | PCGTW, PCGTH, PCGTB, PCEQW, PCEQH, PCEQB |
| Signed extrema / magnitude | PMAXW, PMAXH, PMINW, PMINH, PABSW, PABSH |
| Signed saturation | PADDSW, PSUBSW, PADDSH, PSUBSH, PADDSB, PSUBSB |
| Unsigned saturation | PADDUW, PSUBUW, PADDUH, PSUBUH, PADDUB, PSUBUB |
| Mixed halfword arithmetic | PADSBH: lower four lanes subtract, upper four add |
| Immediate shifts | PSLLH, PSRLH, PSRAH, PSLLW, PSRLW, PSRAW |
| Pixel conversion | PEXT5, PPAC5 |
| Leading sign bits | PLZCW |

Suffix B means sixteen 8-bit lanes, H means eight 16-bit lanes, and W means
four 32-bit lanes. Arithmetic does not carry between lanes. Signed saturation
clamps to the signed lane's minimum/maximum; unsigned saturation clamps to
zero/maximum. Neither kind raises the scalar ADD/DADD overflow exception.
PCGT/PCEQ emit all-one or zero lane masks; min/max comparisons are signed.
Absolute value clamps the most negative signed value to the positive maximum.

Halfword shifts use the low four immediate bits, word shifts all five. Arithmetic
right shifts retain the lane sign. All these operations write the full destination
register, except PLZCW: it writes only the lower two 32-bit words and preserves
the upper 64 bits. PLZCW excludes the original sign bit from its count, yielding
31 for zero or minus one. Writes to r0 are discarded.

PEXT5 expands packed 5/5/5/1 fields to 8/8/8/8 positions; PPAC5 packs them back.
The tests check all 65536 16-bit input patterns, with irrelevant upper bits set.
No colour conversion, display output, or graphics acceleration is implied.

## Added in 0.5.0

| Family | Operations |
|---|---|
| Scalar accumulation | MADD, MADDU, MADD1, MADDU1 |
| Scalar second bank | MULT1, MULTU1, DIV1, DIVU1, MFHI1, MFLO1, MTHI1, MTLO1 |
| Packed word products/division | PMULTW, PMULTUW, PDIVW, PDIVUW, PMADDUW |
| Packed halfword products/accumulation | PMULTH, PMADDH, PMSUBH |
| Broadcast division | PDIVBW |
| Variable word shifts | PSLLVW, PSRLVW, PSRAVW |
| Halfword permutation | PREVH |
| Combined accumulator moves | PMFHL.LW/UW/SLW/LH/SH, PMTHL.LW |

Scalar operations use the low source word. Their destination, when present,
receives the sign-extended low result word and preserves its upper 64 bits.
The `1` instructions use HI/LO's upper 64-bit bank, while MADD/MADDU use the
lower bank; the other bank is preserved. MADD combines HI's and LO's low words
into a 64-bit accumulator and adds the signed 32x32 product modulo 2^64.
MADDU uses an unsigned product. Both accumulator halves are sign-extended
separately back to 64 bits, including for unsigned operations.

PMULTW/PMULTUW and PMADDUW use source word lanes 0 and 2. They return two
full 64-bit products/sums in the destination; HI and LO hold sign-extended
high and low words separately. PDIVW/PDIVUW write those HI/LO banks and do
not write a GPR. Signed division truncates toward zero. INT_MIN / -1 yields
INT_MIN and remainder zero; division by zero yields quotient -1 (or +1 for a
negative signed dividend) and the original dividend as remainder. No divide
exception is raised. PDIVBW divides each of four signed words by rt's low
signed halfword, writing four quotient/remainder words without sign-extending
each one to 64 bits.

PMULTH/PMADDH/PMSUBH compute eight signed 16x16 products. HI/LO word order is
LO[0,1], HI[0,1], LO[2,3], HI[2,3]; accumulation/subtraction wraps per 32-bit
word. Destination words select LO[0], HI[0], LO[2], HI[2]. A zero destination
suppresses GPR writes while HI/LO still update. Variable word shifts also use
lanes 0 and 2, mask each source shift count to five bits, and sign-extend each
32-bit result to 64 bits, including logical shifts.

PMFHL.LW reads even HI/LO words; UW reads odd words. SLW clamps reconstructed
signed 64-bit accumulators to signed 32-bit limits. LH selects low halfwords
of the accumulator words; SH clamps all signed accumulator words to signed
16-bit limits. PMTHL.LW writes even HI/LO words while preserving odd words.
Only selectors 0..4 for PMFHL and 0 for PMTHL are accepted; other selectors
stop as unsupported before any register write.

## Added in 0.11.0

PHMADH sums each pair of signed 16x16 products modulo 2^32. PHMSBH subtracts
the even product from the odd product. Both write four result words into the
destination (unless r0), and overwrite HI/LO in pair order LO[0,1], HI[0,1],
LO[2,3], HI[2,3]. Each even accumulator word holds the pair result. PHMADH's
odd words hold the odd product; PHMSBH's odd words hold its bitwise complement,
following the pinned interpreter's documented-in-source quirk. This has not
been validated against PS2 hardware here.

QFSRV concatenates rs above rt, shifts the 256-bit value right by SA bytes and
keeps its low 128 bits. Only SA=0..15 is supported in the lab. SA=0 copies rt;
SA=8 crosses a 64-bit boundary. Other SA values stop as unsupported before
GPR or HI/LO writes, including when rd is r0. This restriction avoids undefined
host shift counts; it does not assert a PS2 hardware masking rule. MTSA uses
the source's low word; MTSAB/MTSAH produce byte/even-byte offsets.

## Added in 0.12.0: explicit PMADDW/PMSUBW profile

These two commands use word lanes 0 and 2 and both HI/LO banks. This profile
follows the pinned interpreter's unusual high-word formula, including its
source comments about multiplication errors. The original expressions contain
undefined signed shifts/overflow; the lab explicitly chooses modulo-2^64
intermediates and modulo-2^32 low-word sums. Their PS2 hardware accuracy is
unverified. This is not an ordinary 64-bit multiply-accumulate.

For signed product p = s32(rs) * s32(rt), define the high intermediate:

| Command | High intermediate before wrapping |
|---|---|
| PMADDW | (s32(HI.word) * 2^32) + p + correction |
| PMSUBW | (s32(HI.word) * 2^32) - p |

PMADDW adds correction 0x70000000 only to bank 0 when
`(rt.word & 0x7fffffff)` is 0 or 0x7fffffff and the source words differ.
It is deliberately operand-order dependent. Wrap the intermediate to 64 bits,
interpret it as signed, divide by 4294967295 with truncation toward zero,
and keep the low 32 quotient bits as HI. LO is its original word plus/minus
the low product word modulo 2^32. LO carries/borrows do not change HI.
Sign-extend each resulting HI and LO word to its 64-bit bank, replacing the
old odd words. The GPR destination holds [LO0, HI0, LO2, HI2]; rd=0 suppresses
only that destination. Source aliases are permitted.

## Source binding and checks

`third_party/pcsx2/MMI.cpp` stays byte-identical to the pinned upstream source.
The extractor follows selected functions' helper dependencies, adds explicit CPU
parameters and helper-call arguments. An explicit adaptation changes
MADD/MADD1 accumulation to unsigned 64-bit addition and converts their signed
product to unsigned before addition, making wraparound defined in C++ while
preserving all result bits. The extractor checks the exact source expressions
before applying this transformation. PHMADH's two signed halfword products
are converted to u32 before addition, defining the 0x80000000 wraparound when
both products are INT16_MIN * INT16_MIN. Exact helper expressions are checked
before this second adaptation. PMADDW/PMSUBW replace the signed high-word
shift and sum/subtraction with u64 arithmetic, convert the wrapped bits to a
signed value without out-of-range casts before division, and use explicit
u32 low-word arithmetic plus sign extension. Their correction remains in its
original position. Each replaced expression is checked exactly. Other imported
operation logic is retained. PLZCW's
`Common::CountLeadingSignBits` dependency has a small portable implementation.
Both generated includes and the source hashes are verified at build time.

Tests use an independent byte-lane/scalar oracle rather than the imported signed
union views. They cover signed/unsigned boundaries, deterministic random input,
zero sources/destinations, source/destination aliasing, unrelated register/state
preservation, all 32 encoded immediate shifts, all 262144 operand pairs across
four 8-bit saturation operations, and all 65536 packed pixel round trips.
`packed.elf` provides a separate decoded integration sequence and checks its
register masks, final scalar results and 64 scratchpad bytes.

The 27 new operation groups use 128 deterministic edge/random samples with eight
source/destination combinations, all PMFHL selectors and variable shift masks.
Additional groups check all 65536 PDIVBW divisors, signed accumulator wraparound,
exact PMFHL saturation boundaries, rejected selectors, unsupported operations
and a DIV1 in a taken branch's delay slot. The 0.5.0 self-test count was 144.
`accumulator.elf` runs 26 instructions through signed products, unsigned packed
accumulation, signed packed division, scalar bank-1 accumulation and partial
HI/LO transfers. Its verifier checks 96 scratchpad bytes, scalar registers,
both accumulator banks, instruction count, stop address and exception state.

The 13 groups added in 0.11.0 use an independent byte/lane oracle with 128
edge/random samples per operation and eight register combinations. They cover
all 16 supported QFSRV offsets, invalid SA values, signed product boundaries,
HI/LO complement words, zero destinations, MTSA/MTSAB/MTSAH chains and delay
slots across execution budgets. The total, including CPU/FPU/loader groups,
was 249 in 0.11.0. `horizontal.elf` runs 32 instructions and checks all 144
scratchpad bytes, HI/LO, SA, scalar results and exception state.

The 16 groups added in 0.12.0 brought the total to 265. Version 0.13.0 adds
20 system ROM groups; 0.14.0 adds 13 boot groups for a total of 298 at that release.
Version 0.16.0 adds 14 CP0 control groups, reaching 312; 0.17.0 adds 16 INTC
register groups, reaching 328; 0.18.0 adds 18 INTC delivery groups for 346.
Version 0.18.1 retains that total and changes only IRQ code placement. Version
0.18.2 adds eight execution-loop differential groups, reaching 354; 0.19.0 adds
16 INTC scalar-lane/differential groups for a current total of 370.
Version 0.20.0 retains 370 EE groups and adds a separately reported 24-group
independent IOP suite. No MMI semantics change in these releases. The Python big-integer
reference generator supplies 944 input sets, each with PMADDW outputs for
both correction policies and PMSUBW outputs. Both instructions run all vectors
with separate, aliased and zero destinations. Directed checks cover discarded
carry/borrow, operand-order correction, equal/zero/repeated sources, negative
quotients, wide wraparound, delay slots, likely annulment and dependent chains.
The generator uses arbitrary-width signed integers and explicit modular
reduction, independently of the C++ execution path. Builds check regeneration.
`word_mac.elf` runs 30 instructions and checks all 144 scratchpad bytes,
HI/LO, scalar results, SA and exception state.

QFSRV with SA>15 and other unlisted MMI operations remain
unsupported. Unmodeled hardware quirks have not been validated here. Accumulator
latencies, pipeline hazards and complete EE multiplication hardware behavior are not modeled.
Complete EE compatibility and game performance
are not established by these tests.

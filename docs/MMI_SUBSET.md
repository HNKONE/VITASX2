# EE Lab 0.4.0: packed integer operations

The lab implements 67 selected PCSX2 MMI functions: the previous 27 logical,
pack/unpack, permutation and HI/LO moves, plus the 40 operations below. These
are integer CPU operations; this release adds no renderer or FPU arithmetic.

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

## Source binding and checks

`third_party/pcsx2/MMI.cpp` stays byte-identical to the pinned upstream source.
The extractor follows selected functions' helper dependencies, adds explicit CPU
parameters and helper-call arguments, and retains operation logic. PLZCW's
`Common::CountLeadingSignBits` dependency has a small portable implementation.
Both generated includes and the source hashes are verified at build time.

Tests use an independent byte-lane/scalar oracle rather than the imported signed
union views. They cover signed/unsigned boundaries, deterministic random input,
zero sources/destinations, source/destination aliasing, unrelated register/state
preservation, all 32 encoded immediate shifts, all 262144 operand pairs across
four 8-bit saturation operations, and all 65536 packed pixel round trips.
`packed.elf` provides a separate decoded integration sequence and checks its
register masks, final scalar results and 64 scratchpad bytes.

Packed multiply/divide/accumulate, QFSRV, PMFHL/PMTHL and other unlisted MMI
operations remain unsupported. Complete EE compatibility and game performance
are not established by these tests.

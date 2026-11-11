# Selected synchronous GIF source chains in 0.34.0

The optional GifDma controller now accepts selected source-chain tags in
addition to the normal mode documented in GIF_DMA.md. The same bounded
whole-request staging policy remains: no target or DMA state is committed
until the entire chain terminates successfully. No asynchronous scheduler,
DMAC IRQ delivery or new raster behavior is introduced.

Version 0.35.0 adds the two-level CALL/RET stack in GIF_DMA_CALL_RET.md.
This page retains the original 0.34.0 five-ID profile and guest reference.

## Registers and wire fields

D2_TADR at 1000a030 is an exact 32-bit word with the existing KSEG MMIO aliases.
It accepts aligned physical main-RAM addresses, not CPU virtual aliases or
SPR sources. Normal mode leaves TADR unchanged. Chain start is CHCR=105
(selected DIR=1, MOD=1, STR=1), DMAE=1 and preloaded QWC=0. A chain resume
with preloaded QWC is outside this profile. Idle CHCR values 0/1/5 are accepted.

A DMAtag is one 16-byte unit fetched from physical RAM at TADR. The low
64 bits select QWC in bits 0..15, ID in bits 28..30 and ADDR in bits 32..62.
Reserved bits 16..25, PCE bits 26..27, IRQ bit 31 and SPR bit 63 must be zero.
The high 64 bits are ignored with TTE off, even when nonzero; neither half
of a DMAtag is forwarded to GIF. TTE/TIE/ASP, CALL/RET and REFS reject.
Every source/tag span must lie within physical RAM. ADDR is aligned and
bounded; this strict lab additionally requires ADDR=0 for CNT and END.

Let T be the current tag address, N=16*QWC and A=ADDR. Selected transitions:

| ID | Name | GIF data source | TADR after this tag's data |
|---|---|---|---|
| 0 | REFE | A, N bytes | T+16, terminate |
| 1 | CNT | T+16, N bytes | T+16+N, continue |
| 2 | NEXT | T+16, N bytes | A, continue |
| 3 | REF | A, N bytes | T+16, continue |
| 7 | END | T+16, N bytes | T, terminate |

MADR ends at the end of the most recent tag's data span, including a
zero-length span. QWC ends at zero; CHCR clears STR, retains MOD/DIR=5 and
latches the last tag's upper 16 command bits into TAG. Thus an END tag yields
CHCR=70000005, whereas REFE yields 00000005. D_STAT bit 2 latches and remains
W1C, with masks/IRQ delivery still unsupported. tags() counts DMAtags and
chains() counts successful chain requests; transfers() includes both modes.
qwords() counts only GIF data quadwords, excluding the DMAtags themselves.
Counters update only on full success; normal transfers retain chain counters.

## Limits, failure and lifecycle

At most 64 DMAtags and 1024 total GIF-data quadwords are accepted per chain.
Zero-QWC chain tags are allowed and still consume the tag budget. A chain
must terminate with END or REFE within both limits. Cycles, missing ends,
late bad tags, source bounds and rejected GIF commands roll back the whole
current request, including any earlier staged raster writes. Previously
committed requests remain intact. Tag/source RAM is not modified. A corrected
chain can be retried from the retained TADR. The finite bound also applies
to self-referencing NEXT chains with zero data.

GIF tags/packets can span normal DMA, chains and direct SQ; DMAtag boundaries
do not reset the GIF parser or imply EOP. The single-threaded synchronous
profile never exposes an active transfer interval. CPU instruction budgets
do not describe hardware bus time. Explicit DMA reset clears TADR and chain
counters without clearing GIF pixels; CPU reset retains attached state.
Helpers restore both prior attachments before returning.

## Original guest and device check

The data packet is unchanged from 0.32.0. CNT carries six setup quadwords
inline, REF references seven rectangle quadwords in the original RAM packet,
NEXT jumps with zero data to an END carrying the final three point quadwords.
Root=00101400; the final END tag is 00101500. Nonzero high tag halves verify
that TTE-off tag data is never treated as GIF payload.

The guest executes 16 SW/LW/setup instructions including BREAK at 0010003c.
Readbacks: v0=70000005, v1=00101540, a0=0, a1=4, a2=00101500.
Final CHCR=70000005, MADR=00101540, QWC=0, TADR=00101500, CTRL=1, STAT=4.
One chain/four DMAtags/16 GIF-data quadwords; GIF sees three tags, 20 values,
15 REGLIST values, five primitives and 6293 pixel writes. All 4096 pixels
match the independent coordinate/color oracle, hash 592cff65. This is
transport equivalence, not a graphics-speed or game-compatibility result.

Vita LEFT expects GIF CHAIN SMOKE PASS and the same yellow/blue/pink rectangles
and cyan point as 0.33.0. The supplied 0.33.0 log/photo confirm normal DMA;
the original four-tag chain guest is now confirmed by the supplied 0.34.0
log/photo (hash 592cff65 and matching registers/counters). Version 0.35.0
LEFT selects the nested guest in GIF_DMA_CALL_RET.md. Host --gif-chain-smoke is added;
all four prior graphics smoke commands remain. 16 additional DMA groups bring
DMA SELFTEST to 40/40; EE=370, IOP=168, SIF=64, GIF=56 and CTest=44.
Coverage includes all selected transitions, tag halves, aliases/widths,
unsupported fields/modes/sources, RAM ends, late transaction rollback,
cycles/tag/data bounds, mixed transports, lifecycle, CPU delay slots,
public step/budgets 1..20 and verifier negative controls.

## Primary references

Pinned PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [Dmac.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Dmac.h): DMAtag fields/IDs and CHCR TAG/TTE/TIE/ASP.
- [Hw.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.cpp): hwDmacSrcChainWithStack/hwDmacSrcTadrInc selected source/TADR transitions, including REFE increment and retained END tag address.
- [Dmac.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Dmac.cpp): channel tag/QWC transfer and CHCR tag latch.

Controller extension, bounds/transaction policy, guest and tests are separately
written code; no upstream DMAC/scheduler function or dependency is imported.

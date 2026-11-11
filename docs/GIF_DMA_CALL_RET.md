# Selected DMA CALL/RET stack in 0.35.0

The synchronous source-chain lab from GIF_DMA_CHAIN.md now adds DMAtag
CALL=5 and RET=6, plus ASR0/ASR1. The fixed GIF target and whole-request
transaction policy remain unchanged. No scheduler, interrupt delivery or
hardware transfer latency is added.

## Stack and registers

ASR0=1000a040 and ASR1=1000a050 are exact 32-bit words with the existing
physical/KSEG MMIO aliases. Stored values must be aligned physical RAM
addresses (the one-past-end value may be stored but cannot source a tag).
Unsupported widths, CPU merge/LQ/SQ and virtual source values reject.
The controller now maps eight selected words. CHCR ASP is bits 4..5 and
can be observed after completion. Selected starts still require CHCR=105,
ASP=0 and preloaded QWC=0; manual nonzero-ASP resume is not implemented.
Stored ASR contents can be nonzero while ASP=0; inactive slots are not returns.

Let T be the tag address and N=16*QWC. CALL first transfers N inline data
bytes at T+16. It saves T+16+N to ASR0 when ASP=0 or ASR1 when ASP=1,
increments ASP and jumps to ADDR. The target is an aligned physical RAM
tag address; existing field/IRQ/PCE/SPR restrictions still apply. A third
nested CALL rejects the whole request rather than approximating overflow.

RET first transfers N inline data bytes. With ASP=2 it takes the return
from ASR1, clears that slot and sets ASP=1; with ASP=1 it takes ASR0,
clears it and sets ASP=0. With ASP=0 it terminates the chain and retains
the RET tag's TADR. Unused nonzero ASRs do not affect an empty RET. The strict
lab requires RET ADDR=0. A popped return address must select a valid tag when
subsequently fetched; returning to RAM end rejects the current request.

END or REFE may terminate before the stack is empty. Such completion retains
outstanding ASRs and ASP in CHCR, along with the last-tag latch and W1C
completion flag. For example, END at depth two reads CHCR=70000025. A later
selected CHCR=105 start explicitly begins at ASP=0; existing inactive ASR
words are retained until overwritten or popped. Normal CHCR=101 clears ASP
and leaves ASRs untouched. No asynchronous active state is exposed.

peak_depth() is lab diagnostics: the maximum CALL depth reached by successful
requests since explicit DMA reset. Rejected requests do not change it.
CPU reset retains controller state; explicit DMA reset clears ASRs, ASP,
peak depth and other DMA registers/counters without clearing GIF pixels.
Existing 64-tag and 1024-data-quadword aggregate limits include CALL/RET
traffic. Repeated nonrecursive calls can reuse the two slots but still obey
the tag budget. Overflow, late bad return data or invalid return targets roll
back the complete current request, including stack and staged raster writes.

## Original guest and device check

The original data packet remains unchanged. The root CALL carries six setup
quadwords and calls subroutine 1; its zero-data CALL enters subroutine 2.
Subroutine 2 REF transfers seven rectangle quadwords, then RET returns to
subroutine 1's RET. Root NEXT reaches END with three final point quadwords.
Seven DMAtags send 16 GIF-data quadwords; peak stack depth is two.

The guest uses 18 instructions, including LW of ASR0/ASR1 and BREAK at
00100044. Final CHCR=70000005, MADR=00101540, QWC=0, TADR=00101500,
CTRL=1, STAT=4, ASP=0, ASR0=ASR1=0, peak=2, chains=1/tags=7/qwords=16.
The GIF stream still sees three tags/one EOP, 20 values/15 REGLIST values,
five primitives/6293 pixel writes. All 4096 pixels match the independent
coordinate/color oracle, hash 592cff65. This verifies transport and stack
behavior, not graphics speed or game compatibility.

Vita LEFT expects GIF CALLRET SMOKE PASS and the same yellow/blue/pink
rectangles and cyan point as 0.34.0. The supplied 0.34.0 log/photo confirm
the prior four-tag chain; the nested guest is now confirmed by the supplied 0.35.0 log/photo
(hash 592cff65, peak=2, final empty stack). Version 0.36.0 LEFT uses
the new GS_TRIANGLES.md packet through the same nested transport.
Host --gif-callret-smoke is added; all five earlier graphics smoke commands
remain. DMA SELFTEST is 56/56, EE=370, IOP=168, SIF=64, GIF=56, CTest=45 in 0.35.0. Current 0.37.0 totals are GIF=104/CTest=47.
The 16 new groups cover nested/inline returns, early termination, empty RET,
source/field/ASR bus rules, overflow and late rollback/retry, invalid returns,
tag limits, lifecycle/source preservation, CPU slots, public step/budgets
1..20 and independent verifier negative controls.

## Primary references

Pinned PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [Hw.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.cpp): hwDmacSrcChainWithStack CALL saves the post-data return, RET pops/clears ASR slots, and empty RET terminates without incrementing TADR.
- [Dmac.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Dmac.h): tag IDs and CHCR ASP/TAG fields.

Stack extension, bounded transactional overflow rejection, diagnostic peak,
guest and tests are separately written; no upstream function or dependency
is imported. TTE/TIE, ASP resumes, REFS/MFIFO, DMAC IRQ, asynchronous timing,
new raster features, full GS VRAM/scanout and game boot remain outside scope.

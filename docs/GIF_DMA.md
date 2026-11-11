# Selected synchronous GIF DMA lab in 0.33.0

An optional owned GifDma attachment lets EE word stores submit a bounded
physical RAM packet to the existing GIF parser. This is a synchronous normal
mode lab profile, not the PS2 DMAC scheduler or a cycle-accurate path 3.
It does not add a per-instruction poll to the timed EE loop. Previous direct
SQ graphics probes remain available on the host.

This page describes the normal-mode profile introduced in 0.33.0. Version
0.34.0 additionally maps TADR and supports the selected source chains in
GIF_DMA_CHAIN.md; 0.35.0 adds ASR0/ASR1 and CALL/RET in
GIF_DMA_CALL_RET.md. The normal guest and its output remain unchanged.

## Selected word registers

Only exact 32-bit words and their KSEG0/KSEG1 aliases are mapped. Without an
attachment they remain unmapped. Reads do not clear flags. Scalar word and
LWC1/SWC1 bus access follows existing CPU rules; byte/half/double/quad/merge
accesses reject. MMIO cannot serve as an ELF segment, instruction source or
DMA source. Other channels, ASR and nearby holes remain outside scope;
TADR is additionally mapped by the 0.34.0 chain extension.

| Address | Register | Selected behavior |
|---|---|---|
| 1000a000 | D2_CHCR | Idle 0/1; only start 101 accepted (selected DIR=1, MOD=0, STR=1) |
| 1000a010 | D2_MADR | Aligned physical RAM address, no SPR bit or virtual source alias |
| 1000a020 | D2_QWC | Prepared value 0..1024; start requires 1..1024 |
| 1000e000 | D_CTRL | Only DMAE bit 0, values 0/1 |
| 1000e010 | D_STAT | Only channel-2 completion bit 2; write-one-to-clear |

Starting requires DMAE=1, a GIF target and a complete main-RAM source span.
QWC counts 16-byte units, including GIF tags. Source MADR is physical even
when the MMIO register itself is reached through a KSEG alias. An address
equal to RAM end can be observed after completion but cannot source a
nonempty request. Starts while disabled reject rather than queue. A zero-QWC
start rejects: the upstream normal-mode 65536-QWC wrap is not approximated.
Unsupported mode bits, IRQ masks and other control/status fields reject.

## Completion, failure and lifecycle

The bounded request is staged against a copy of the current GIF state once
per start. If every source quadword is accepted, that state is committed to
the same shared GIF object; MADR advances by 16*QWC, QWC becomes zero,
CHCR reads 1 (STR clear), and STAT bit 2 latches. Transfer/quadword counters
increase only on success. RAM is read, not modified. A subsequent request
may continue a partial GIF tag or packet; a DMA boundary is not an EOP.
Direct SQ and DMA use the same parser/state in this single-threaded lab.

Any failure, including a malformed final GIF value after earlier drawing
commands, leaves the complete DMA request and target unchanged. An accepted
earlier request remains committed. The caller can correct RAM and retry.
The staging copy is allocated on the heap with checked failure. Each drawing
value keeps the existing bounded 4096-write policy. A start can do bounded
work within one CPU instruction; CPU instruction budgets are not cycle budgets.

Whole-request transactionality and immediate completion are deliberate lab
choices, not hardware DMA bus semantics. There is no visible active interval,
asynchronous queue, bus-error IRQ, DMAC interrupt delivery, chain/tag handling,
stall/MFIFO, cache/TLB, channel arbitration or hardware transfer latency.
CPU reset retains controller attachment/registers, matching existing optional
devices; explicit GifDma::reset clears only DMA state, not GIF pixels.
Diagnostic helpers restore both previous attachments before returning.

## Original guest and checks

The guest uses 17 instructions: write MADR=00101000, QWC=16, CTRL=1, start
CHCR=101, then read CHCR/MADR/QWC/STAT with LW and BREAK at 00100040.
Expected v0=1, v1=00101100, a0=0, a1=4. Final CHCR=1, MADR=00101100,
QWC=0, CTRL=1, STAT=4, one transfer/16 quadwords. No SQ executes in this
guest. The original 0.32.0 mixed PACKED/REGLIST data is reused unchanged:
three tags, 20 register values/15 REGLIST, five primitives/6293 writes.
All 4096 pixels match the independent coordinate/color oracle, hash 592cff65.
This checks transport equivalence, not graphics speed or game compatibility.

LEFT on Vita expects GIF DMA SMOKE PASS and the same yellow/blue/pink/cyan
picture as 0.32.0. The supplied 0.32.0 device log/photo confirm the direct-SQ
path; the 0.33.0 normal DMA guest is now confirmed by the supplied log/photo
(hash 592cff65 and matching counters). Version 0.34.0 LEFT selects the
chain guest in GIF_DMA_CHAIN.md. Host options:
--gif-dma-selftest and --gif-dma-smoke. Automatic Vita tests add DMA SELFTEST
24/24 PASS in 0.33.0 (40/40 in 0.34.0), separately from EE=370, IOP=168, SIF=64 and GIF=56. CTest=43 in 0.33.0, 44 in 0.34.0; current 0.35.0 totals are DMA=56 and CTest=45.

Tests cover mapping/aliases, absent devices, widths/holes, control/mode/source
bounds, disabled/zero starts, completion/W1C, repeat, whole-request raster
rollback, split packets, final RAM word, maximum QWC, source preservation,
reset, merge/LQ/SQ rejection, failed delay-slot SW, misaligned AdES,
public step/budgets 1..20, zero/stopped work and verifier negative controls.

## Primary references

Selected PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [Hw.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.h): D2 and DMAC word addresses.
- [Dmac.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Dmac.h): CHCR STR/MOD and CTRL DMAE fields; DIR has broader channel-specific rules than this strict selection.
- [Dmac.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Dmac.cpp): start gating, normal zero-QWC wrap (unsupported here), STAT low W1C/high toggle (high masks unsupported here).
- [Gif.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Gif.cpp): normal MADR/QWC progression, clearing STR and completion source 2.

Implementation, transaction policy, test guest and tests are original code;
no upstream DMAC engine, scheduler, renderer or new dependency is imported.

# Selected display-register state (0.87.0)

`GsControl::Profile::KernelDisplay` inherits KernelCrt and explicitly adds
PMODE, both DISPFB/DISPLAY pairs, and BGCOLOR. Earlier selections keep their
old address maps and qualification checkpoints. Normal host/Vita ELF loading
still uses the raw profile. This bank records configuration; it does not
read a framebuffer, generate fields or display an SDK image.

## MMIO contract

| Register | Physical address | Unchanged SDK value |
| --- | --- | --- |
| PMODE | 12000000 | 000000000000ff62 |
| DISPFB1 | 12000070 | 0000000000000000 |
| DISPLAY1 | 12000080 | 0000000000000000 |
| DISPFB2 | 12000090 | 0000000000001400 |
| DISPLAY2 | 120000a0 | 001bf9ff0983227c |
| BGCOLOR | 120000e0 | 0000000000000000 |

Only 32/64-bit accesses at these exact bases and their existing KSEG0/KSEG1
aliases are selected. A 64-bit write replaces the raw word; a 32-bit write
replaces its lower half and preserves the upper half. Reserved bits are
retained as bus data. They are not interpreted as enabled rendering features.
All reads mirror CSR, following PCSX2. `display().registers` observes the
actual bank in the table order. Subwords, high lanes, register gaps, external
write registers, merges and quadwords reject before effects.

`display_writes` is separate from CSR/IMR `writes`, CRT `crt_writes` and native
`crt_sets`. Display writes preserve CRT validity, IMR, GIF/parser state,
color/depth/texture, DMA, RAM and IRQ state. SetGsCrt preserves the display
bank. CSR RESET clears timing and display values and soft-resets the GIF
parser while preserving all targets and cumulative counters. Explicit device
reset also clears counters and retains the immutable selection. Accepted CPU
reload detaches the bank; rejected reload preserves it, and held observers
survive detachment.

## SDK evidence

The pinned, unchanged Hello World follows its original instructions, including
JR/delay slots from SetGsCrt and the three display stores. No EE instruction,
PC, register or return value is patched. The original empty-ROM FileIO peer
and its existing SIF callbacks remain in use.

| Boundary | Next PC | Counted EE instructions | Display writes |
| --- | --- | ---: | ---: |
| Returned from SetGsCrt | 00100ff4 | 64221 | 0 |
| Before PMODE SD | 00101004 | 64225 | 0 |
| After PMODE SD | 00101008 | 64226 | 1 |
| After DISPFB2 SD | 0010101c | 64231 | 2 |
| After DISPLAY2 SD | 00101024 | 64233 | 3 |
| Before GIF DMA start | 00101058 | 64246 | 3 |
| Rejected GIF DMA start | 00101058 (fault) | 64247 | 3 |

PMODE ff62 requests EN1=0, EN2=1, MMOD=1, AMOD=1, SLBG=0, ALP=255 and
CRTMD=0. These are the actual SDK bits, independent of comments in its source.
DISPFB2 has FBP=0, FBW=10, PSM=PSMCT32 and DBX=DBY=0: base 0, stride 640
pixels. DISPLAY2 has DX=636, DY=50, magnification 4x2, output counts 2560x448
(640x224 source samples). These fields describe a request, not proof of scanout.

The next real stop is SW opcode ac620000 at init_scr+0x120, writing 0x101 to
D2_CHCR 1000a000. The request uses MADR 0011ed00, QWC 15. Qualification
compares all 240 source bytes with the original ELF's `setupscr.2`. A copy of
the existing decoder accepts the PACKED A+D header and rejects the first data
quadword, FRAME_1 value 000a0000: FBP=0, FBW=10, PSM=0. The current renderer
explicitly requires FBW=1 and retains its separate 64x64 lab targets.

The live DMA transaction rejects atomically: CHCR remains 0, MADR/QWC remain
0011ed00/15, no GIF qwords/packets/pixels or DMA transfers commit, and every
render register and color/depth/texture word matches the pre-start snapshot.
CP0 events remain zero. All six SIF1 submissions and five SIF0 callbacks are
already complete; no callback, semaphore or IRQ is fabricated to pass the stop.

The next graphics work must provide a coherent framebuffer/VRAM model and
handle the real SDK setup packet. Accepting FRAME_1 alone would not establish
compatibility: subsequent ZBUF, coordinates and framebuffer uploads also
exceed the current selected renderer.

## Primary references

- PCSX2 at [c83f7bd88f27f10f865942d2fc38cc7695f250c5](https://github.com/PCSX2/pcsx2/tree/c83f7bd88f27f10f865942d2fc38cc7695f250c5):
  [GS.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS.cpp),
  blob a16d1b924d3e4ada43b0ca5986c6184dc2193c8b, establishes raw page-00
  scalar stores, CSR read mirrors and privileged-bank clearing on CSR RESET.
  [GSRegs.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS/GSRegs.h),
  blob c8d2b89a7671f3a6f4f071a38e7d299efdb146a9, supplies bank layout and fields.
- PS2SDK at [631461f08e9586d31972b9a88a4b1b11a93e1026](https://github.com/ps2dev/ps2sdk/tree/631461f08e9586d31972b9a88a4b1b11a93e1026):
  [ee/debug/src/scr_printf.c](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/debug/src/scr_printf.c),
  blob 413aae83fafb7815388feb4d3f6f1892baa7616f, provides SetVideoMode,
  the setup packet and DMA sequence. Pinned SDK archive/source/ELF checks
  remain in `tools/qualify_ps2sdk.py` and `ci/ps2sdk-probe.json`.

## Automated validation

The mandatory `gs_display` test has 13 groups covering selection isolation,
scalar aliases/lanes, real EE load/store execution, transactional rejection,
CRT/GIF/target/DMA preservation, reset/reload and step/timed/split equivalence.
Release and Debug ASan/UBSan pass 100/100 tests. All 98 canonical reports from
0.86.0 remain byte-identical; all 123 canonical reports, including 25 new
observations, match between Release and Debug. Provenance is excluded because
it records build paths/compiler details. The SDK tool independently checks
instruction bytes, boundaries, field packing and the original DMA packet.

CI also builds and validates an ARMv7 VPK. Candidate publication remains off:
there is no new Vita-visible behavior and no manual device test is requested.

The later [0.88.0 Shared32 renderer selection](GS_VRAM32.md) supplies shared
color/Z storage and passes this first setup DMA. KernelDisplay with Lab64
alone retains the FRAME_1 checkpoint above.

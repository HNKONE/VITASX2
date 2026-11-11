# Mixed GIF PACKED registers in 0.31.0

The fixed 64x64 point/sprite target from 0.30.0 is unchanged. This adds wire
formats and tag sequencing so the guest can mix direct registers and A+D,
without turning the graphics lab into a full GS or game renderer.

Version 0.36.0 additionally accepts PRIM/PRE value 3 for the independent
integer triangle lists in GS_TRIANGLES.md. Version 0.37.0 also accepts triangle IIP (PRIM value 0x0b) in GS_GOURAUD.md.
Original packed wire probes remain.

## Headers and payloads

NLOOP<=64, NREG=1..16 (encoded zero means 16), EOP and PACKED remain selected.
Supported descriptor nibbles: 0=PRIM, 1=RGBA, 5=XYZ2, E=A+D, F=NOP. Each
accepted payload advances the saved index, wrapping at NREG for the next loop.
Rejected words leave index, remaining count, GS state and pixels unchanged.
The complete tag is checked before PRE can alter PRIM/pending vertices.
PRE accepts selected PRIM 0/6 for nonempty tags. Zero-loop PRE does not alter
GS; the lab still validates header fields/descriptors even for zero loops.
Without PRE, PRIM command bits must be zero in this strict subset.

| Descriptor | Quadword layout and selected restrictions |
|---|---|
| PRIM 0 | Low 11 bits; only point=0/sprite=6, remaining bits zero |
| RGBA 1 | R/G/B/A in low byte of each 32-bit lane; padding zero |
| XYZ2 5 | X in lane 0 low 16, Y in lane 1 low 16, Z in lane 2; integer XY, Z=0, ADC=0, padding zero |
| A+D E | Raw low 64-bit data plus 8-bit high address as before |
| NOP F | All 128 payload bits ignored |

PACKED RGBA uses Q=1.0 (bits 3f800000), independent of previously written A+D
RGBAQ.Q. STQ is absent, so GIF's internal packed Q cannot acquire another value.
Packed XYZ2 converts its separate X/Y lanes into the GS XYZ representation;
ADC skip is not silently converted into a draw. Nonzero Z/ADC and fractional
XY reject before vertex effects. Unsupported modes/registers still reject.

writes() counts accepted payloads, including NOP. ad_writes() counts their A+D
subset; pre_updates() counts applied tag PRE commands separately. PRE is not
an extra payload or quadword. EOP completes only after its accepted payloads.
CPU reset preserves descriptors/index along with the existing stream/image;
device reset clears them. GS integer clipping/mask and reset policy are
unchanged; PRIM writes retain the lab's pending-vertex reset behavior.

## Original mixed guest example

1. A+D setup tag: FRAME, SCISSOR, XYOFFSET, TEST (four payloads, EOP=0).
2. PRE PRIM=6 tag, four loops of RGBA/XYZ2/XYZ2: background and three sprites.
3. Final PRIM/RGBA/XYZ2 tag sets point primitive and paints the white point;
   EOP=1 closes the packet.

All data is read from RAM by a guest LQ/SQ loop. Expected GIF PACKED SMOKE PASS:
EE=138, BREAK PC=0010002c, v0 low=0000034000000380/high=0, 22 quadwords,
three tags/one EOP, 19 payloads/four A+D/one PRE, nine vertices/five primitives,
6273 pixel writes, remaining/index=0. Final descriptor word=510/NREG=3.
All 4096 pixels match a separate coordinate/color oracle. Hash=a5795375.
The native PPM preview is a nearest-neighbor enlargement, not a Vita photo.

In Vita 0.31.0 LEFT shows orange, purple and teal rectangles and an isolated white point.
The 0.30.0 red/green/blue/yellow picture was confirmed by the supplied Vita
photo; the 0.31.0 packet/display is also confirmed by the supplied log/photo
(hash a5795375 and matching counters). In 0.32.0 LEFT selects GIF_REGLIST.md; 0.33.0 uses GIF_DMA.md, 0.34.0 uses GIF_DMA_CHAIN.md and 0.35.0 uses GIF_DMA_CALL_RET.md.
Old --gif-smoke
and --gif-ppm retain that first reference (hash e806e93d). New host options:
--gif-packed-smoke, --gif-packed-ppm FILE. Per-file test outputs are retained.

In 0.31.0, 16 extra groups bring GIF to 40; CTest=40. Current 0.37.0 totals
are DMA=56, GIF=104, CTest=47, EE=370, IOP=168, SIF=64. PACKED coverage
includes mixed cycles, PRE atomicity/zero loops, all RGBA lane bytes, Q,
reserved fields, XYZ boundaries/ADC rejection, NOP, paused cycles/reset,
CPU SQ alias/slot behavior, public step/budgets 1..32 and verifier negatives.

## Primary references

Pinned PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [GSRegs.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSRegs.h): GIFTag, packed PRIM/RGBA/XYZ2/A+D/NOP fields and ADC position.
- [GSState.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSState.cpp): packed RGBA Q handling, XYZ2 skip selection, Transfer Q/PRE for nonempty tags and zero-loop handling.

Implementation, limits, packet, raster target and tests are original lab code.
No upstream transfer engine or renderer is imported; textures, triangles,
interpolation, blending/depth, asynchronous DMA, GS VRAM/scanout/timing and game boot remain
outside this selected profile. ADC skip remains explicitly unsupported.

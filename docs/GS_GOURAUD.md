# Selected integer Gouraud triangles in 0.37.0

The 0.36.0 integer triangle coverage is unchanged. This extension accepts
PRIM register value 0x0b: primitive ID=3 (triangle list) plus IIP bit 3.
It does not introduce primitive ID 11. Points/sprites with IIP still reject,
as do texture, fog, blending, antialias and context attributes. A+D, direct
PACKED/REGLIST and nonempty PACKED PRE can select this mode.

## Color and rounding policy

Each accepted XYZ2 captures current RGBA bytes for that vertex. The first
two colors stay with the two saved positions even if RGBAQ changes later.
The third vertex's current color completes the list. Winding normalization
swaps position/color pairs together. Q is retained in RGBAQ but is not an
interpolation input for this untextured path.

For a covered pixel center, signed edge equations produce nonnegative
barycentric weights wA,wB,wC whose sum is D=4*abs(integer signed area).
Each raw RGBA channel is floor((wA*cA+wB*cB+wC*cC)/D). Products and sums use
unsigned 64-bit arithmetic after coverage validation. No floating-point
rounding mode, nearest rounding, gamma conversion, alpha scaling or blending
is applied. Uniform vertex colors are identical to the flat path. Clipping
and SCISSOR retain weights from the original vertices; FRAME FBMSK composes
the interpolated result with destination bits. Per-pixel colors do not write
back to RGBAQ or any other GS register.

This is a deterministic integer lab policy, not a hardware-accurate GS color
or subpixel pipeline. Flat PRIM=3 still uses current third-vertex color and
avoids per-channel interpolation. Coverage, shared-edge rules, degeneracy
and the maximum 4096 pixel writes per primitive remain from GS_TRIANGLES.md.

## Lifecycle and atomicity

CPU reset retains pending positions and their captured colors. PRIM/device
reset abandons the pending list; same-value PRIM and nonempty PRE do so too.
Zero-loop PRE leaves it intact. Rejected XYZ/PRIM fields leave both colors
available for corrected retry. REGLIST still preflights both real halves.
Whole-request DMA copies include cached vertex colors, so an existing prefix
can be completed through DMA and a late failure rolls back all new shaded
pixels. No per-instruction GS polling/work enters the EE benchmark.

## Original nested-DMA image

The original 18-instruction CALL/RET guest sends 23 quadwords: 10 setup,
10 referenced Gouraud and three final point quadwords through seven DMAtags.
Gouraud NREG=6/descriptors=515151 repeats RGBAQ/XYZ2 for all three vertices.
Final stack is empty with peak=2; CHCR=70000005, MADR=00101540,
TADR=00101500, QWC=0, STAT=4. GIF sees three tags/one EOP, 30 values
(9 AD/21 RL), 12 vertices/five primitives/5125 pixel writes. Hash=5f02d925.

All 4096 pixels are verified with closed-form coordinate weights, separately
from the renderer's edge walker. Coverage is the same as the old flat scene:

| Triangle | Weights for original A/B/C vertex order | Denominator |
|---|---|---|
| (6,6),(30,6),(6,30) | 70-2x-2y, 2x-11, 2y-11 | 48 |
| (58,38),(58,14),(22,14) | 6y-81, 4x-6y-5, 230-4x | 144 |
| (8,42),(48,58),(8,58) | 575-10y, 4x-30, 10y-4x-385 | 160 |

The native PNG assets/gif-gouraud-0.37.0.png is a nearest-neighbor enlargement
of the actual host target, not a Vita photo. LEFT expects GIF GOURAUD SMOKE
PASS and three triangles with color gradients plus the cyan point. Host adds
--gif-gouraud-smoke and --gif-gouraud-ppm FILE. Every prior probe is retained.
The supplied 0.37.0 Vita log/photo confirm Gouraud execution and display: all
104 GIF groups pass, counters/hash match, and the three gradients are visible.
Version 0.38.0 adds strips/fans; see GS_STRIPS_FANS.md.

24 new GIF groups bring GIF to 104/104; DMA=56, EE=370, IOP=168, SIF=64,
CTest=47. Tests cover wire paths, independent RGB/alpha formulas, six vertex
orders with associated colors, uniform equivalence to flat, cached colors/Q,
all 256 channel values in every RGBA lane, floor rounding, shared planes,
clipping/masks, mode/PRE/reset lifecycle, rejected third vertices, REGLIST,
DMA color-prefix/late rollback, fields, full image, step/budgets and negatives.
The old flat rejection case is updated because triangle IIP is now supported.

## Primary reference and limits

Pinned [PCSX2 GS/GSRegs.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSRegs.h)
defines primitive ID 3, IIP bit 3 and raw RGBAQ channel fields. The color
cache, integer interpolation/floor rule, packet and independent references
are original code; no upstream shader/renderer or new dependency is imported.
Textures/perspective, depth/blending, strips/fans, GS VRAM/scanout, new DMA
timing/IRQ and game boot remain outside this selected lab profile.

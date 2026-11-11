# Selected flat integer triangles in 0.36.0

The fixed 64x64 software target now accepts PRIM=3 (triangle list), alongside
point=0 and sprite=6. The PRIM wire descriptor remains 0; value 3 is a primitive
selection, not a newly supported GIF descriptor. PACKED PRE and direct/raw
PRIM paths accept 0/3/6 with the same strict attribute-bit validation.

Version 0.37.0 adds optional IIP shading in GS_GOURAUD.md. This page
retains the original flat policy and reference; that 0.36.0 guest is now
confirmed by the supplied log/photo (hash 9d9cc0c5).

## Assembly and raster policy

Three accepted XYZ2 writes form one triangle. The first two only save vertices;
the third consumes the list, increments the primitive counter and draws with
the current flat RGBAQ color. There is no strip/fan reuse or interpolation.
Every PRIM write clears pending vertices, even a same-value write; zero-loop
PRE still does not apply PRIM. CPU reset retains device state; explicit device
reset clears both saved vertices. pending_vertices() exposes the count 0..2.

Selected XYZ remains integer-aligned 12.4 XY, Z=0. XYOFFSET is subtracted
before coverage. Coverage uses pixel centers (x+1/2,y+1/2), normalizes winding,
and includes top/left edges while excluding their complementary bottom/right
edges in screen Y-down coordinates. Edge arithmetic is signed 64-bit integer;
bounding loops are clipped to 64x64 before iteration. Each completed triangle
performs at most 4096 pixel writes. Collinear/repeated vertices consume one
primitive with zero pixel writes. Existing inclusive SCISSOR and FRAME FBMSK
composition still apply, including raw alpha and fully masked write counts.

This is an explicit integer lab policy, not a hardware-accurate GS subpixel
rasterizer. Gouraud, texture coordinates, perspective, depth/blending, ADC
skip, line/strip/fan primitives and GS VRAM/scanout remain unsupported.
No renderer, shader or upstream raster function is imported.

## Transactions and ownership

Malformed XYZ/PRIM data leaves the current parser and both pending vertices
unchanged, permitting retry. REGLIST preflights both real halves before
either can complete a triangle. The existing whole-request DMA staging copies
the complete target/vertex state; late bad payloads roll back earlier staged
triangles as well as DMA stack/counters. No new per-instruction poll or GS work
is added to the EE benchmark.

## Original nested-DMA example

The original 18-instruction nested CALL/RET guest now sends a new 20-quadword
packet: nine A+D setup/background/PRIM writes, 12 raw REGLIST values for
three triangles, and three final point values. Seven DMAtags distribute
10 inline + 7 referenced + 3 final quadwords. Stack peak=2, final ASP=0,
ASR0=ASR1=0, CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0, STAT=4.
BREAK remains 00100044. GIF sees three tags/one EOP, 24 values (9 AD/15 RL),
12 vertices/five primitives, 5125 pixel writes. Hash=9d9cc0c5.

Every pixel is checked with independently written closed-form inequalities:

| Shape | Coordinates | Pixel-center reference inside bounds |
|---|---|---|
| Yellow | (6,6),(30,6),(6,30) | x>=6, y>=6, x+y<35 |
| Blue | (58,38),(58,14),(22,14) | 22<=x<58, 14<=y<38, 4x-6y>=5 |
| Pink | (8,42),(48,58),(8,58) | 8<=x<48, 42<=y<58, 10y-4x>385 |
| Cyan point | (56,52) | one exact pixel |

Triangle write counts are 276, 432 and 320; background=4096, point=1.
The native PNG is a nearest-neighbor enlargement of the actual host target,
not a Vita photo: assets/gif-triangles-0.36.0.png. LEFT expects GIF TRIANGLE
SMOKE PASS and yellow/blue/pink triangles with one cyan point. Host options:
--gif-triangle-smoke and --gif-triangle-ppm FILE. All previous probes remain.
The 0.36.0 flat path and 0.37.0 Gouraud path are confirmed by device logs/photos.
The 0.38.0 strip/fan extension in GS_STRIPS_FANS.md still needs
physical testing. The flat host command/image remain available.

24 new GIF groups bring GIF to 80/80; EE=370, IOP=168, SIF=64, DMA=56,
CTest=46. Checks include all six vertex permutations and right-triangle
side lengths 1..16 against a separate formula, shared-edge ownership,
one-pixel complements, flat color, degeneracy, extreme/negative clipping,
scissor/masks, independent lists, PRIM/reset lifecycle, third-vertex retry,
REGLIST/DMA atomicity, PRE/unsupported fields, complete-frame reference,
public step/budgets 1..20 and verifier negatives.

## Primary reference and scope

Pinned PCSX2 [GS/GSRegs.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSRegs.h)
defines GS_TRIANGLELIST=3 and PRIM/IIP/TME/context fields. The selected integer
assembly/coverage rule, bounds, tests, nested guest packet and independent
image reference are original code. This does not add game boot or claim
hardware GS accuracy; previous DMA timing/IRQ limits remain unchanged.

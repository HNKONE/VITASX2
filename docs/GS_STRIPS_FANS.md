# Selected integer triangle strips and fans in 0.38.0

PRIM=4/5 selects untextured flat strip/fan; 12/13 enables IIP (bit 3).
Other PRIM attributes still reject. These values work through A+D, direct
PACKED, REGLIST and nonempty PACKED PRE. No upstream renderer is imported.

## Assembly

The first two XYZ2 writes cache position and current RGBA. Every subsequent
XYZ2 completes one triangle. Strips use the previous two vertices then retain
the previous second/new vertex. Fans use the initial hub, previous rim and
new vertex, then retain the hub/new rim. The cache holds at most two entries.
Positions and RGBA move together; RGBAQ's Q remains unused. Flat triangles
use the newest vertex's color. Winding normalization in the existing
rasterizer removes the need for a strip parity flag in this unculled lab.

Zero-area and off-target triangles consume/advance vertices in the same way
as visible triangles. GIF tags and EOP do not flush a shared vertex cache.
Explicit PRIM writes (even the same mode), nonempty PRE and GS reset clear
the pending count. Empty PRE and CPU reset retain device state. This explicit
PRIM restart behavior is the established lab policy, not a new hardware claim.

Each rejected quadword leaves the parser, registers, pixels and vertex cache
unchanged. REGLIST validates both halves before applying either. GIF DMA
stages a complete request on a device copy, including the cached vertices;
failure commits no part of that request. Successful retry continues from the
previously committed edge or hub.

## Raster policy

Retain 0.36/0.37 pixel-center integer coverage, top/left ties, signed-64-bit
edges, nonnegative barycentric RGBA/floor division, XYOFFSET, inclusive
SCISSOR and FRAME bit mask. Each triangle visits at most 4096 target pixels.
No textures, depth, alpha blending, ADC skip, subpixel coordinates, VRAM
layout, hardware scanout or PS2 game compatibility is implemented here.

## Independent image oracle

The top rectangle spans x=[6,58), y=[6,24) and uses a six-vertex strip:
(6,6), (6,24), (32,6), (32,24), (58,6), (58,24).
Its vertex channels are R=4x, G=4y, B=240-2x, A=255. Every covered pixel
therefore has R=4x+2, G=4y+2, B=239-2x, A=255.

The bottom rectangle spans x=[10,54), y=[34,58) and uses a six-vertex fan:
hub (32,46), rim (10,34), (54,34), (54,58), (10,58), (10,34).
Vertex channels are R=4x, G=240-4(y-34), B=4y, A=255. Every covered pixel
has R=4x+2, G=238-4(y-34), B=4y+2, A=255. These direct formulas do not
use renderer edge or barycentric functions. Their smooth color planes
deliberately hide internal edges; write counts also detect doubled edges.

Background RGBA word is ff282018; the marker at (58,60) is ffe0f050.
The full 4096-word target is checked, not just a hash. Expected FNV-1a
checksum is d68bc60d; 936 strip + 1056 fan + 4096 background + 1 point
= 6089 pixel writes. There are 15 vertices and 10 primitives (eight mesh
triangles, background sprite, marker point).

The original EE guest executes 18 instructions and sends 29 quadwords via
seven nested CALL/RET DMA tags, peak=2/final ASP=ASR0=ASR1=0. GIF sees five
tags/one EOP, 37 values (10 AD, 27 REGLIST). Final CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0 and STAT=4. LEFT runs this guest on Vita;
host options are --gif-strip-fan-smoke and --gif-strip-fan-ppm FILE.

## Validation

24 new groups bring GIF to 128, with EE=370, IOP=168, SIF=64 and DMA=56
unchanged. Tests include all four wire paths, rejected attributes, strip/fan
cache behavior, direct full-frame channel formulas, expanded-list comparisons,
flat newest-vertex color, all RGBA lanes, degeneracy, winding, cache resets,
rollback and retry, clipping/masks, maximum-loop streams and extreme bounds.
Guest checks cover nested-DMA rollback, zero/stopped work, step, budgets 1..20
and deliberate wrong-count/attachment/pixel verifier failures. 48 host CTest
cases pass with ASan/UBSan; leak detection is disabled locally because ptrace
prevents LeakSanitizer from running. GitHub CI retains its sanitizer defaults.
The Vita VPK is compiled with the existing pinned SDK; physical testing of
0.38.0 is confirmed by the supplied log/photo (all groups, d68bc60d, panel
placement). Version 0.39.0 adds draw suppression; see GS_ADC_XYZ3.md. Prior probes and release branches are retained.

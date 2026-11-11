# Selected integer lines in 0.40.0

| PRIM | Assembly | Color |
| --- | --- | --- |
| 1 | Independent line pairs | Newest vertex RGBA |
| 2 | Line strip, retain newest endpoint | Newest vertex RGBA |
| 9 | Independent line pairs | Interpolate both vertex RGBA |
| 10 | Line strip, retain newest endpoint | Interpolate both vertex RGBA |

These values work through A+D, direct PACKED, REGLIST and nonempty PACKED
PRE. Unsupported attributes still reject, including textures, fog, blending,
antialiasing and context selection. IIP points/sprites remain unsupported.
No upstream rasterizer or shader function is imported.

## Assembly and suppression

The first XYZ2/XYZ3 captures position/current RGBA without completing a line.
Every second vertex completes a line list pair. A strip instead completes
on every subsequent vertex and retains that endpoint and its color. Q is
retained in RGBAQ but unused. A zero-length line completes without pixels;
the newest position/color still replaces the strip's retained endpoint.

All four ADC/XYZ3 paths use the common kick logic from GS_ADC_XYZ3.md.
Suppression on an incomplete prefix is not sticky. Suppressing a completion
consumes the list pair or advances the strip without raster work, increments
skipped_primitives, and allows the next ordinary kick to draw normally.

EOP/tag boundaries preserve the endpoint. Explicit PRIM writes and nonempty
PRE restart assembly; empty PRE does not. CPU reset retains its attached
device, and GS reset clears caches/counters. REGLIST preflights both values;
whole-request DMA staging copies endpoint/color/skip state, so failures leave
previously committed prefixes intact for retry.

## Deterministic lab raster policy

Integer XY/XYOFFSET restrictions are retained. Unlike triangles' pixel-center
barycentrics, this line policy selects integer grid positions explicitly.
For endpoint difference dx/dy, let a=abs(dx), b=abs(dy), L=max(a,b). If L=0,
there are no covered pixels. Otherwise iterate n=0..L-1, including the start
and excluding the terminal endpoint:

- x = first_x + sign(dx) * floor((a*n + floor(L/2))/L)
- y = first_y + sign(dy) * floor((b*n + floor(L/2))/L)

This selects the nearest minor-axis displacement; exact halves round away
from the start. Reversing a line can change tie ownership as well as which
endpoint is excluded. Two adjacent strip segments own their shared endpoint
once. Arbitrary self-overlaps and crossings can still write a pixel again.
All products/divisions are integer; no host float or FPU environment is used.

IIP channels use floor(((L-n)*first_channel + n*last_channel)/L), including
raw alpha without blending. XYOFFSET is applied when each vertex is consumed.
Clipping/SCISSOR do not rescale n or the gradient. FRAME mask is applied by
the existing pixel writer. With the selected fields, cached coordinates lie
in [-4095,4095], so each line uses at most 8190 iterations. The major axis
advances once per iteration, limiting writes into the fixed target to 64.

This is an original lab policy, not a claim of PS2 GS diamond-exit/subpixel
accuracy. No textures, depth buffer, alpha blending, GS VRAM/scanout, timing,
JIT or game boot is added.

## Guest and independent full-frame oracle

LEFT runs an original 18-instruction EE guest using seven nested CALL/RET
DMAtags, 34 GIF quadwords, peak=2/final ASP=ASR0=ASR1=0. Final CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0, STAT=4. GIF: eight tags/one EOP,
37 values (13 AD, one direct PACKED, 23 REGLIST), 18 vertices, 13 primitives,
one skip and 4361 pixel writes. Final marker is at (58,58).

- A closed IIP strip draws a frame through (6,6), (58,6), (58,30), (6,30),
  (6,6). Vertex channels R=4x, G=4y, B=240-2x, A=255 are exact at every
  integer covered point. Four half-open edges write 152 pixels once each.
- Two flat lines form X: (16,10)->(48,26) in ff40c8e8 and
  (16,26)->(48,10) in ffdf8840. Their direct reference conditions are
  x in [16,48), y=10+ceil((x-16)/2) and y=26-ceil((x-16)/2).
  They write 64 pixels; the second wins at their two shared pixels.
- A flat strip begins at (2,38), suppresses the bridge to (6,54) via XYZ3,
  then draws (18,42), (30,54), (42,42), (54,54) in ffc068d8. Its four
  diagonals use direct reference equations y=60-x, x+24, 84-x and x,
  each over its own 12-column interval; 48 visible writes.
- Background is ff282018 (4096 sprite writes), marker ffe0f050 (one point).

Every one of the 4096 target words is checked using these separate coordinate
formulas, not renderer displacement/interpolation helpers. FNV-1a checksum:
334d53b5. 4096+152+64+48+1=4361 writes. Host options --gif-line-smoke and
--gif-line-ppm FILE export the actual target; the PNG is nearest-neighbor
enlargement. All earlier probes are retained.

## Verification

24 new groups bring GIF to 176, with EE=370, IOP=168, SIF=64 and DMA=56
unchanged. Independent integer half-cell inequalities validate all 1089
endpoint offsets in [-16,16]^2 across eight octants. Explicit tie vectors,
all 256 channel values in each RGBA lane, gradient directions, zero length,
clipping/masks/extreme offsets, skip paths, cache lifecycle, REGLIST/DMA
retry, guest SQ slots, a 64-loop strip, nested rollback, step/budgets 1..20
and deliberate verifier failures are covered. All 50 host CTest cases pass
with ASan/UBSan; locally detect_leaks=0 is needed because ptrace prevents
LeakSanitizer, while CI's sanitizer defaults remain unchanged.

The pinned VitaSDK builds VPK 04.00/HNKVITA02. The supplied 0.40.0 log/photo
confirm all groups, line counters/hash 334d53b5 and the reference shapes.
Version 0.41.0 adds selected alpha blending; see GS_ALPHA_BLEND.md.

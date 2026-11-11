# Selected fractional fixed UV in 0.48.0

This extends [GS_TEXTURE.md](GS_TEXTURE.md), texture functions and addressing.
UV now accepts the full unsigned 10.4 input: raw values 0..16383 represent
0..1023+15/16 texels. A+D/REGLIST U uses bits 0..13, V bits 16..29; PACKED
U uses low bits 0..13, V low bits 32..45, with high half zero. Reserved bits
and packed padding still reject before current-quadword effects. Odd final
REGLIST high halves are ignored. No new registers, counters or GS storage.

## Preserve fractions until sampling

The first sprite vertex caches raw U/V instead of dividing by 16. The
completing vertex supplies the other raw endpoint. For one axis with raw
endpoints A,B at integer screen coordinates x0,x1 and pixel center x+1/2:

    nearest_texel = floor((2*A*(x1-x0) + (B-A)*(2*x+1-2*x0))
                          / (32*(x1-x0)))

Inside a nonempty sprite the numerator and denominator have equal signs,
so defined C++ signed division yields the required nonnegative floor, even
for reversed XY/UV. Signed 64-bit intermediates are bounded by the existing
integer XY and fourteen-bit UV limits. Division by zero is avoided by
existing zero-area/clipped loop bounds. This is exact rational nearest
sampling in the lab, not a claim of complete GS subpixel precision.

Truncating endpoints before interpolation is incorrect: a three-pixel span
from raw 15 to 17 (15/16 to 17/16 texels) must fetch indices 0,1,1. The prior
integer-only profile rejected those inputs; it never attempted this path.
Existing integer endpoints are multiples of 16, so cancelling the common
factor reproduces every previous selected nearest result exactly.

Coverage, integer XY/XYOFFSET, scissor, reversed axes, ADC/XYZ3 and assembly
policies remain. Fractional UV is not fractional XY. Address modes run after
this final floor; TFX/alpha/depth/blend use the resulting texel as before.
Nearest remains the only TEX1 selection: no half-texel shift, bilinear,
mipmap, perspective/STQ, textured triangles or new formats. TME-off bypasses
sampling. CPU reset retains attached GS state, including raw cached UV; GS
reset clears it. Pending fractions/current UV and targets participate in
existing heap-staged DMA transactions.

## Original guest and independent frame

LEFT uploads an original 16x16 pattern: R=16+15u, G=16+15v, B=224 or 48
for odd/even floor(u/2)+floor(v/2), A=128. Other texels remain zero. It
draws eight 12x20 DECAL/TCC=1 sprites with ABE off: x0=4+14*c, y0=4+26*r,
raw phase p=4*c (0,1/4,1/2,3/4 texel), Z=100+100*r+c. Top UV endpoints
are (p,p)..(128+p,128+p); bottom endpoints are reversed. Background
ff282018/Z=0; final cyan point ffe0f050 at (60,60), Z=ffffffff.

Independent specialized formulas for local pixel i=x-x0,j=y-y0:

- Top U=floor((3p+16*(2i+1))/48), V=floor((5p+16*(2j+1))/80).
- Bottom U=floor((3*(128+p)-16*(2i+1))/48),
  V=floor((5*(128+p)-16*(2j+1))/80).

All texture indices stay inside the uploaded pattern. Every word of all
three 4096-word surfaces is compared against independent coordinate/layer
formulas without calling the renderer's interpolation or sampling helpers.
Native PNG comes from actual guest/DMA/GIF output, not a substituted image.

18 EE instructions, seven DMA tags/139 quadwords, peak=2/final empty stack;
four GIF tags/one EOP, 72 values (69 A+D/three REGLIST), 64 IMAGE payloads,
256 texels/one upload, 1920 samples, 19 vertices/10 primitives, 6017 color/Z
writes, no blends. CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0, STAT=4.
Color 94ecc515, depth b64de9a1, texture bef5cd25. Depth matches 0.47.0
because the rectangles and completing Z values have the same layout.
Host: --gif-uv-smoke / --gif-uv-ppm FILE. Earlier probes are retained.

## Verification and boundaries

26 groups bring GIF to 402; 58/58 CTest cases pass with ASan/UBSan. Tests
retain every 14-bit value in each UV lane through A+D/PACKED/REGLIST;
nearest constants exhaust 16384 values under REPEAT/CLAMP. All 16x16
endpoint phase pairs are tested at widths 1,3,7,64, three integral ranges,
reversed XY and reversed UV independently per axis (460800 samples).
Boundary literals, mixed regions, clipping/offset, strict non-UV controls,
alpha/TFX/Z, TME/ADC/degenerate/off-target, live IMAGE prefixes, reset,
REGLIST preflight, DMA rollback/retry, complete target oracles, budgets
1..20 and damaged verifiers pass. Earlier fraction rejection fixtures now
exercise only still-reserved fields. Previous integer address/TFX/DECAL
frames, complete targets, hashes and work counters remain exact.

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c, GS/GSState.cpp
GIFPackedRegHandlerUV/GIFRegHandlerUV confirmed full fourteen-bit lane
preservation. The scalar interpolation/oracles/guest are separately written;
no upstream rasterizer or SIMD routine is imported. Incoming 0.47.0 device
log/photo confirmed the preceding release. The subsequent 0.48.0 device
log/photo confirm this scene, hashes and every regression group.
[GS_BILINEAR.md](GS_BILINEAR.md) documents the 0.49.0 filtering extension. No shared/swizzled VRAM, filtering, perspective, full hardware
raster precision, JIT, BIOS or PS2 game boot is added.

# Selected texture addressing in 0.47.0

This extends [GS_TEXTURE.md](GS_TEXTURE.md) and
[GS_TEXTURE_FUNCTIONS.md](GS_TEXTURE_FUNCTIONS.md). Context 1 still uses
a separate 64x64 PSMCT32 slot, nearest sampling and integer fixed-UV sprites.
CLAMP_1 (A+D register 08) now selects each axis independently. Reset remains
5 (CLAMP/CLAMP). No extra storage, transfer types or primitive types.

## Fields and equations

| Field | Bits | Selected meaning |
| --- | --- | --- |
| WMS | 0..1 | U mode 0..3 |
| WMT | 2..3 | V mode 0..3 |
| MINU / MAXU | 4..13 / 14..23 | U bounds or AND mask / OR fix |
| MINV / MAXV | 24..33 / 34..43 | V bounds or AND mask / OR fix |
| Reserved | 44..63 | Zero required |

For nonnegative interpolated integer coordinate c, fixed dimension 64:

| Mode | Result | Active region fields |
| --- | --- | --- |
| 0 REPEAT | c AND 63 | Ignored |
| 1 CLAMP | min(c,63) | Ignored |
| 2 REGION_CLAMP | min(max(c,MIN),MAX) | 0≤MIN≤MAX≤63 |
| 3 REGION_REPEAT | (c AND MIN) OR MAX | MIN/MAX each 0..63 |

MIN in REGION_REPEAT is a bit mask; MAX is a bitwise OR fix, not addition.
They may overlap and need not describe an ordered interval. Zero masks,
zero-width clamp intervals and overlapping mask/fix bits are valid.
REPEAT/CLAMP retain ignored fields with all ten bits, including inverted
values, without interpreting them as texture addresses. Switching modes
is a single validated write: invalid latent active fields reject before
registers, cached vertices, targets or counters change. Corrected retries
work on the same GIF payload. Direct PACKED/REGLIST descriptor 8 remains
unsupported; selected CLAMP controls are A+D only.

The strict ≤63 region limit is a lab memory policy. Hardware and full
PCSX2 can address regions outside a nominal texture dimension, but this
lab has no shared/swizzled VRAM behind the fixed slot. It rejects those
configurations rather than aliasing/truncating them. Reserved bits also
reject even where hardware ignores them. No signed/fractional UV extension:
input UV stays integer aligned, 0..1023 per endpoint.

Address selection occurs after the existing unclipped pixel-center affine
UV calculation and target/scissor coverage, before fetching the texel and
applying TFX. It does not renormalize UV after clipping. Reversed XY/UV keep
the existing interpolation. CLAMP changes between endpoints apply when the
second endpoint completes, retaining the first UV. Sampled RGBA then uses
the prior TFX, alpha/depth/PABE/blend/FBA/FRAME path. TME-off bypasses
addressing; sample counters keep their prior semantics. DMA stages the
entire GS state including CLAMP and pending vertices. CPU reset retains
the attached device; GS reset clears it and restores CLAMP/CLAMP.

## Original guest and independent frame oracle

LEFT uploads a 64x32 pattern at (0,0): R=16+3u, G=16+7v, B=224 or 48 for
odd/even floor(u/8)+floor(v/4), alpha=128; all other texture words remain
zero. Eight IMAGE tags each have 64 payload quadwords and continue the
same upload. The upload fits the existing bounded 1024-quadword DMA limit.

The frame has four 12x20 columns (x0=4+14*m) and two rows (y0=4+26*r).
U modes m=0,1,2,3 have region fields respectively ignored, ignored,
MIN=16/MAX=47 and mask=15/fix=32. V is CLAMP on top, REGION_REPEAT with
mask=7/fix=16 below. Every rectangle has UV (0,0)..(96,32), DECAL/TCC=1,
ABE off, Z=100+100*r+m. Background is ff282018/Z=0. Last is a cyan point
ffe0f050 at (60,60), Z=ffffffff. No alpha/depth rejections or blends.

The specialized reference derives raw U=4+8*(x-x0), V=floor((8*(y-y0)+4)/5).
Column U is raw%64, min(raw,63), bound(raw,16,47), or 32+raw%16; row V is
raw V or 16+raw V%8. It does not call renderer sampling/interpolation helpers.
Every word of all 4096 color, 4096 depth and 4096 texture entries is checked
against independent coordinate/layer formulas. The native PNG comes from
actual guest/DMA/GIF execution, not a replacement host image.

18 EE instructions; seven DMA tags/602 quadwords, peak=2, final empty stack;
11 GIF tags/one EOP, 80 values (77 A+D, three REGLIST), 512 IMAGE payloads,
2048 texels/one upload, 1920 samples, 19 vertices/10 primitives, 6017 color/Z
writes and zero blends. CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0,
STAT=4. Color 01a6b925, depth b64de9a1, texture 4599b0c5. Host:
--gif-address-smoke / --gif-address-ppm FILE. Earlier probes are retained.

## Verification and boundaries

27 new groups bring GIF to 376; 57/57 CTest cases pass with ASan/UBSan.
Tests cover all 16 mixed U/V modes over every integer UV 0..1023, all 4096
mask/fix pairs with 64 residues per axis (524288 samples), and all 2080
ordered intervals with 64 inputs per axis (266240 samples). A separate
bit-by-bit oracle checks OR-mask behavior; literal overlapping fields catch
addition instead of OR. Field validation, ignored ten-bit values, activation,
reserved bits, direct descriptor rejection, pending state/reset, reversed
clipping, TME bypass, selected alpha/TFX, live upload prefixes, REGLIST
preflight, DMA rollback/retry, complete guest targets, budgets 1..20 and
damaged verifiers are checked. Previous TFX/DECAL/depth scenes remain exact.

Semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c, GS/GSRegs.h CLAMP layout,
GS/Renderers/SW/GSRendererSW.cpp WMS/WMT setup and GSDrawScanline.cpp
repeat/clamp operations. The bounded scalar implementation is separately
written; no upstream renderer/SIMD routine is imported. Incoming 0.46.0
log/photo confirmed the preceding release. The subsequent 0.47.0 device
log/photo confirm this scene, all hashes and regression groups.
[GS_FRACTIONAL_UV.md](GS_FRACTIONAL_UV.md) documents the 0.48.0 extension.
This does not add shared/swizzled VRAM, fractional or perspective UV,
textured triangles, palettes, filtering/mipmaps, full GS raster precision,
JIT, BIOS or PS2 game boot. The prior Vita SCE link-gap fix remains.

# Selected bilinear filtering in 0.49.0

This extends [GS_FRACTIONAL_UV.md](GS_FRACTIONAL_UV.md) on the fixed
64x64 PSMCT32 sprite lab. A+D TEX1_1 (14) accepts exactly 0 (nearest)
or 60 hexadecimal (MMAG=1, MMIN=1, other fields zero). Equal base-level
min/mag modes avoid needing a LOD-dependent filter choice. Reset remains
nearest. Mixed min/mag, mipmapped filters, MXL/MTBA/K/L/LCM variations and
reserved fields reject atomically. Direct TEX1 descriptors are not added.

## Four neighbors, four-bit weights

Pixel-center affine UV is first quantized down to unsigned 10.4. Nearest
floor is unchanged: floor(floor(raw UV)/16)=floor(raw UV/16). For linear:

1. Subtract 8 raw units (half a texel) on each axis.
2. Take mathematical floor /16 to select x0/y0; weights fu/fv are the
   remainders in 0..15. UV zero therefore selects -1 and 0 with weight 8.
3. Address (x0,y0), (x0+1,y0), (x0,y0+1), (x0+1,y0+1) independently.
4. For each unsigned RGBA byte, interpolate horizontally with floor, then
   interpolate the two row results vertically with another floor.

For taps a,b,c,d and fractions fu,fv:

    top    = floor(((16-fu)*a + fu*b)/16)
    bottom = floor(((16-fu)*c + fu*d)/16)
    out    = floor(((16-fv)*top + fv*bottom)/16)

Each intermediate lies in 0..255; products/sums fit unsigned 32-bit.
This equals signed-delta arithmetic-shift interpolation on byte inputs.
It is deliberately not a single four-tap weighted average: taps 0,1,1,2
with weights 8,8 produce 0 after the two floors, while one average gives 1.
No host floating-point arithmetic, premultiplied-alpha conversion or gamma
conversion is applied. This follows the selected scalar lab policy, without
a claim of complete hardware GS interpolation/raster precision.

Addressing now handles the possible -1 neighbor: REPEAT wraps to 63;
CLAMP saturates at 0; REGION_CLAMP saturates at MIN; REGION_REPEAT performs
the same bitwise AND/OR on wrapped low bits. The upper derived neighbor
may be 1024 even though input UV has at most 1023+15/16. All neighbors
remain inside storage after the previously validated address configuration.
Active region fields remain limited to 0..63 and ordered for region clamp;
ignored fields still retain ten bits. No shared/swizzled VRAM is implied.

Filtered RGBA reaches TFX before ATST/AFAIL, DATE/Z, PABE/ABE, FBA and
FRAME masks. In particular, filtering occurs before nonlinear TFX
saturation; TCC=0 replaces filtered alpha with vertex alpha. ATST/PABE
use computed alpha before FBA. TEX1 changes between endpoints retain
raw cached UV and apply on completion. IMAGE prefixes are immediately
readable; no texture cache. CPU reset retains GS filter state, GS reset
clears it. DMA still stages all state and all three surfaces on heap.

texture_samples() retains its logical-fragment meaning: one covered and
scissored textured fragment counts once with either filter, even though
linear reads four taps (possibly duplicate addresses). It is not a count
of memory-bus transactions or GS timing. TME-off/ADC/degenerate/off-target
fragments do not filter. No new counters or per-instance storage.

## Original guest and independent image

LEFT retains the original 16x16 pattern: R=16+15u, G=16+15v, B=224 or 48
for odd/even floor(u/2)+floor(v/2), A=128. Other texels remain zero. Four
12x20 phase columns start at x0=4+14*c; two rows y0=4+26*r compare nearest
above and linear below. Phase p=4*c raw units is 0,1/4,1/2,3/4 texel.
Both rows use forward UV (8+p,8+p)..(136+p,136+p), DECAL/TCC=1, ABE off,
Z=100+100*r+c. Background ff282018/Z=0; final cyan point ffe0f050 at
(60,60), Z=ffffffff. Geometry/Z and uploaded texture match the preceding
frame layout, so depth and texture hashes remain the same.

The independent image reference specializes the constant phase geometry:

    a = p + floor(16*(2*(x-x0)+1)/3)
    b = p + floor(16*(2*(y-y0)+1)/5)

Nearest fetches pattern(floor((a+8)/16),floor((b+8)/16)). Linear uses
u=floor(a/16), v=floor(b/16), fu=a%16, fv=b%16. R and G are independently
derived as 16+15*u+floor(15*fu/16), 16+15*v+floor(15*fv/16); checker blue
uses the explicitly derived adjacent checker values with two row floors;
alpha is 128. All taps stay inside the uploaded pattern. No renderer
sampling/interpolation helper is called by the scene oracle. Every color,
depth and texture word is compared (12288 entries); native PNG is captured
from actual guest/DMA/GIF output, not substituted into execution.

18 EE instructions; seven DMA tags/147 quadwords, peak=2/final empty stack;
four GIF tags/one EOP, 80 register values (77 A+D/three REGLIST), 64 IMAGE
payloads/256 texels/one upload, 1920 logical samples (960 nearest/960 linear),
19 vertices/10 primitives, 6017 color/Z writes, zero blends. CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0, STAT=4. Color 5dad651d, depth b64de9a1,
texture bef5cd25. Host: --gif-filter-smoke / --gif-filter-ppm FILE.

## Verification and limits

27 new groups bring GIF to 429; 59/59 CTest cases pass with ASan/UBSan.
All 65536 byte pairs and all 16 weights are checked independently on each
axis in every RGBA lane (2097152 logical samples), using uploaded atlases
and actual GIF draws. An asymmetric two-dimensional corpus covers all
256 weight pairs with a signed-delta oracle. Literal texel centers, means
and staged-rounding counterexamples are checked. Tests also cover all
16 address combinations at negative half-texel and upper neighbors,
clipping/offset/reversals, strict controls, filter state/reset, nonlinear
TFX/TCC ordering, filtered alpha/PABE/FBA/ZB_ONLY, live IMAGE prefixes,
REGLIST/DMA rollback/retry, complete guest targets, budgets 1..20 and
damaged verifiers. Every earlier nearest frame/hash/count remains exact.

Semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c: GS/GSRegs.h TEX1 layout,
GS/Renderers/SW/GSRendererSW.cpp fixed-UV half-pel adjustment,
GSDrawScanline.cpp four addressed taps/horizontal then vertical lerp, and
GS/GSVector4i.h lerp16_4 arithmetic floor. Scalar code, tests/oracles and
guest are separately written; no upstream renderer/SIMD routine imported.
Incoming 0.48.0 log/photo confirmed the prior release. The subsequent
0.49.0 device log/photo confirm this scene, hashes and regression groups.
[GS_TEXTURED_TRIANGLES.md](GS_TEXTURED_TRIANGLES.md) documents 0.50.0. This adds no fractional XY, STQ/perspective, textured
triangles, mipmapping/LOD, CLUT, shared/swizzled VRAM, full GS precision,
JIT, BIOS or PS2 game boot. The previous Vita SCE link-gap fix is retained.

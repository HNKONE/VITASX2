# Selected texture functions in 0.46.0

This extends the isolated 64x64 PSMCT32 nearest/clamped fixed-UV sprite
profile of [GS_TEXTURE.md](GS_TEXTURE.md). Only TEX0_1 bits 35..36 become
selectable in addition to TCC at bit 34. Fixed base/stride/size and all other
strict fields, wire formats, upload/cancel policy and primitive restrictions
remain. Direct TEX0 descriptors, fractional UV, STQ, textured triangles,
palettes, bilinear/mipmaps, shared/swizzled VRAM and game boot are not added.
Reset still selects DECAL/TCC=1. No new storage or per-instance counters.

## Integer byte equations

Let Ct/At be sampled texture RGB/alpha and Cv/Av the completing vertex
RGB/alpha; each input is an unsigned byte. Multiply before integer division
by 128 (floor), with 128 as unity. `sat(x)=min(255,x)`. The intermediate
product is at most 65025; unsigned scalar arithmetic is exact.

| TFX | RGB | Alpha with TCC=1 | Alpha with TCC=0 |
| --- | --- | --- | --- |
| 0 MODULATE | sat(floor(Ct*Cv/128)) | sat(floor(At*Av/128)) | Av |
| 1 DECAL | Ct | At | Av |
| 2 HIGHLIGHT | sat(floor(Ct*Cv/128)+Av) | sat(At+Av) | Av |
| 3 HIGHLIGHT2 | sat(floor(Ct*Cv/128)+Av) | At | Av |

Highlight RGB uses vertex alpha even when TCC=0. HIGHLIGHT and HIGHLIGHT2
have identical RGB for identical input; their TCC=1 alpha differs. Saturation
is part of texture arithmetic even if COLCLAMP=0 in the subsequent blend.
TFX never changes UV, texture contents or RGBAQ registers. TME-off primitives
bypass TFX. A TEX0/RGBAQ write between sprite endpoints retains cached UV and
uses the current state when the second endpoint draws. DMA staging includes
TEX0 and all target/cursor/counter state; no new transaction mechanism.

Shaded RGBA goes to existing ATST/AFAIL, DATE, Z test and write, PABE/ABE,
FBA and FRAME masks. ATST/PABE see computed alpha before FBA. AFAIL ZB_ONLY
can write Z after alpha rejection. DATE uses old destination alpha.
texture_samples() counts covered/scissored samples even if later rejected;
COLCLAMP affects later framebuffer blending, not the texture equations.

## Original guest and independent reference

LEFT uploads an original 8x8 pattern through IMAGE and draws eight 12x20
sprites with ABE on: four TFX columns, top row TCC=1 and bottom TCC=0.
Vertex RGBA is (128,192,64,96). Each mode m has x0=4+14*m; each row r
has y0=4+26*r. UV endpoints are (0,0)..(8,8), Z=10+4*r+m. The pixel-center
nearest reference uses u=floor((2*(x-x0)+1)/3), v=floor((2*(y-y0)+1)/5).
Texture R=16+32u, G=16+32v, B=224 or 32 for odd/even u XOR v, A=32 for
u<4 and 192 otherwise. Unused texels are zero.

The frame reference specializes equations to the constant vertex: product
RGB=(R, floor(3G/2), B/2), highlighted RGB adds 96 then saturates; TCC=1
alpha is (3A/4, A, sat(A+96), A), TCC=0 always 96. Each sprite blends with
background (24,32,40,255) using the previous source-over equation, storing
computed source alpha and clamping RGB. The reference avoids renderer
helpers and replaces signed floor division with a positively biased sum.
A cyan point ffe0f050 at (60,60), Z=ffffffff, is last. Every word of the
4096-word color, depth and texture arrays is checked independently.

18 EE instructions; seven nested DMA tags, 99 quadwords, peak depth two,
final ASP/ASR0/ASR1=0. GIF four tags/one EOP, 80 register values (77 A+D,
three REGLIST), 16 IMAGE payload quadwords, 64 uploaded texels, one upload,
1920 samples/blends, 19 vertices/10 primitives, 6017 color/Z writes.
CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0, STAT=4.
Color hash 524679cd, depth 3f0e46a1, texture cbb763c5. PNG is captured from
actual guest/DMA/GIF output, not substituted into execution. Host options:
--gif-tfx-smoke / --gif-tfx-ppm FILE. Earlier probes remain available.

## Verification and limits

24 added GIF groups bring the total to 349; 56/56 CTest cases pass with
ASan/UBSan. All 65536 byte pairs in all RGBA lanes for each of four modes
and both TCC values are checked, plus asymmetric literal vectors and
128-unity/floor/saturation boundaries. Tests exercise state changes, TME
bypass, every ATST boundary, AFAIL routing, DATE/Z/PABE/FBA/blend/masks,
live IMAGE prefixes, REGLIST preflight, late nested DMA rollback/retry,
step/budgets 1..20, zero/stopped work and deliberately damaged verifiers.
Prior DECAL/frame/depth/upload counts remain identical. CPU/IOP/SIF/DMA
and original ELF/ROM fixtures remain unchanged.

Field/equation semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/Renderers/SW/GSDrawScanline.cpp AlphaTFX/ColorTFX switches. No upstream
SIMD renderer is imported. This is scalar byte shading on the existing
integer lab rasterizer, without a claim of full hardware GS precision.
The supplied 0.45.0 device log/photo pass its texture scene and complete
regression suite. The supplied 0.46.0 device log/photo subsequently confirmed all groups,
this scene and all three hashes. See [GS_TEXTURE_ADDRESSING.md](GS_TEXTURE_ADDRESSING.md)
for the 0.47.0 extension.

Vita packaging uses cmake/vita-sce-gap.ld to reserve at least one page
between read-only and writable LOAD ranges. The toolchain appends module
and import metadata to the first segment; ordinary page alignment left
only 84 bytes here, less than its 1528-byte metadata requirement. The
link fragment moves the location counter before .init_array without
extending LOAD 0. Final ELF gap=4180 bytes; after conversion gap=2652.
Actual ELF→VELF→SELF→VPK conversion and nonoverlap were checked.

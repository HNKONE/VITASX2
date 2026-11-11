# Selected affine textured triangles in 0.50.0

This extends the fixed-slot texture/UV/filter path to the existing integer
triangle rasterizer. The selected PRIM values are 113/114/115 hexadecimal
(triangle list/strip/fan, TME/FST), optionally IIP bit 3 and ABE bit 6.
They work through A+D, direct PACKED, REGLIST and PACKED PRE. Textured
points/lines, context 2, FGE/AA1/FIX, IIP sprites and STQ remain unsupported.
Existing untextured and textured-sprite PRIM values are retained.

## UV, color and Z stay attached to vertices

Cache unsigned raw 10.4 U/V for the first and second pending vertices.
The third kick supplies its current UV. Negative winding swaps UV together
with XY, color and Z. For covered pixel-center edge weights wa,wb,wc and
D=4*abs(integer signed area), weights are nonnegative and sum to D:

    raw_u = floor((wa*ua + wb*ub + wc*uc)/D)
    raw_v = floor((wa*va + wb*vb + wc*vc)/D)

Use unsigned 64-bit products/sums; the existing integer XY and fourteen-bit
UV bounds keep them well within range. Quantize only after summing all
three vertices. Z interpolation is independent of color/texture flags.
Flat color uses the completing vertex; IIP interpolates RGBA before TFX.
RGBAQ Q is retained without perspective division under FST.

Coverage and the top/left rule are unchanged from the existing triangle
lab. UV uses the original triangle after XYOFFSET and is not renormalized
by scissor/target clipping. Degenerate triangles return before division.
Covered/scissored textured fragments count one logical sample, whether
nearest or bilinear, even if alpha/depth later rejects them.

Strips keep the latest edge: first UV becomes previous second, second UV
becomes the new third. Fans retain hub UV and advance only rim UV. ADC/XYZ3
suppression and zero-area completions still advance assembly. PRIM/PRE
restart pending assembly; state changes such as TEX0/TEX1 keep cached UV
and apply on the completing kick. CPU reset retains attached GS state,
GS reset clears all latches. Two new 32-bit UV latches are added; texture
storage and counters are unchanged. Heap-staged DMA copies include both
latches and all surfaces, so late failures roll back the entire request.

Raw UV enters the same address, nearest/bilinear, TFX/TCC, alpha/DATE/Z,
PABE/ABE, FBA and FRAME path already tested on sprites. No new texture
format, shared/swizzled VRAM, perspective, mipmap or geometry processing.
This is affine FST rendering in a 64x64 software lab, without a claim of
full hardware GS raster/interpolation precision.

## Original guest and independent four-quad oracle

Upload the original 16x16 pattern (R=16+15u, G=16+15v, checker B=48/224,
A=128); other texture words stay zero. REGION_CLAMP both axes to 0..15
keeps bilinear border taps inside the atlas. The four 24x20 rectangles are:

| Region | Geometry | State | Z |
| --- | --- | --- | --- |
| x 6..29, y 4..23 | Two independent triangles | Nearest, flat DECAL/TCC=1 | 100 |
| x 34..57, y 4..23 | Two independent triangles | Bilinear, IIP MODULATE/TCC=1 | 200 |
| x 6..29, y 32..51 | Four-vertex strip | Nearest, mirrored U, DECAL/TCC=1 | 300 |
| x 34..57, y 32..51 | Hub plus five-rim-vertex fan | Bilinear, DECAL/TCC=0, vertex A=64, ABE | 400 |

Each rectangle maps UV 0..256 raw (0..16 texels). The fan hub is its
geometric/UV midpoint. Triangle-list diagonals, strip and fan spokes must
cover each rectangle exactly once. Default background is ff282018/Z=0;
final cyan point ffe0f050 at (60,60), Z=ffffffff.

For local pixel i,j in a rectangle, closed-form raw U=floor(16*(2i+1)/3),
V=floor(32*(2j+1)/5); the mirrored strip uses U=floor(16*(47-2i)/3).
The IIP quad's vertex RGB is a consistent plane across its diagonal:
R=floor((128*48-64*(2i+1))/48), G=floor((64*48+64*(2i+1))/48),
B=floor((128*40-64*(2j+1))/40), A=128. Apply MODULATE to the independently
derived bilinear pattern RGB. The fan stores A=64 and each output RGB is
floor((filteredRGB+backgroundRGB)/2). No reference uses renderer edge
walking, barycentric helpers or primitive assembly. All 12288 color/Z/
texture words are compared independently. PNG is actual guest output.

18 EE instructions; seven DMA tags/157 quadwords, peak=2/final empty stack.
GIF five tags/one EOP, 89 values (86 A+D/three REGLIST), 64 IMAGE payloads,
256 texels/one upload, 1920 logical samples, 25 vertices/12 primitives,
6017 color/Z writes and 480 blends. Drawing values split into 32/34 A+D
values, crossing a pending textured triangle between GIF tags. Final
CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0, STAT=4. Color f9839720,
depth 841c6821, texture bef5cd25. Host: --gif-textured-triangle-smoke /
--gif-textured-triangle-ppm FILE. Earlier probes/packages remain available.

## Verification and boundaries

31 added GIF groups bring the total to 460; 60/60 CTest cases pass with
ASan/UBSan. Tests cover all PRIM wires/flags, closed-form triangular UV/Z,
six vertex orders for both filters/flat/IIP, full TFX/TCC/filter/IIP matrix,
Q independence, shared edges, strip/fan equivalence to independent lists,
ADC and degenerate continuation, negative-offset/scissor mapping, full
fourteen-bit constant UV under all address/filter modes, state/rejection
retry, alpha/AFAIL/PABE/FBA/Z/DATE/FRAME, live IMAGE, reset, REGLIST/DMA
rollback/retry, complete scene, budgets 1..20 and damaged verifiers.
Previous sprites, filter/UV/alpha/depth scenes retain exact results.

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/Renderers/SW/GSRendererSW.cpp ConvertVertexBuffer FST UV conversion and
FST/IIP selectors informed the extension. Existing documented lab edge,
color/depth and texture equations remain. Scalar barycentric UV, latches,
strict selected PRIM profile, guest and independent oracles are separately
written; no upstream renderer or SIMD routine imported. Incoming 0.49.0
device log/photo confirm the previous release. Physical 0.50.0 execution
remains pending. No fractional XY, STQ/perspective, textured points/lines,
CLUT, mipmap/LOD, shared VRAM, full GS precision, JIT, BIOS or game boot added.
The prior Vita SCE link-gap fix is retained.

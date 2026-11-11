# Selected textured points and lines in 0.51.0

The selected FST/TME profile now accepts point PRIM=110 hexadecimal,
line list=111 and line strip=112, optionally ABE bit 6; lines also allow
IIP bit 3. All four PRIM wires (A+D, direct PACKED, REGLIST, PRE) use the
same validation. IIP points, STQ, context 2, fog/AA/FIX remain rejected.

A point samples its current unsigned fourteen-bit 10.4 UV directly. A
line retains UV with its first XY/RGBA/Z vertex and reads current UV at
the completing kick. Let N=max(abs(dx),abs(dy)) after the existing integer
XYOFFSET conversion. For n=0..N-1:

    raw_u = floor(((N-n)*u0+n*u1)/N)
    raw_v = floor(((N-n)*v0+n*v1)/N)

Use 64-bit unsigned products before division. Existing line coverage is
unchanged: start included, terminal excluded, nonnegative minor offset
rounded nearest with ties away from start, then apply signed direction.
Zero-length segments return before division. UV uses original endpoints
and is not renormalized by scissor/target clipping. Flat RGBA comes from
the completing vertex; IIP RGBA and affine full-width Z remain independent.

A line strip advances UV with XY/RGBA/Z after every completion, including
ADC/XYZ3 suppression, zero length and off-target segments. PRIM restarts
assembly. TEX0/TEX1 changes apply on completion without disturbing cached
UV. CPU reset retains attached GS state; GS reset clears it. Existing UV
latches suffice: no storage or texture/depth/color surface increase.
Heap-staged DMA copies retain every latch and surface on late rollback.

Raw UV uses the existing address modes, nearest/bilinear filtering,
TFX/TCC, alpha/DATE/Z, PABE/ABE, FBA and FRAME stages. A covered/scissored
textured fragment counts one logical sample even if later rejected.
TME-off paths bypass texture sampling. Q bits are retained but ignored
under FST. This remains a bounded 64x64 software lab; no hardware GS line
precision claim, fractional XY, perspective, CLUT, mipmap/LOD or shared/
swizzled VRAM. PS2 BIOS/game boot and JIT remain out of scope.

## Original guest and full independent oracle

Upload the prior original 16x16 pattern; texture outside the tile stays
zero. REGION_CLAMP both axes to 0..15. Background ff282018, Z=0.

| Region | Geometry and texture state | Z |
| --- | --- | --- |
| x=6+2i,y=6+2j, i,j=0..7 | Points; raw UV=(32i+8,32j+8), nearest DECAL | 100 |
| x=34+2i,y=6+2j | Points; raw UV=(32i+12,32j+12), bilinear DECAL | 200 |
| x=6..29,y=32+4r,r=0..5 | Six horizontal lines, UV (8,32r+8) to (264,32r+8), nearest DECAL | 300 |
| x=34..58,y=32..56 | Seven orthogonal line-strip segments, bilinear IIP MODULATE/TCC=0, A=64, ABE | 400 |

Strip vertices: (34,32),(58,32),(58,40),(34,40),(34,48),(58,48),
(58,56),(34,56). Raw UV advances ten units per pixel along each segment;
vertex RGB varies, alpha stays 64. The half-open segments cover unique
pixels; output RGB averages modulated texture and background, alpha 64.
A final untextured cyan point ffe0f050 at (60,60) has Z=ffffffff.

The oracle uses closed-form point/axis-aligned segment membership and
independent pattern/checker/channel equations, not the renderer DDA.
Compare all 12288 color/depth/texture words plus parser/register/counter
and CPU/DMA state. Color=1296f8a9, depth=eba5e761, texture=bef5cd25.
18 EE instructions; seven DMA tags/414 quadwords, peak CALL depth two,
final empty stack; eight GIF tags/one EOP,343 values (340 A+D/3 REGLIST),
64 IMAGE payloads,256 texels,one upload,392 samples,151 vertices,143
primitives,4489 color/Z writes,120 blends,pending=0.

![Native reference](../assets/gif-textured-lines-0.51.0.png)

## Verification

32 new groups give GIF 492/492 and CTest 61/61. Sixteen directions use a
literal minor-offset table; separate UV/color/Z formulas cover all
TFX/TCC/filter/IIP combinations. On each UV axis exhaust all 16x16
endpoint fractions at integral 0/63/1022, lengths 1/3/7/63 and independent
XY/UV reversal (227328 samples per axis). Also exercise every point
address/filter mode and fourteen-bit edges, strip/list equivalence,
ADC/degenerate/off-target continuation, clipping, state/reset, retries,
alpha/AFAIL/PABE/FBA/Z/DATE, live IMAGE, REGLIST and late DMA rollback,
budgets 1..20, deliberately damaged verifiers and the exact prior triangle
guest. See [validation](../builds/validation-0.51.0.md).

Host: --gif-textured-line-smoke or --gif-textured-line-ppm FILE.
On Vita: CIRCLE, TRIANGLE, L, DOWN, LEFT; return
ux0:data/VITASX2/test-0.51.0.log and a photo. Physical execution pending.

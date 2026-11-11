# Selected destination alpha, PABE and FBA in 0.43.0

This extends the bounded context-1, 64x64 PSMCT32 software target. The
source-alpha test and blend equation are unchanged. No upstream renderer
code is imported; the scalar control logic is separately written.

## Controls

| A+D register | Accepted fields |
| --- | --- |
| TEST_1 0x47 | Previous ATE/ATST/AREF/AFAIL plus DATE bit 14 and DATM bit 15 |
| PABE 0x49 | Bit 0 only, 0/1 |
| FBA_1 0x4a | Bit 0 only, 0/1 |

TEST bits 16..63 remain unsupported, including ZTE/ZTST. FBA_2/context 2
and other unimplemented registers reject. Controls use A+D, not new direct
PACKED/REGLIST descriptors. Rejected quadwords leave the stream, pending
vertices/colors, controls, pixels and counters unchanged. Whole-request DMA
staging copies all controls and target words; invalid late data can be fixed
and retried without partial forced-alpha writes. CPU reset retains the GS;
GS reset clears TEST/PABE/FBA. These are lab defaults, not hardware reset claims.

## Selected pixel semantics

After geometry and SCISSOR acceptance, read the old destination RGBA word.
If DATE=1, its alpha MSB must equal DATM. A mismatch suppresses the color
write and blend work, regardless of source ATST or AFAIL. DATE=0 ignores
the retained DATM field. Only the old framebuffer alpha bit participates:
neither current source alpha nor the current FBA setting can change it.

The source-alpha test then applies the existing ATST/AREF/AFAIL rules.
KEEP/ZB_ONLY suppress color; FB_ONLY writes RGBA; RGB_ONLY adds alpha
preservation to the final mask. This lab has no depth storage, so no
ZB_ONLY depth writes are claimed. Both alpha predicates precede blending;
their evaluation order here does not claim GS timing or hidden side effects.

ABE=0 bypasses blending. With ABE=1, PABE=0 uses the ordinary ALPHA equation;
PABE=1 uses it only when the shaded source alpha MSB is one (alpha >=128).
Lower source alpha writes its shaded RGB unchanged. IIP interpolation happens
before this decision. The test does not use destination alpha or ALPHA.FIX.
PABE bypasses the equation itself, including COLCLAMP's blend result handling;
raw input channels are already eight-bit in this lab.

After blending or bypass, FBA=1 sets output bit 31. Other alpha bits and RGB
are retained. This does not change RGBAQ, ATST, DATE or PABE inputs. Compose
with FRAME.FBMSK last; RGB_ONLY and an alpha mask can prevent FBA from changing
destination alpha. A successful FBA write can affect the next DATE comparison.
Fully masked accepted writes retain the existing accepted-write/work counter
meaning. Rejected DATE/KEEP/ZB_ONLY samples increment neither pixel_writes()
nor blended_pixels(). A PABE bypass counts a color write but no blend.

Controls do not flush pending vertices/colors. ADC/XYZ3 and clipping suppress
samples before either alpha predicate, and primitive assembly still advances.
The changes apply through the common pixel path to every supported point,
sprite, flat/IIP triangle/list/strip/fan and line/list/strip mode.

## Original nested-DMA frame and independent oracle

LEFT runs 18 EE instructions, seven DMA tags and 57 GIF quadwords. The first
12 inline quadwords stop after the background's first vertex; the referenced
segment resumes it, and the final END segment contains the REGLIST marker.
Peak stack depth is two; final ASP=ASR0=ASR1=0. CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0, STAT=4. GIF: two tags, one EOP,
56 values (53 A+D/three REGLIST), 19 vertices/nine primitives, 7905 color
writes/531 blends, checksum 8125f1e7. All 4096 RGBA words are checked.

Independent layer formulas (coordinates are half-open):

- Background: word 00282018, 4096 writes.
- Base rectangle [4,60)x[4,30), word 204060c0, 1456 writes.
- Masked FBA stamp [32,60)x[4,30): FBMSK=00ffffff preserves RGB and
  source alpha 20 becomes a0. 728 writes, no RGB/color-buffer shortcut.
- DATE/DATM=0 draws 4018d8e0 over [4,60)x[6,16), accepting only x<32:
  280 writes. DATE/DATM=1 draws 40e0c040 over [4,60)x[18,28), accepting
  only x>=32: 280 writes. Both regions overwrite alpha with 40 afterwards.
- IIP rectangle made from two triangles covers [4,60)x[36,54), constant
  RGB e0c040 and alpha 0->255. At sample centers the independent alpha is
  floor((2*x-7)*255/112). PABE bypasses the left 28 columns and blends the
  right 28 columns with background: 1008 writes and 504 blends.
- IIP line (4,58)->(60,58), RGB 3080b0, alpha 0->255, with PABE/FBA=1.
  Sample n=x-4 has alpha floor(n*255/56); n=28 is 127, so only n=29..55
  blend. 56 writes/27 blends. FBA sets alpha after that decision.
- Unblended cyan marker ffe0f050 at (60,60): one write.

For blended demo channels, source S exceeds background D, so the oracle
uses the nonnegative weighted numerator S*A-D*(A-128), divided by 128 and
clamped. It does not reuse the production difference/shift/add operation.
Geometry masks and alpha interpolation use direct coordinate formulas.
4096+1456+728+280+280+1008+56+1=7905; 504+27=531 blend evaluations.

Host options: --gif-destination-alpha-smoke and
--gif-destination-alpha-ppm FILE. The PNG is the actual native host target.
Previous graphics probes and VPKs remain available.

## Verification and limits

29 groups bring GIF to 255. All 65536 TEST field combinations, all source
and destination alpha bytes, DATE/ATST/AFAIL interactions, PABE thresholds,
ALPHA/clamp/wrap selection, FBA ordering/masks/RGB_ONLY, IIP and primitive
assembly, cache/reset lifecycle, rejected A+D/REGLIST/DMA requests, SQ delay
slots, clipping/ADC, full-frame oracle, nested rollback, budgets 1..20 and
negative verifiers are checked. Prior alpha-test invalid fields now use ZTE.
All 53 CTest cases pass with ASan/UBSan; EE=370, IOP=168, SIF=64, DMA=56
remain unchanged. Pinned VitaSDK builds APP_VER=04.30, TITLE_ID=HNKVITA02.
Physical execution of 0.43.0 is pending. Incoming 0.42.0 log/photo pass;
see builds/validation-0.43.0.md.

Semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c, GS/GSRegs.h fields/addresses,
and GS/Renderers/SW/GSDrawScanline.cpp destination-alpha test, PABE selection
and FBA/frame-mask ordering. This does not add textures, Z-buffering,
other framebuffer formats, context 2, hardware GS raster/VRAM/scanout/timing,
JIT, Sony BIOS execution or PS2 game support.

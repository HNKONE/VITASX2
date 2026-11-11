# Selected source-alpha test in 0.42.0

TEST_1 (A+D address 0x47) accepts bits 0..13 only: ATE bit 0,
ATST bits 1..3, unsigned AREF byte bits 4..11, AFAIL bits 12..13.
ATE off bypasses comparison while retaining the other fields. Lab reset
sets TEST_1=0. This is a deterministic lab default, not a hardware reset claim.

| ATST | Accepted source alpha A |
| --- | --- |
| 0 NEVER | None |
| 1 ALWAYS | All |
| 2 LESS | A < AREF |
| 3 LEQUAL | A <= AREF |
| 4 EQUAL | A == AREF |
| 5 GEQUAL | A >= AREF |
| 6 GREATER | A > AREF |
| 7 NOTEQUAL | A != AREF |

After coverage/SCISSOR, test the shaded source alpha, including interpolated
IIP alpha. A passing sample follows the existing blend/FRAME-mask path.
For a failing sample:

| AFAIL | Color behavior in this fixed 32-bit RGBA lab |
| --- | --- |
| 0 KEEP | No color write or blend work |
| 1 FB_ONLY | Normal RGBA write, including ABE and FRAME mask |
| 2 ZB_ONLY | No color write or blend work; no depth storage exists |
| 3 RGB_ONLY | Normal RGB blend/write; preserve previous destination alpha |

RGB_ONLY adds an alpha-byte preservation mask to FBMSK. It still uses the
shaded source alpha when ALPHA.C selects source alpha; preserving the final
alpha does not replace the blend coefficient. Destination-alpha blending
reads the original destination before either mask is applied.

Rejected samples do not increment pixel_writes() or blended_pixels(); vertices,
primitives and strip/fan cache advancement retain their assembly meanings.
ADC/XYZ3 and clipping suppress samples before TEST. TEST writes do not flush
pending positions/colors. REGLIST preflight and whole-request DMA staging
retain their atomic/retry behavior, including TEST and framebuffer alpha.
CPU reset retains the attached GS; explicit GS reset restores TEST=0.

DATE/DATM, ZTE/ZTST and all reserved bits still reject, even with ATE off.
Context 2, PABE/FBA, textures, depth writes/tests, other framebuffer formats,
full GS VRAM/scanout/timing, JIT and game boot remain unimplemented. Existing
integer triangle/line coverage remains a lab policy. ZB_ONLY acceptance
describes only its color effect here, not an implementation of Z-buffering.

## Original nested-DMA demonstration

The original packet uses two PACKED A+D tags and a final REGLIST marker.
18 EE instructions send 95 quadwords through seven CALL/RET DMA tags;
peak stack depth is two, ending ASP=ASR0=ASR1=0. CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0, STAT=4. Final GIF state: three tags,
one EOP, 93 values (90 A+D/three REGLIST), 35 vertices, 14 primitives,
6017 color writes, 768 blend evaluations, checksum f94484e8.

The first inline segment stops before completing the background sprite;
the referenced segment resumes it. Background is RGBA word 20282018.
Four bands occupy x=[8,56), y=[8+12*r,16+12*r), r=0..3. Each consists of
two IIP triangles with constant RGB e0b050 and alpha from 0 at x=8 to 128
at x=56. TEST is GEQUAL/AREF=64; rows select AFAIL 0,1,2,3. Pixel-center
source alpha independently simplifies to floor((2*x-15)*4/3), so x>=32
passes. KEEP/ZB_ONLY write 192 samples each; FB_ONLY/RGB_ONLY write 384.

The bottom four lines of every band then disable TEST and draw a sprite
with source 8000ff80 and ALPHA=98: RGB=floor(sourceRGB*destinationAlpha/128),
clamped to bytes. This exposes the alpha difference between FB_ONLY and
RGB_ONLY. The cyan marker at (58,60), word ffe0f050, completes the frame.
The separate coordinate/layer oracle checks all 4096 words, including alpha:
4096 background + 1152 tested + 768 feedback + one marker = 6017 writes.
No source/game/firmware assets are needed.

LEFT selects this demo on Vita, scaled 4x. Host options are
--gif-alpha-test-smoke and --gif-alpha-test-ppm FILE. The PNG is produced
from the actual host target; all prior probes and release files remain.

## Verification

26 added groups bring GIF to 226; EE=370, IOP=168, SIF=64, DMA=56 remain.
Every ATST checks all 65536 alpha/AREF pairs against an independent relation
truth table; all 16384 valid fields and all unsupported bits are checked.
Other groups cover disabled ATE, all AFAIL boundary combinations, blending
order/work, masks, IIP, all primitive modes, cache/reset lifecycle, invalid
A+D/REGLIST, DMA rollback/retry, guest SQ delay slots, nested rollback,
step/budgets 1..20, zero/stopped work and intentionally damaged verifiers.
The previous generic TEST rejection now uses still-unsupported DATE.

All 52 host CTest cases pass with ASan/UBSan, including prior graphics
probes. The pinned VitaSDK builds APP_VER 04.20, TITLE_ID HNKVITA02.
Physical 0.42.0 execution is pending. The supplied 0.41.0 log/photo confirm
the preceding release; see builds/validation-0.42.0.md for incoming results.

Semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c, pcsx2/GS/GSRegs.h TEST fields
and pcsx2/GS/Renderers/SW/GSDrawScanline.cpp TestAlpha framebuffer masks.
The upstream LESS/GREATER optimization adjusts AREF earlier in the renderer;
this scalar lab implements the direct comparisons. No renderer code is imported.

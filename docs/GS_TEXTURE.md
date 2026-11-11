# Selected IMAGE uploads and nearest DECAL sprites in 0.45.0

The context-1 lab gains a separate 64x64 PSMCT32 texture array, alongside
the existing color and depth arrays. Textures are uploaded through guest
GIF data, not copied into the display by host code. This is a fixed logical
texture slot, without shared/swizzled GS VRAM, palettes, mipmaps or scanout.

## Selected registers and strict fields

| A+D register | Accepted profile |
| --- | --- |
| UV 0x03 | U bits 0..13, V bits 16..29; integer 10.4 coordinates only |
| TEX0_1 0x06 | TBP0=128, TBW=1, PSMCT32, TW=TH=6, TFX=DECAL(1), TCC=0/1; other fields zero |
| CLAMP_1 0x08 | WMS=WMT=CLAMP(1), remaining fields zero; value 5 |
| TEX1_1 0x14 | Zero: nearest base-level selected profile |
| TEXFLUSH 0x3f | Zero accepted; direct texture reads need no cache invalidation |
| BITBLTBUF 0x50 | Source fields zero, DBP=128, DBW=1, DPSM=PSMCT32, remaining fields zero |
| TRXPOS 0x51 | SSAX=SSAY=0, DSAX/DSAY in 0..63, forward DIRX/DIRY=0 |
| TRXREG 0x52 | RRW/RRH each 1..64, no other bits |
| TRXDIR 0x53 | 0 starts host→local upload; 3 deactivates/cancels between packets |

UV descriptor 3 works in PACKED and REGLIST as well as A+D. PACKED uses
U in low bits 0..13 and V in low bits 32..45; the high half must be zero.
Raw UV uses the first 32 bits as above. Fractional low four bits of each
coordinate, reserved bits and packed padding reject atomically. Coordinates
can range from 0 to 1023; sampling later clamps them to the 64x64 texture.
REGLIST's odd final high half remains padding. Other new control registers
use A+D; direct TEX0/CLAMP descriptors are not added in this version.

Raw TEX0 encodes TW at bit 26, TH at bit 30, TCC at bit 34 and TFX at bit 35.
The fixed base 128 selects a 256-byte-block texture slot, corresponding to
32 KiB in GS address units, beyond the selected color/depth regions. Only
the selected words are accepted; actual GS address translation, aliasing,
overlap and swizzling are not implemented. Formats other than 32-bit RGBA,
other dimensions/bases/strides, CLUT, context 2, STQ, bilinear/mipmapping,
local→host/local→local transfers and HWREG uploads remain unsupported.

Reset clears the texture and upload/sample counters, cancels uploads,
clears UV cache, and sets TEX0 to the selected TCC=1 profile and CLAMP=5.
These are deterministic lab defaults, not hardware power-on claims. The
texture array adds 16 KiB per GS instance; whole-request DMA still stages
the GS copy on heap. No renderer or swizzler is imported from PCSX2.

## Host→local transfer and GIF IMAGE

TRXDIR=0 validates the complete configuration and destination rectangle
before changing state. It latches x/y/width/height and begins a bounded
transfer of RRW*RRH texels. Empty/oversized/out-of-target rectangles reject.
During an active upload, BITBLTBUF/TRXPOS/TRXREG and another TRXDIR=0 reject
without changing cursor or data. Other GS drawing state can be used between
IMAGE packets. TRXDIR=3 cancels the remaining upload while retaining its
already committed prefix; a later start resets the cursor.

The selected GIF FLG=2 IMAGE header has only NLOOP/EOP/FLG fields. NREG,
PRE, PRIM and the descriptor word must be zero; this is a deliberately
strict lab subset even where real hardware ignores fields. FLG=3 IMAGE2
is still unsupported. NLOOP is at most 64 quadwords per tag. Nonempty IMAGE
requires an active upload and cannot exceed ceil(remaining_texels/4).
An oversized header rejects before changing parser, cursor or targets.
A canonical zero-loop IMAGE may close EOP without an active upload.

Each IMAGE payload supplies four raw little-endian 32-bit RGBA words,
low-half low word first. Destination indexing advances linearly within
the rectangle, with the texture's fixed 64-texel backing pitch. On the final
quadword, excess words are padding and never interpreted as GIF tags or GS
registers. Partial IMAGE packets retain their cursor across tags and EOP;
uploads may therefore span many bounded IMAGE tags. A 64x64 upload needs
16 tags of 64 payload quadwords. A+D control words cannot cancel a partially
consumed IMAGE tag: until its NLOOP ends, every quadword is texture data.

Counters distinguish work: image_qwords() counts accepted IMAGE payload
quadwords; uploaded_pixels() counts actual texel writes, excluding padding;
texture_uploads() counts completed rectangles, excluding canceled ones.
upload_active()/upload_remaining() describe the logical transfer cursor.
Prefix writes are immediately readable by the sampler; there is no texture
cache in this lab. CPU reset retains this state, GS reset clears it.

Each rejected quadword retains its valid prefix. REGLIST preflights both
values before either can draw/change UV. DMA stages the entire bounded
request, including texture storage, upload cursor, cached UV, color/depth
and all counters; a malformed late value rolls the whole request back.

## Textured sprite sampling

Only PRIM=0x116 (sprite/TME/FST) or 0x156 (plus ABE) is newly accepted.
Textured triangles/lines/points, IIP sprites, perspective STQ and other
attributes reject. UV is captured with the first sprite vertex and the
completing vertex supplies its opposite corner. PRIM/PRE/reset retain the
existing assembly behavior. TEX0 and other state writes do not discard a
pending first corner; changes apply when the sprite completes.

Nearest sampling uses affine UV at the existing integer-lab pixel centers.
Each axis interpolates between the two original, unclipped XY/UV endpoints;
reversing XY or UV flips the texture. Integer division floors the nonnegative
coordinate, then CLAMP limits it to 0..63. Scissor/target clipping does not
renormalize the mapping. Zero-area, ADC/XYZ3-skipped and off-target sprites
do no sampling. This follows the lab raster policy, without a claim about
GS subpixel rounding/precision or complete hardware texture behavior.

DECAL takes RGB directly from the sampled texel, ignoring vertex RGB. TCC=1
uses sampled alpha; TCC=0 uses completing-vertex alpha. RGBAQ/Q is retained
but not used for perspective. Sampled RGBA then enters the existing source
alpha, destination alpha, depth, PABE/ABE, FBA and FRAME-mask path. Sprite
depth remains the completing vertex Z. In particular, FBA cannot change the
alpha seen by ATST/PABE; ZB_ONLY can write Z after texture-alpha rejection.

texture_samples() counts texel fetches after coverage/SCISSOR acceptance,
before alpha/depth rejection. A rejected fragment can count a sample while
writing neither target; this is a diagnostic lab work count, not a GS timing
measurement. texture_checksum() uses FNV-1a over all texture RGBA bytes in
row order. All three surfaces remain separate logical arrays.

## Original guest and independent image/texture/depth oracles

LEFT runs 18 EE instructions through seven nested DMA tags and 117 GIF
quadwords, peak depth two, ending ASP=ASR0=ASR1=0. The first 13 inline
quadwords end inside GS setup; a REF continues with upload state, IMAGE
payloads and draws. The final three END quadwords are the REGLIST marker.
CHCR=70000005, MADR=00101540, TADR=00101500, QWC=0, STAT=4.

GIF: six tags/one EOP, 47 register values (44 A+D/three REGLIST), 65 IMAGE
payload quadwords, 257 uploaded texels/two completed rectangles, 2848
samples, nine vertices/five primitives, 6945 color/depth writes and 1120
blend evaluations. Final pending upload is zero. Color hash 081c382d,
depth d4e5dba1, texture 8e71bc68. Every word of all three 64x64 arrays
is checked against independent coordinate/layer formulas.

The original texture pattern occupies [0,16)x[0,16):
R=16+14u, G=16+14v, B=224 or 48 according to the parity of floor(u/4)+floor(v/4),
A=128 or 64 according to the parity of u+v. The second upload writes one
corner texel ffe0f050 at (63,63), with three deliberately nonzero padding
words that must not affect texture storage. Every other texel stays zero.

The independently derived frame layers are:

- Background ff282018, Z=0, 4096 writes to both targets.
- Textured sprite [8,56)x[8,40), UV 0..16, TCC=1, Z=100, ABE off:
  source u=floor((2x-15)/6), v=floor((2y-15)/4), 1536 samples/writes.
- Overlapping sprite [20,60)x[26,54), UV 0..16, TCC=0 with vertex alpha=64,
  Z=200, ABE on: u=floor((2x-39)/5), v=floor(2*(2y-51)/7). Each RGB
  output is the independent half-average floor((texel+old)/2), output
  alpha 64, 1120 samples/writes/blends.
- Clamp strip [8,56)x[56,60), UV 63..80 in both axes, TCC=1, Z=300:
  every sample clamps to the uploaded cyan corner, 192 samples/writes.
- Untextured cyan marker at (60,60), Z=ffffffff: one write to both targets.

4096+1536+1120+192+1=6945 writes; 1536+1120+192=2848 samples.
The image is rendered by the actual guest/DMA/GIF path. The PNG is captured
from the real host target, not substituted for guest execution. Host:
--gif-texture-smoke and --gif-texture-ppm FILE. Earlier probes are retained.

## Verification

36 groups bring GIF to 325. Strict control fields, textured PRIM paths,
UV wire/padding, IMAGE headers/order/pitch/bounds/padding/splits/full-surface,
busy/cancel/retry, identity/half/double scaling/reversals/clamp, TCC/alpha,
PABE/FBA/depth, clipping/ADC, cache/reset, live prefix visibility, REGLIST/DMA
transactions, SQ delay slots, all targets, nested rollback, budgets 1..20 and
damaged verifiers are checked. Older UV descriptor rejection fixtures use
still-unsupported descriptors. All 55 host CTest cases pass with ASan/UBSan;
EE=370, IOP=168, SIF=64, DMA=56 are unchanged. The supplied 0.45.0 device log/photo subsequently confirmed this scene,
all three hashes, all 325 GIF groups and the remaining CPU/ELF/boot probes.
Version 0.46.0 extends TFX as described in [GS_TEXTURE_FUNCTIONS.md](GS_TEXTURE_FUNCTIONS.md).

Field semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c, GS/GSRegs.h,
GS/GSState.cpp UV/IMAGE/TRXDIR handlers and
GS/Renderers/SW/GSDrawScanline.cpp DECAL/TCC selection. Transfer rejection,
fixed targets and integer sampling are explicitly bounded lab policies.
This adds no shared/swizzled VRAM, textured triangles, palettes, perspective,
bilinear/mipmaps, full GS timing/raster accuracy, JIT, BIOS or PS2 game boot.

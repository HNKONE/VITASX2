# Selected packed PSMCT24 uploads in 0.60.0

BITBLTBUF now accepts the existing fixed BP128/BW1 host-to-local slot
with DPSM=0 (PSMCT32) or1 (PSMCT24). Other bases,strides,source fields and
formats remain strict. TRXPOS upload source coordinates/directions must
be zero; the destination and positive1..64 dimensions must fit64x64.

PSMCT24 IMAGE is a continuous little-endian stream of RGB triples.
Quadword low64 bits precede high64 bits. There is no row padding and no
new alignment at GIF tag/EOP boundaries. A texel may straddle either
64-bit halves,128-bit quadwords or separate IMAGE tags.

| Item | Behavior |
| --- | --- |
| Complete RGB triple | Replace destination bits0..23,preserve bits24..31 |
| Incomplete one/two bytes | Retain pending RGB; destination word unchanged |
| Final quadword padding | Ignore all bytes beyond the rectangle's RGB data |
| Uploaded texel counter | Count only complete triples |
| Completed upload counter | Increment once after the final complete texel |
| IMAGE counter | Count accepted128-bit payloads,independent of format |

Two small cursor fields retain partial byte count and partial RGB.
There is no new surface or work counter. Header preflight bounds IMAGE
NLOOP by ceil(remaining RGB bytes/16),still at most64 payloads per tag.
Remaining bytes include the existing carry:3*(remaining texels)-carry.
Every rejected header leaves carry,data,parser and counters unchanged.

Transfer configuration remains immutable while active. Unrelated TEX0/
TEXA changes may occur between tags but do not change byte interpretation.
Pending UV/geometry is preserved. TRXDIR=3 clears carry and deactivates
the transfer,retaining complete texels without incrementing completion.
A new32/24-bit start clears carry. CPU reset retains it; GS reset clears
it and storage. Whole normal/nested DMA staging includes both carry fields,
including a failed continuation of a previously partial transfer.

The original32-bit upload path retains its four-word extraction. Local
copies remain the previous PSMCT32 profile; DPSM=1 does not enable24-bit
local copies. No readback,other formats or arbitrary/shared/swizzled GS
VRAM is added. These are bounded lab transfers,not GS timing emulation.

## Original guest and independent reference

First upload a16x16 gray PSMCT32 tile with alpha128 and draw the upper
three panels. Then upload256 packed RGB24 texels into the same words,
split after the first128-bit payload to exercise a one-byte carry across
IMAGE tags. Draw the lower panels after completion. The retained high
byte remains128 everywhere in the tile. The upper image stays gray.

| Column | Upper row before RGB upload | Lower row after RGB upload |
| --- | --- | --- |
| Left | PSMCT32,nearest | PSMCT32,bilinear |
| Middle | PSMCT24,TA0=64,nearest | PSMCT24,TA0=64,bilinear,AEM=1 |
| Right | PSMCT24,TA0=128,nearest | PSMCT24,TA0=128,bilinear,AEM=1 |

The cyan point marks completion. Independent reference equations compute
the original gray panels,final raw pattern,per-neighbor TEXA expansion,
filter weights and blend. Check all12288 surface words,every GS register,
parser/counters,zero carry and selected CPU/DMA completion state.

18 EE instructions;7 DMA tags/192 quadwords,peak CALL depth2,empty stack.
Seven GIF tags/one EOP,74 values (71 A+D/three REGLIST),15 vertices,
8 primitives,6017 color/Z writes,1920 texture samples/blends. IMAGE:
112 payloads (64 PSMCT32+48 RGB24),512 texels,two uploads,no local copies.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | 811d17ed |
| Depth | 40b429a1 |
| Raw texture | 0f8a4665 |

![Native reference](../assets/gif-image24-0.60.0.png)

26 new groups bring GIF to713. Coverage includes every channel and
destination-alpha byte,widths1..64 with heights1/3/64,a full4096-texel
upload,all tail alignment residues,exact carry phases,endian/row/tag
crossings,every IMAGE chunk size1..64,atomic header/busy rejection,
cancel/restart,TEX0/TEXA during carry,pending UV,32/24 views,copy limits,
reset,normal/nested DMA rollback,budgets and prior exact TEXA scene.

Host: `--gif-image24-smoke`, `--gif-image24-ppm FILE`,
`--gif-image24-selftest`. Vita: startup tests,CIRCLE,TRIANGLE,L,DOWN,LEFT;
return `ux0:data/VITASX2/test-0.60.0.log` and a photo. Physical execution
remains pending. This is a64x64 diagnostic lab without BIOS/game boot.

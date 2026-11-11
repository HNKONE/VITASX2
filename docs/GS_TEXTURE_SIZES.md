# Selected texture dimensions in 0.52.0

TEX0_1 now accepts TW and TH independently in 0..6: 49 logical sizes
from1x1 to64x64, including rectangles. TBP0=128,TBW=1,PSMCT32 and
zero CLUT/other fields remain strict. TW/TH7..15 reject atomically.
Reset still selects TW=TH=6. No new storage or counters are added.

The upload slot remains a separate64x64 RGBA array with64-word rows.
TW/TH describe sampling dimensions, not storage stride. TEX0 changes
neither clear texels nor resize/relocate the slot. BITBLT/TRX/IMAGE use
the same fixed bounds, including uploads beyond the logical dimensions.
This is not shared/swizzled GS VRAM or a packed narrow-texture layout.

| Address mode | U with W=2^TW; V independently uses H=2^TH |
| --- | --- |
| REPEAT | coordinate AND(W-1), including negative bilinear neighbor |
| CLAMP | clamp(coordinate,0,W-1) |
| REGION_CLAMP | Existing slot-space MIN..MAX, independent of TW/TH |
| REGION_REPEAT | Existing slot-space (coordinate AND mask) OR fix |

Active region fields stay in0..63; region clamp requires MIN<=MAX.
Regions can intentionally reach beyond logical TW/TH within the isolated
slot. Inactive region fields remain retained up to1023.

Nearest still floors raw unsigned10.4 UV. Bilinear shifts half a texel,
addresses four neighbors independently with the current logical size,
then floors horizontal before vertical interpolation. Size1 wraps or
clamps all neighbors to coordinate0. TFX/TCC and alpha/DATE/Z/PABE/ABE/
FBA/FRAME use the resulting texel without other changes. All seven
selected textured geometry kinds use this same sampler.

Dimensions apply on each completing kick: cached UV in pending lines,
triangles and sprites is retained across TEX0 changes. Upload cursor and
parser state also survive. CPU reset retains attached device state; GS
reset restores64x64. REGLIST preflight and heap-staged whole DMA preserve
all changed sizes and sampled targets on rejection.

## Original guest and independent reference

Upload the prior original16x16 pattern:R=16+15u,G=16+15v,checkerB=48/224,
A=128; all other texture words remain zero. Draw eight12x20 sprites,
left edges4,18,32,46; top edges4 and32. Columns use:

| Column | TW,TH | Logical size |
| --- | --- | --- |
| 1 | 0,0 | 1x1 |
| 2 | 1,2 | 2x4 |
| 3 | 2,1 | 4x2 |
| 4 | 4,3 | 16x8 |

Top row: nearest and REPEAT. Bottom: bilinear and CLAMP. Each sprite
uses raw UV0..32W,0..32H (two logical periods). Backgroundff282018/Z0;
sprite Z=100+100*row+column. Final cyan pointffe0f050 at60,60,Zffffffff.
For local pixel i,j, independently derive:

    raw_u = floor(4*W*(2*i+1)/3)
    raw_v = floor(4*H*(2*j+1)/5)

Top uses modulo of the integer texel index. Bottom uses clamped neighbor
coordinates and independent pattern/checker/channel equations. Compare
all12288 color/depth/texture words plus exact registers/parser/counters
and CPU/DMA. Draw-tag split occurs after the final sprite's first vertex
to exercise pending UV across headers.

18 EE instructions; seven DMA tags/150 quadwords,peak CALL depth2,empty
final stack; five GIF tags/one EOP,82 values (79 A+D/3 REGLIST),64 IMAGE
payloads,256 texels,one upload,1920 samples,19 vertices,10 primitives,
6017 color/Z writes,no blends,pending0.
Color=5fb4d89d,depth=2b15e9a1,texture=bef5cd25.

![Native reference](../assets/gif-texture-sizes-0.52.0.png)

## Verification and limits

29 new groups give GIF521/521 and CTest62/62 with ASan/UBSan. Test all49
TW/TH pairs with every TFX/TCC value; every size/address/filter pair at
fractional/negative-neighbor/full-UV boundaries; all16384 raw coordinates
per axis over seven sizes,repeat/clamp and two filters (917504 samples
across both axes); unit textures; region independence; original geometry
coverage; pending UV,state/reset,live IMAGE,alpha/blend,strict retries,
REGLIST/DMA rollback,budgets1..20 and damaged verifiers. Prior64x64
scenes retain every target/hash/counter.

Host: --gif-size-smoke / --gif-size-ppm FILE. See
[validation](../builds/validation-0.52.0.md). Physical execution pending.
Vita: CIRCLE,TRIANGLE,L,DOWN,LEFT; return
ux0:data/VITASX2/test-0.52.0.log and a photo.

This remains fixed-UV affine rendering with integer XY in a64x64 lab.
No arbitrary TBP/TBW,other formats,CLUT,mipmap/LOD,STQ/perspective,
shared/swizzled VRAM,full hardware GS precision,JIT,BIOS or PS2 game boot.

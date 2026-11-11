# Selected 32-bit GS depth target in 0.44.0

The context-1 software lab now has two separate 64x64 arrays: 32-bit RGBA
and unsigned 32-bit Z. This is a bounded PSMCT32/PSMZ32 profile, not shared
GS VRAM, page swizzling, texture storage, scanout or a full PS2 rasterizer.

## Wire fields and controls

| Register/path | Selected behavior |
| --- | --- |
| Raw XYZ2/XYZ3 via A+D or REGLIST | X bits 0..15, Y bits 16..31, full unsigned Z bits 32..63 |
| PACKED XYZ2/XYZ3 | X in low bits 0..15, Y in low bits 32..47, Z in high bits 0..31, ADC high bit 47 |
| TEST_1 0x47 | Existing alpha fields plus ZTE bit 16 and ZTST bits 17..18; bits 19..63 reject |
| ZBUF_1 0x4e | Fixed ZBP=2, raw PSM field 0 (PSMZ32), ZMSK bit 32; raw values 2 or 100000002 hex |

Integer XY alignment remains required; packed XY lane padding and Z lane
padding other than ADC still reject. All 32 raw Z bits are data, including
raw bit 47: packed ADC is not a bit in the raw 64-bit XYZ register. XYZ3
always suppresses the current kick while retaining its complete XYZ latch.
Nonzero packed Z does not imply ADC. REGLIST's odd final high half remains
padding, not another vertex. No direct ZBUF descriptor is added; it uses A+D.

Other ZBP values, depth formats, ZBUF padding and ZBUF_2/context 2 reject.
The fixed ZBP selection distinguishes the lab's color and depth targets,
but does not implement GS memory addressing or overlap/alias behavior.
Source values in registers() remain raw wire words, without PCSX2's internal
PSM normalization. GS reset clears all depth words/cached Z/counter and sets
ZBUF_1=100000002 (ZMSK=1), TEST_1=0. These are lab defaults, not hardware
power-on values. The new depth storage costs 16 KiB per GS instance; bounded
DMA stages a copy on the heap together with the existing color target.

## Comparison and independent writes

ZTE=0 bypasses Z comparison and disables Z writes, even when ZMSK=0.
ZTE=1 selects unsigned reverse-Z comparison against the previous target Z:

| ZTST | Accepted Z |
| --- | --- |
| 0 NEVER | None |
| 1 ALWAYS | All |
| 2 GEQUAL | Source Z >= old Z |
| 3 GREATER | Source Z > old Z |

Larger Z is nearer; equality differs between GEQUAL and GREATER. ZMSK=1
disables depth updates while preserving the comparison and its color
rejection. A failed comparison suppresses both outputs, blending and FBA.
FRAME.FBMSK only masks color and cannot mask depth. DATE failure suppresses
both outputs, including ZB_ONLY. The lab evaluates side-effect-free alpha
predicates before Z; it does not claim hardware pipeline timing/order.

For a passing source-alpha test, color and unmasked/enabled depth can both
write. For a failing source-alpha test, AFAIL independently selects outputs:

| AFAIL | Color | Depth, when ZTE=1, ZMSK=0 and Z comparison passes |
| --- | --- | --- |
| KEEP | No | No |
| FB_ONLY | Ordinary RGBA blend/mask path | No |
| ZB_ONLY | No blend, FBA or color write | Yes |
| RGB_ONLY | Ordinary RGB path, preserve destination alpha | No |

PABE/FBA/ALPHA affect color only. Accepted fully FBMSK-masked color writes
keep the existing pixel_writes() meaning. depth_writes() separately counts
committed Z updates, including equal-value updates. ZB_ONLY increments only
depth_writes(). A rejected primitive still advances vertex assembly; ADC,
degenerate/empty coverage and clipping produce neither color nor depth work.
depth_checksum() is FNV-1a over little-endian Z bytes in row order, matching
the existing color checksum convention; it is diagnostic, not guest VRAM.

## Lab interpolation and cache behavior

Points use raw vertex Z; sprites use the completing vertex Z throughout
their half-open rectangle. Triangles interpolate Z using exact nonnegative
pixel-center barycentric weights, independently of PRIM.IIP. Flat triangles
therefore still have a Z plane. Winding swaps move Z with coordinates and
colors. Lines interpolate Z using the original start/end parameter for all
octants, independently of flat/IIP color, with the existing half-open
terminal endpoint and zero-length policy.

Unsigned 64-bit numerators and division floor nonnegative values. The
selected integer XY/XYOFFSET limits keep all weighted sums below 2^64,
including full-width Z. Clipping never renormalizes the plane/line parameter.
This deliberately follows the existing lab coverage/interpolation policy;
it does not claim GS subpixel/fixed-point precision or diamond-exit accuracy.

Triangle strips retain the latest edge Z, fans the hub/latest rim Z, and
line strips the latest endpoint Z. Cache advancement includes ADC/XYZ3 and
zero-area/zero-length completions. State writes retain pending vertex Z and
apply when a primitive completes. CPU reset retains the attached GS; explicit
GS reset clears both targets and caches. Whole-request DMA staging copies
depth, counters and caches; REGLIST preflights both halves before any writes.

## Original nested-DMA frame and independent oracles

LEFT runs 18 EE instructions, seven DMA tags and 47 GIF quadwords. Thirteen
inline quadwords stop after the first background vertex; a REF resumes it.
The final three END quadwords contain the REGLIST marker. Peak stack depth
is two; final ASP=ASR0=ASR1=0. CHCR=70000005, MADR=00101540,
TADR=00101500, QWC=0, STAT=4. GIF: two tags/one EOP, 46 values
(43 A+D/three REGLIST), 17 vertices/eight primitives, 7901 color writes,
8333 depth writes and zero blends. Color checksum dc670102; depth 3a9d5d6d.
Independent coordinate/plane/layer formulas check every word of both arrays.

Original layers and direct reference formulas:

- Background 64x64: color ff282018, Z=0, ALWAYS, 4096 writes to each target.
- Base [6,58)x[6,52): color ff4060b0, second vertex Z=100 despite the
  first vertex Z=500. GREATER, 2392 writes to each target.
- Flat red triangle (8,10,60)/(56,10,260)/(8,50,60), ff3040e0.
  Coverage: x in [8,56), y in [10,50), 5x+6y<=334. Z is
  floor((720+(2x-15)*25)/12); GREATER accepts 601 samples over the base.
- IIP triangle (8,18,280)/(56,50,80)/(8,50,280), colors
  8050d8f0/80e0c040/8040a0e0. Coverage: x in [8,56), y in [18,50),
  3y-2x>=38. Z is floor((3360-(2x-15)*25)/12). RGBA weights are
  297-6y, 4x-30 and 6y-4x-75, summing to 192. GREATER accepts 760 samples
  over the prior depth/color layers, with each RGBA channel divided by 192.
- A source-alpha NEVER/ZB_ONLY sprite [20,44)x[24,42) writes Z=400 without
  changing color: 432 depth writes. The following green sprite at Z=350 is
  fully occluded and must not appear. Its first-vertex Z is not used.
- Line (6,56,0)->(58,56,ffffffff), colors ff40e080->ffe08040.
  Sample n=x-6 has Z=floor(n*ffffffff/52); RGBA has direct linear weights
  52-n and n. GREATER rejects n=0 against background 0; n=1..51 write both
  targets, for 51 writes each. The terminal endpoint remains excluded.
- Cyan marker (60,60,ffffffff), ffe0f050: one write to each target.

4096+2392+601+760+51+1=7901 color writes; add 432 ZB_ONLY updates for 8333
depth writes. All values, including hidden Z=400, are checked independently
of production edge equations/caches. The PNG comes from the actual host
target, not a prepared substitute image. Host: --gif-depth-smoke and
--gif-depth-ppm FILE. Earlier probes and release packages are retained.

## Verification and limits

34 groups bring GIF to 289. Checks cover all 524288 TEST combinations,
strict ZBUF fields, each Z bit/wire, all 65536 low-byte depth pairs for
each comparison, unsigned bit-31/equality/UINT_MAX limits, ZTE/ZMSK/FRAME,
alpha/DATE/AFAIL/PABE/FBA interactions, flat/IIP interpolation in all
windings/octants, strip/fan/ADC/zero-length advancement, cache/reset,
clipping and extreme-coordinate arithmetic, REGLIST/DMA retry, SQ delay
slots, both full targets, nested rollback, budgets 1..20 and damaged verifiers.
Older rejection fixtures now use fractional XY or still-reserved bits,
instead of newly legal Z values/ZTE. All 54 CTest cases pass with ASan/UBSan;
EE=370, IOP=168, SIF=64, DMA=56 remain unchanged. Physical 0.44.0 execution
is pending. Incoming 0.43.0 log/photo pass; see builds/validation-0.44.0.md.

Semantics were checked against PCSX2 revision
c8081bf5d63b1b83b77112632e1113a25b81058c: GS/GSRegs.h fields/enums,
GS/Renderers/SW/GSRendererSW.cpp ZTE/ZMSK gates, GSDrawScanline.cpp
unsigned Z comparison/AFAIL masks, and GSSetupPrimCodeGenerator.all.cpp
sprite completing-vertex Z. No upstream renderer code is imported. No
textures, other framebuffer/depth formats, shared VRAM/scanout/timing,
full raster accuracy, JIT, Sony BIOS execution or PS2 game boot are added.

# Selected ALPHA RGB blending in 0.41.0

PRIM bit 6 (ABE) enables the shared blend stage for all supported point,
sprite, flat/IIP triangle and line modes. The fixed 64x64 target remains
32-bit RGBA. Only context 1 is supported. No upstream renderer is imported.

## Controls

ALPHA_1 (A+D address 0x42) stores A/B/C/D in bits 0..1/2..3/4..5/6..7 and
the unsigned FIX byte in bits 32..39. All other bits reject. Selector 3 is
outside this strict profile and rejects before effects.

| Selector | A, B and D | C |
| --- | --- | --- |
| 0 | Shaded source RGB channel | Shaded source alpha byte |
| 1 | Previous destination RGB channel | Previous destination alpha byte |
| 2 | Zero | FIX byte |

COLCLAMP (A+D address 0x46) accepts 0 or 1 only. ALPHA/COLCLAMP writes do
not flush cached vertices or colors. Direct PACKED/REGLIST PRIM and nonempty
PACKED PRE can select ABE, while the control registers themselves use A+D.
Reserved PRIM attributes, IIP points/sprites and context 2 still reject.

Lab reset defaults are ALPHA_1=0x44 (A=source, B=destination, C=source alpha,
D=destination), COLCLAMP=1 and ABE off. These are deterministic lab defaults,
not a claim about GS hardware power-on state. FIX is retained even when C
selects an alpha byte. Coefficients are unsigned 0..255: 128 is unity;
255 can extrapolate beyond source/destination channel ranges.

## Pixel ordering and arithmetic

After geometry coverage, XYOFFSET and SCISSOR acceptance, read the previous
destination word. For each RGB channel, compute:

`value = floor((A - B) * C / 128) + D`

Use signed 32-bit intermediates with explicit floor semantics for negative
products; C++ signed division alone would truncate toward zero. The input
range bounds the product to [-65025,65025] and the result to [-509,763].
COLCLAMP=1 saturates the result to 0..255; COLCLAMP=0 keeps modulo-256 bits.
The output alpha byte is the shaded source alpha, not this RGB equation.
IIP source RGBA is interpolated before this stage, including the coefficient
when C selects source alpha. RGBAQ/Q registers are not changed by blending.

Finally compose output with FRAME FBMSK and store. Masks do not change which
previous destination channels/alpha were used in the equation. A masked or
zero-alpha write still counts as blend work if it passes coverage/scissor;
blended_pixels() increments once, even when the destination is unchanged.
pixel_writes() keeps its earlier accepted-write meaning. Skipped ADC/XYZ3,
outside-target and outside-SCISSOR samples do no blend work.

ABE-off writes retain the exact prior raster and pixel behavior. The new
controls/counter are copied with device state for whole-request DMA staging.
REGLIST preflights both values before either can draw or change PRIM; failed
A+D/REGLIST/DMA requests retain cached colors, controls, pixels and counters
for retry. CPU reset retains its attached device; GS reset clears history.

This selected equation is informed by pinned PCSX2 GSRegs.h and software
AlphaBlend/WriteFrame behavior. It does not add PABE/FBA, alpha/depth tests,
textures, other framebuffer formats, GS VRAM/scanout/timing, JIT or game boot.
Existing triangle/line coverage remains a lab policy without a hardware GS
subpixel/diamond-exit accuracy claim.

## Original guest and independent image oracle

LEFT runs 18 EE instructions through seven nested CALL/RET DMAtags,
28 GIF quadwords, peak=2/final ASP=ASR0=ASR1=0. Final CHCR=70000005,
MADR=00101540, TADR=00101500, QWC=0 and STAT=4. GIF: five tags/one EOP,
33 values (10 AD/23 REGLIST), 12 vertices/six primitives/6885 accepted
pixel writes, 1892 blend evaluations. No primitives are explicitly skipped.
The first inline DMA segment ends inside the background sprite prefix;
the referenced segment resumes it before drawing the translucent layers.

The oracle starts with ff282018, then applies these original shapes:

- Unblended base rectangle [6,38)x[6,34), RGBA word 802040e0: 896 writes.
- Half-alpha rectangle [22,58)x[18,46), 4040d840: 1008 blended writes.
- IIP triangle (6,26)/(58,58)/(6,58), colors 20c060d8/60e08048/8060c0e8:
  x in [6,58), y in [26,58), 13y-8x>=288; 832 blended writes.
  Independent integer weights are 1495-26y, 16x-88 and 26y-16x-575, summing
  to 832. Each raw RGBA channel floors its weighted sum divided by 832.
- White IIP line (6,60)->(58,60), alpha 0->128: 52 blended writes, source
  alpha floor((x-6)*128/52), terminal endpoint excluded.
- Unblended cyan marker ffe0f050 at (58,60): one write.

All demo alpha values are 0..128, allowing the independent oracle to use
positive weighted sums `(source*C + destination*(128-C))/128` instead of
the production subtract/floor/add algorithm. Every one of 4096 target words
is checked using separate coordinate/layer formulas, not just a checksum.
4096 background + 896 base + 1008 rectangle + 832 triangle + 52 line + 1
marker = 6885 writes. FNV-1a checksum is 713f7b59. Host options are
--gif-blend-smoke and --gif-blend-ppm FILE; the PNG comes from the actual
host target. Prior probes and release packages are retained.

## Validation

24 groups bring GIF to 200; EE=370, IOP=168, SIF=64 and DMA=56 are unchanged.
All 51 host CTest cases pass with ASan/UBSan. Locally detect_leaks=0 is needed
because ptrace prevents LeakSanitizer; CI's sanitizer defaults are unchanged.
The general equation oracle uses double floor only in tests: all small
integer intermediates and division by 128 are exact dyadic values. Separate
half-average identities cover all 65536 source/destination byte pairs.
All 256 factors, 81 selector combinations, signed-floor boundaries,
clamp/wrap limits, raw output alpha, IIP alpha, masks/clipping/skips, primitive
identities, lifecycle, invalid writes, transaction retry, guest SQ slots,
nested rollback, step/budgets and deliberately wrong verifiers are checked.
Four older ABE rejection groups now reject still-unsupported attributes.

Pinned VitaSDK builds VPK 04.10/HNKVITA02. Physical execution of 0.41.0 is
pending; the supplied 0.40.0 log/photo confirm the preceding line release.

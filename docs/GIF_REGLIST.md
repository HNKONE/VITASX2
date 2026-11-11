# Selected GIF REGLIST in 0.32.0

The fixed 64x64 point/sprite target is unchanged. REGLIST extends the original
GIF parser with FLG=1 and two raw 64-bit GS values per incoming EE SQ.
PACKED setup and prior guest probes remain available.

Version 0.36.0 adds selected integer triangle assembly in GS_TRIANGLES.md;
Version 0.37.0 adds triangle IIP (PRIM value 0x0b) in GS_GOURAUD.md;
GIF total is now 104, DMA remains 56. The original REGLIST probe is retained.

## Wire format and boundaries

NLOOP<=64 and NREG=1..16 (encoded zero means 16). Descriptors select PRIM=0,
RGBAQ=1, XYZ2=5 or NOP=F. A+D=E requires PACKED; other descriptors and
IMAGE modes reject. The full tag, reserved fields and unused descriptor
nibbles validate before state changes. REGLIST ignores PRE/header PRIM,
including zero-loop tags. PACKED retains its selected PRE rules.

The saved descriptor index advances per 64-bit register, low half before high.
It wraps at NREG without inserting padding at each NLOOP boundary. Thus an
odd NREG can place values from two adjacent loops in the same quadword.
Only an odd total NLOOP*NREG inserts a discarded high half at the end of the
tag. Padding is neither validated as a register nor reinterpreted as a new
tag. The next tag begins with the next SQ. EOP completes after the final
accepted value; a zero-loop EOP completes immediately.

| Descriptor | Raw 64-bit value in either half |
|---|---|
| PRIM 0 | Selected point=0, triangle=3 (optionally IIP bit 3) or sprite=6 only; clears pending vertex |
| RGBAQ 1 | All RGBA/Q bits retained; Q unused by this target |
| XYZ2 5 | X low 16, Y next 16, integer-aligned 12.4; Z=0 |
| NOP F | All bits ignored, no GS state change |

This differs from PACKED RGBA/XYZ2's four 32-bit lanes. A later PACKED RGBA
still supplies Q=1.0; raw REGLIST Q does not change internal packed Q.
Textures, fractional coordinates, Z/depth, blending and ADC skip remain outside
the selected profile. Frame, scissor, offset and mask still use PACKED A+D.

## Rejection and counters

Both real values are preflighted before either is applied. An invalid second
value cannot partially update the first register or draw pixels. Registers,
pending vertices, image and parser counters remain unchanged on rejection;
previous accepted quadwords remain committed, and a corrected quadword can
be retried. This transaction policy belongs to the lab and does not claim
hardware transfer atomicity or timing. Validation is pure and does not copy
the entire image. Each drawing value keeps the bounded 4096-write policy.

remaining() counts register values. writes() counts accepted register values
across both modes, including NOP; ad_writes()/reglist_writes() count subsets.
qwords() includes tags and payload quadwords; pre_updates() counts only
applied PACKED PRE. Format/index/counters persist across CPU reset and clear
on explicit device reset, as with the prior attachment lifecycle.

## Original guest and independent reference

1. PACKED A+D setup: FRAME, SCISSOR, XYOFFSET, TEST, PRIM=6 (five writes).
2. REGLIST NLOOP=4, NREG=3, descriptors RGBAQ/XYZ2/XYZ2: background and
   three sprites in six quadwords. PRE=1/PRIM=0 deliberately has no effect.
3. REGLIST PRIM/RGBAQ/XYZ2 point, EOP=1, two quadwords. Final padding is
   ffffffffffffffff, deliberately unrelated to a valid XYZ2 value.

EE LQ/SQ executes 102 instructions, BREAK PC=0010002c, v0 low=0000000003400380,
high=ffffffffffffffff. GIF: 16 quadwords, three tags/one EOP, 20 values,
five A+D/15 REGLIST/zero PRE, nine vertices/five primitives/6293 pixel writes.
Remaining/index=0, final format=1/NREG=3/descriptors=510. All 4096 pixels are
checked by a separate coordinate/color oracle; RGBA FNV hash=592cff65.

LEFT verifies GIF REGLIST SMOKE PASS and displays yellow/blue/pink rectangles
and an isolated cyan point, using the existing 4x native blit. The reference
PNG is an enlargement of the actual host target, not a Vita photo. Physical
display for 0.32.0 was confirmed by the supplied log (hash 592cff65) and
photo. In 0.33.0 LEFT reuses this packet via GIF_DMA.md; 0.34.0
uses GIF_DMA_CHAIN.md; 0.35.0 uses GIF_DMA_CALL_RET.md. Host options:
--gif-reglist-smoke and --gif-reglist-ppm FILE. Old A+D/PACKED commands remain.

In 0.32.0, 16 new groups bring GIF to 56; CTest=41. Current CTest=47
with 56 separate DMA groups; EE=370, IOP=168, SIF=64. They cover
half order, odd-NREG cross-loop pairs, final padding, ignored PRE, all NREG
counts/bounds, malformed headers, first/second-value atomic rejection including
raster writes, prefix retry, Q, NOP, SQ aliases/slots, public step/budgets
1..32 and verifier negative controls.

## Primary references

PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [GSRegs.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSRegs.h): GIFTag and raw GS register fields.
- [GSState.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSState.cpp): Transfer REGLIST half consumption/padding, PRE restricted to PACKED, and raw register dispatch.

Parser, selected rejection policy, packet, target and tests are separately
written code. No upstream transfer engine, renderer or new dependency is
imported. Asynchronous DMA/path arbitration, GS VRAM/scanout, hardware timing and game
boot remain outside scope.

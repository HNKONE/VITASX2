# Selected local PSMCT24 copies in 0.61.0

The fixed BP128/BW1 local-copy slot now accepts matching source and
destination PSMCT24 in addition to matching PSMCT32. BITBLTBUF must have
SPSM=DPSM=1 for RGB24; mixed32/24 and all other format pairs reject.
TRXDIR=2 is still the synchronous copy trigger. No new state is added.

For each selected destination word,retain its high byte and replace
only low RGB24 with the source RGB24. Source alpha is ignored. For every
accepted rectangle,the result equals an immutable source snapshot with
the original destination alpha retained at every coordinate.

| Property | Selected behavior |
| --- | --- |
| Source/destination bounds | Both checked completely before effects |
| Disjoint rectangles | All four DIRX/DIRY combinations,without mirroring |
| Exact self copy | All combinations; retain every bit,count full rectangle |
| Downward overlap | Require reverse rows (DIRY) |
| Same-row rightward overlap | Require reverse columns (DIRX) |
| Left/up overlap | Normalize unnecessary reverse flags to forward |
| Unsafe overlap | Reject before bytes,counters or parser progress change |

These are the existing traversal-safe rules. Full GS page-buffer overlap
hazards remain outside this isolated slot. There is no temporary copy
surface. The high-byte mask applies independently at each destination,
including overlap; it never substitutes source alpha or TEXA alpha.

TEX0 dimensions/format,TFX/TCC and TEXA do not select transfer format.
The copy leaves color/Z arrays,IMAGE counters/carry and pending vertices
alone. Active32/24 IMAGE rejects reconfiguration and copy triggers before
effects. Normal/nested DMA staging includes all copied RGB and counters.
CPU reset retains state; GS reset clears it. Copy/texel counters aggregate
both formats with their established meanings. The command register keeps
the lab's last-trigger history; full hardware busy/timing is not modeled.

## Original guest and independent reference

First upload a32x32 PSMCT32 tile with black RGB and quadrant alpha:

| Quadrant | Retained alpha |
| --- | --- |
| Upper left | 32 |
| Upper right | 64 |
| Lower left | 128 |
| Lower right | 192 |

Upload packed RGB24 into its upper-left16x16 area. Three RGB24 copies
create four colored tiles while retaining those distinct alpha values.
Draw the upper nearest PSMCT32 sprite,where blend brightness exposes
the retained quadrant alpha. Then copy28x32 right by4 with DIRX and
32x28 down by4 with DIRY. Only RGB shifts. Draw the lower bilinear
PSMCT24 view with TA0=128,which ignores the retained high bytes.

The upper image keeps its pre-overlap snapshot. Independent equations
compute both scene snapshots,final shifted RGB and unchanged quadrant
alpha,filtering and blend. The verifier checks all12288 surface words,
every GS register,parser/counters,zero IMAGE carry and selected CPU/DMA
completion. It detects retained-alpha and copy-format damage explicitly.

18 EE instructions;7 DMA tags/364 quadwords,peak CALL depth2,empty stack.
Eleven GIF tags/one EOP,50 values (47 A+D/three REGLIST),7 vertices,
4 primitives,6561 color/Z writes,2464 samples/blends. IMAGE304 payloads/
1280 texels/two uploads. Five copies/2560 texels (768 tile+1792 overlap).

| Surface | FNV-1a checksum |
| --- | --- |
| Color | e11870a0 |
| Depth | 2cc96ba1 |
| Raw texture | 1c22baf5 |

![Native reference](../assets/gif-copy24-0.61.0.png)

25 new groups bring GIF to738. Coverage includes all4096 source/destination
format pairs,all source/destination alpha bytes,4160 horizontal and4160
vertical cases,2D size/position/direction matrices,self/disjoint/bounds,
atomic rejection/retry,mixed copy chains,partial IMAGE24,live IMAGE32,
pending UV,32/24 sampling,all geometry/filters/both views,reset,normal/
nested rollback,budgets and prior exact RGB24 IMAGE scene. References
read immutable source RGB and immutable destination alpha separately.

Host: `--gif-copy24-smoke`, `--gif-copy24-ppm FILE`,
`--gif-copy24-selftest`. Vita: startup tests,CIRCLE,TRIANGLE,L,DOWN,LEFT;
return `ux0:data/VITASX2/test-0.61.0.log` and a photo. Physical execution
remains pending. This is a64x64 diagnostic lab without BIOS/game boot,
arbitrary shared/swizzled GS VRAM,mixed formats or local readback.

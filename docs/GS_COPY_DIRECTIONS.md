# Directed safe local copies in 0.58.0

TRXPOS now retains DIRX (bit60) and DIRY (bit59) for the existing fixed
BP128/BW1/PSMCT32 texture-slot copy. Coordinates still name top-left
rectangle corners. Direction selects traversal order, not mirroring.
Both source/destination spans must fit the isolated64x64 slot.

| Case | Selected traversal and acceptance |
| --- | --- |
| Disjoint rectangles | All four direction combinations; reverse each requested axis |
| Exact self copy | All combinations; unnecessary reverse flags normalize to forward |
| Overlap toward smaller coordinate | Reverse request on that axis normalizes to forward |
| Overlap with destination below source | Require DIRY=1; visit bottom rows first |
| Same-row overlap toward the right | Require DIRX=1; visit rightmost columns first |
| Overlap toward left/up | Forward order is safe; accepted with normalized flags |

For overlapping rectangles, an axis reverses only when the corresponding
flag is set and the destination coordinate is larger. This normalization
follows the inspected PCSX2 Move setup. The selected profile then rejects
unsafe traversals before effects. It does not emulate buffered GS page
hazards or every overlap behavior supported by PCSX2's full GS memory.

Every accepted copy equals an immutable source-rectangle snapshot placed
at the destination. Core execution needs no temporary surface: safe
iteration protects unread source data. Bounds validate before traversal;
reverse indices remain inside the same checked rectangles. No wrapping,
other formats, arbitrary bases/strides or shared/swizzled VRAM is added.

Copy/texel counters retain their meanings. Rejected triggers do not change
texture, counters or parser progress. Raw direction bits remain visible
in TRXPOS even when normalized for traversal. IMAGE remains independent;
host-to-local start requires zero source coordinates and direction flags.
Busy IMAGE rejects reconfiguration. CPU reset retains directions/data;
GS reset clears them. Whole normal/nested DMA staging includes all effects.

## Original guest and independent reference

The original upload and three disjoint copies first create four16x16
tiles in a32x32 region. Draw the upper nearest sprite before overlap.
Then perform two safe overlapping copies:

1. (0,0) to (4,0), size28x32, DIRX=1.
2. (0,0) to (0,4), size32x28, DIRY=1.

The lower bilinear sprite samples the shifted result. In the final32x32
texture, independent source coordinates are x>=4?x-4:x and y>=4?y-4:y;
apply modulo16 to the original pattern. Other texture words stay zero.
The already drawn upper sprite retains its original image. The verifier
checks both snapshots, all12288 surface words, every GS register,
parser/counters and selected CPU/DMA completion state.

18 EE instructions;7 DMA tags/111 quadwords,peak CALL depth2,empty stack.
Five GIF tags/one EOP,43 values (40 A+D/three REGLIST),7 vertices,
4 primitives,6561 color/Z writes,no blends,2464 texture samples.
IMAGE:64 payloads/256 texels/one upload. Five copies/2560 texels:
768 disjoint plus896 rightward plus896 downward. No new arrays/counters.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | 2dbeb4c9 |
| Depth | 2cc96ba1 |
| Texture | 68d3c485 |

![Native reference](../assets/gif-direction-0.58.0.png)

24 new groups bring GIF to661. Tests compare immutable source snapshots,
not an in-place implementation oracle. Each of all64 widths and heights
is tested with every fitting nonnegative destination and safe/unsafe axis
flag:4160 horizontal and4160 vertical cases. Additional two-dimensional
matrices cover all relative positions/flags, normalization, disjoint/self
cases, invalid spans, corrected retries, IMAGE/pending UV, geometry/filter
equivalence, reset, normal/nested DMA rollback and budgets. Previous
disjoint-copy scene remains exact; unsafe-forward fixtures stay strict.

Host: `--gif-direction-smoke`, `--gif-direction-ppm FILE`,
`--gif-direction-selftest`. Vita: startup tests,CIRCLE,TRIANGLE,L,DOWN,LEFT;
return `ux0:data/VITASX2/test-0.58.0.log` and a photo. Physical execution
is pending. This remains a diagnostic GS lab without BIOS/game boot.

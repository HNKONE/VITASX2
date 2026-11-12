# Selected local texture copy in 0.57.0

TRXDIR=2 now performs a synchronous copy within the isolated 64x64 RGBA
texture slot. Source and destination both use BP=128, BW=1, PSMCT32.
This is not arbitrary shared/swizzled GS VRAM, framebuffer-to-texture
copying, other formats or local-to-host readback.

| Register | Selected fields |
| --- | --- |
| BITBLTBUF 0x50, upload | SBP/SBW/SPSM=0; DBP=128, DBW=1, DPSM=0 |
| BITBLTBUF 0x50, copy | SBP=DBP=128, SBW=DBW=1, SPSM=DPSM=0 |
| TRXPOS 0x51 | SSAX,SSAY,DSAX,DSAY in 0..63; direction/padding zero |
| TRXREG 0x52 | Width and height independently 1..64 |
| TRXDIR 0x53 | 0 upload, 2 selected local copy, 3 deactivate |

All source and destination spans validate before any texel or counter
changes. Disjoint rectangles and exact self copies are accepted. Partial
overlap rejects atomically; direction-dependent overlap behavior is
outside this profile. The bounded loops use no temporary texture buffer.
Touching rectangle edges are disjoint. A full-slot self copy performs
4096 bounded word assignments and counts as one copy.

Coordinates and bounds use the fixed 64-word stride/64x64 slot, independent
of TEX0 TW/TH. Copying leaves source data intact for disjoint rectangles,
changes only destination words, and never aliases color/depth arrays.
Later copies can read newly copied data. Sampling, TFX, filtering, fog,
tests, blend/masks and pending UV attributes use the updated texture.

Copy counters (`texture_copies`, `copied_texels`) are independent of IMAGE
payloads, uploaded texels, upload count and texture samples. CPU reset
retains data/history; explicit GS reset clears them. Whole DMA staging
includes both counters and every copied texel. A malformed later word
rolls back prior copies before the corrected request retries once.

An active IMAGE upload rejects copy configuration or a copy trigger,
retaining its prefix and cursor. TRXDIR=3 can still deactivate it.
TRXDIR=0 requires upload BITBLTBUF and zero source coordinates; TRXDIR=2
requires copy BITBLTBUF. These controls are A+D state, not new REGLIST
descriptors. Reserved bit rejection and existing REGLIST preflight remain.

## Original guest and independent reference

Upload the original 16x16 pattern to (0,0), then copy:

1. (0,0) to (16,0), size16x16.
2. Newly copied (16,0) to (0,16), size16x16.
3. Newly copied (0,16) to (16,16), size16x16.

The resulting 32x32 region contains four tiles. Every other texture word
remains zero. Logical TW=TH=5. Two 56x22 sprites at (4,4) and (4,34)
display all four tiles, nearest above and bilinear below; a cyan point
marks (60,60). For local pixel i,j, independent raw UV is:

    U = floor(32*(2*i+1)/7)
    V = floor(128*(2*j+1)/11)

The reference derives pattern/checker values and addressed bilinear
neighbors independently, then checks all 12288 surface words, every
GS register, parser/counters and selected CPU/DMA completion state.

18 EE instructions; seven DMA tags/105 quadwords, peak CALL depth two,
empty final stack. Five GIF tags/one EOP, 37 values (34 A+D/three REGLIST),
seven vertices, four primitives, 6561 color/Z writes, no blends.
IMAGE:64 payloads/256 texels/one upload; three copies/768 texels;
2464 texture samples. The lower sprite crosses GIF tag boundaries.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | a56484e5 |
| Depth | 2cc96ba1 |
| Texture | db44f1c5 |

![Native reference](../assets/gif-copy-0.57.0.png)

24 new groups bring GIF to 637: fields, all coordinate axes, disjoint
edge cases, incomplete/overflowing spans, overlap rejection, full self
copy, chain dependencies, size independence, separate surfaces/counters,
busy IMAGE and pending geometry, both filters/all geometry, reset,
REGLIST, normal/nested DMA rollback/retry, budgets and damaged verifiers.
Earlier host scenes retain their surfaces and work counts.

Host: `--gif-copy-smoke`, `--gif-copy-ppm FILE`, `--gif-copy-selftest`.
Vita: startup tests, CIRCLE, TRIANGLE, L, DOWN and LEFT; return
`ux0:data/VITASX2/test-0.57.0.log` and a photo. Physical execution is
pending. This remains a diagnostic GS lab without BIOS/game boot.

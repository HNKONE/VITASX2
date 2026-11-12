# Selected SCANMSK in 0.55.0

A+D register 0x22 selects scanline suppression in the existing context-1
64x64 software GS lab. No additional storage or counters are introduced.

| MSK | Selected behavior |
| --- | --- |
| 0 | Keep both row parities |
| 2 | Suppress even target rows, keep odd rows |
| 3 | Suppress odd target rows, keep even rows |
| 1 | Unsupported by this selected profile; reject atomically |

Bits 2..63 must be zero. This is A+D state, not a new four-bit PACKED
or REGLIST descriptor. Reset selects zero. CPU reset retains attached
GS state; explicit GS reset clears the mask.

Row parity uses framebuffer Y after XYOFFSET. Out-of-target and scissor
checks still apply. Masked rows return before texture sampling, fog,
alpha/DATE/Z processing, blending, FBA or FRAME writes. They do not
increment texture-sample, color/depth-write or blend counters. These
counters describe this scalar lab, not cycle timing of real GS hardware.

SCANMSK does not suppress vertex submission or primitive assembly, and
does not increment the separate XYZ3/ADC suppression counter. Changes
between vertices retain cached XY/Z/color/UV/F and use current state on
the completing kick. Masking neither clears nor resizes any surface,
nor affects IMAGE upload data/cursor. REGLIST preflight and staged whole
DMA preserve pending attributes and mask state on rejection.

## Original guest and independent reference

Three columns at x=4,24,44 use MSK=0,2,3. Each top 16x20 textured sprite
at y=4 uses F=255. Each bottom 16x20 rectangle at y=34 is two textured
XYZF triangles with F=0 at the left and F=255 at the right. Independent
reference F is floor(255*(2*(x-left)+1)/32); parity is derived directly
from target y. The pattern is the original 16x16 RGBA test texture.

A yellow point at (24,60) survives MSK=3. Another yellow point at (4,60)
is suppressed by MSK=2; background remains there. Mask zero then allows
the final cyan point at (60,60). This also verifies that a masked point
still advances vertex/primitive state.

18 EE instructions; seven DMA tags/136 quadwords, peak CALL depth two,
empty final stack. Five GIF tags/one EOP, 68 values (65 A+D/three REGLIST),
29 vertices, 13 primitives, 5378 color and Z writes, no blends or ADC
skips. IMAGE: 64 payloads, 256 texels, one upload, 1280 texture samples.
The verifier checks every color/depth/texture word, every GS register,
parser/counters and selected CPU/DMA completion state.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | 610d85c5 |
| Depth | 1bbcbc58 |
| Texture | bef5cd25 |

![Native reference](../assets/gif-scanmask-0.55.0.png)

21 new groups bring GIF to 589. Coverage includes all rows, reserved
fields, all primitive/flat/IIP/fog and textured/filter paths, offset and
scissor, mask changes during assembly, AFAIL/DATE/Z/blend/mask routing,
reset/live IMAGE, REGLIST and normal/nested DMA rollback/retry, budget
splits and negative verifier probes. Earlier XYZF scene remains exact.

Host: `--gif-scanmask-smoke`, `--gif-scanmask-ppm FILE`,
`--gif-scanmask-selftest`. Vita: startup tests, CIRCLE, TRIANGLE, L,
DOWN and LEFT; return `ux0:data/VITASX2/test-0.55.0.log` and a photo.
Physical 0.55.0 execution is pending. This is still a diagnostic lab,
without BIOS/game boot, hardware GS precision or complete GS VRAM.

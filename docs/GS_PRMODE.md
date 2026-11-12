# Selected primitive attribute control in 0.56.0

A+D PRMODECONT (0x1a) selects which subsequent writes supply primitive
attributes. A+D PRMODE (0x1b) supplies selected attributes when AC is zero.
The existing scalar rasterizer and pending vertex attributes are reused.

| State or write | Selected effect |
| --- | --- |
| Reset | AC=1, effective PRIM=0, active PRMODE history=0 |
| PRIM with AC=1 | Replace geometry and attributes |
| PRIM with AC=0 | Replace only geometry bits 0..2 |
| PRMODE with AC=0 | Replace attributes, retain current geometry |
| PRMODE with AC=1 | Consume the write without changing GS registers/state |
| Change AC | Change subsequent write handling; retain effective attributes |

There are no two latent attribute banks to multiplex on an AC change.
An inactive PRMODE write does not reappear when AC later becomes zero.
Returning to AC=1 does not restore an earlier PRIM value: the next full
PRIM write can replace it. These write semantics follow the inspected
PCSX2 handlers rather than a hypothetical immediate source mux.

Lab register 0 stores normalized effective PRIM. Register 0x1a stores AC;
0x1b records the last accepted active PRMODE value for diagnostics.
This history remains after a later PRIM write, and is not read as a
latent source. The existing 128-register array is reused.

Selected PRMODE attributes are IIP, FGE, ABE and paired TME/FST. Supported
values are combinations of 0x8,0x20,0x40,0x110. Kind bits, AA1, CTXT/FIX,
reserved bits and unpaired TME/FST reject atomically, including on an
inactive malformed write. PRMODECONT accepts only AC. Existing strict
PRIM input validation still applies even when its attributes are ignored.
IIP in active PRMODE is retained but ignored by points and flat sprites.

PRIM writes on every existing wire path, including PRE, keep the lab's
assembly-reset policy. PRMODE and AC writes do not discard pending
vertices. Effective attributes apply on the completing kick; cached
color/UV/Z/F remain paired with their vertices. Texture/filter/fog,
alpha/depth/blend and SCANMSK use the existing common path. CPU reset
retains attached GS state; GS reset restores AC=1. IMAGE uploads are
independent. REGLIST preflight and staged DMA remain atomic.

## Original guest and reference

Three 16x20 top panels at x=4,24,44 and y=4 compare direct PRIM textured
fog, equivalent PRMODE textured fog with conflicting PRIM attributes,
and PRMODE untextured alpha blending. The first two are pixel-identical
up to translation. Third top RGB is an independent half blend over the
background: 0x4084406c. Three bottom rectangles at y=34 use two triangles
each. First two use equivalent textured fog. Third uses untextured IIP
from 0x802080c0 to 0x80c08020, then affine fog. For local x:

    q = 2*x + 1
    source_channel = floor((left_channel*(32-q) + right_channel*q)/32)
    F = floor(255*q/32)

Finally AC=1 and full PRIM reset restore unshaded yellow/cyan points.
The verifier independently checks all 12288 surface words, every GS
register, parser/counters and selected CPU/DMA completion state.

18 EE instructions; seven DMA tags/149 quadwords, peak CALL depth two,
empty final stack. Five GIF tags/one EOP, 81 values (78 A+D/three REGLIST),
28 vertices, 12 primitives, 6018 color and Z writes, 320 blended pixels.
IMAGE: 64 payloads, 256 texels, one upload, 1280 texture samples.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | bec96865 |
| Depth | 962d6998 |
| Texture | bef5cd25 |

![Native reference](../assets/gif-prmode-0.56.0.png)

24 new groups bring GIF to 613. Tests distinguish write selection from
a latent mux, cover all selected attributes and PRIM wire paths,
geometry equivalence, inactive writes, pending geometry, IIP, reset,
filter/SCANMSK/alpha/IMAGE interactions, REGLIST, normal/nested DMA
rollback/retry, step/budgets and damaged verifier checks. Previous
surfaces/counters stay exact; old full-register oracles include AC=1.

Host: `--gif-prmode-smoke`, `--gif-prmode-ppm FILE`, `--gif-prmode-selftest`.
Vita: startup tests, CIRCLE, TRIANGLE, L, DOWN and LEFT; return
`ux0:data/VITASX2/test-0.56.0.log` and a photo. Physical execution is
pending. This remains a 64x64 diagnostic GS lab without BIOS/game boot,
hardware GS precision, STQ/perspective or complete GS VRAM.

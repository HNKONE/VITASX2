# Selected GS fog in 0.53.0

PRIM.FGE (bit 5) now composes with every existing selected primitive,
flat/IIP color, fixed-UV TME and ABE. The integer 64x64 lab coverage,
texture storage and alpha/depth rules remain as previously documented.

| Register or wire encoding | Selected field |
| --- | --- |
| A+D FOG, address 0x0a | F in bits 56..63 |
| REGLIST descriptor 0xa | Same raw FOG layout |
| PACKED descriptor 0xa | F in bits 100..107 of the 128-bit payload |
| A+D FOGCOL, address 0x3d | RGB in bits 0..23 |

Other bits in these values reject atomically, following this project's
strict subset policy. FOGCOL is not a REGLIST descriptor. XYZF2/XYZF3,
STQ, perspective, context 2 and hardware subpixel precision remain outside
this implementation. Use separate FOG writes followed by XYZ2 or XYZ3.

FOG is a current vertex attribute, latched at each XYZ kick. Points use
the current F. Sprites use the second vertex F for the whole rectangle.
Lines interpolate F using the existing half-open integer DDA parameter.
Triangles use pixel-center barycentrics, independently of color IIP.
The interpolated F is floored to an unsigned byte before fog shading.
Reversed winding swaps F with its vertex; strip/fan continuation carries
the corresponding cached F even after a suppressed kick. FOG/FOGCOL
writes do not flush pending geometry. FOGCOL applies at the completing
kick. CPU reset retains attached GS state; GS reset clears registers and
both pending F latches. DMA staging copies those latches too.

For each RGB channel after texture filtering and TFX:

    result = floor((source * F + fog_color * (256 - F)) / 256)

Alpha is unchanged. F=0 selects fog RGB exactly; F=255 is one step short
of source RGB, deliberately using 256 rather than 255 as denominator.
The convex sum needs no saturation or dependence on COLCLAMP. Alpha
testing, DATE, Z, PABE/ABE, FBA and FRAME masking then use the existing
fragment path. FGE-off bypasses fog and its interpolation divisions.

## Original guest and independent reference

The 16x16 uploaded pattern is the original earlier pattern, with all
other texels zero. Top: four 12x20 textured sprites at x=4,18,32,46 and
y=4, using F=0,64,128,255. Bottom: two textured triangles form a 56x24
rectangle at (4,32), with F=0 on the left and F=255 on the right. Their
UV is constant (8,8); independently expected pixel-center F is
floor(255*(2*(x-4)+1)/112). A cyan point at (60,60) bypasses fog.

18 EE instructions; seven DMA tags, 121 quadwords, peak CALL depth two,
empty final stack. Five GIF tags / one EOP, 53 values (50 A+D, three
REGLIST), 17 vertices, eight primitives, 6401 color and depth writes,
zero blends. 64 IMAGE payloads, 256 texels, one upload, 2304 samples.
The verifier compares every color/depth/texture word, every GS register,
parser/counters, CPU completion and DMA state, not just hashes.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | aecf76a5 |
| Depth | 53a26aa1 |
| Texture | bef5cd25 |

![Native reference](../assets/gif-fog-0.53.0.png)

Host: `--gif-fog-smoke`, `--gif-fog-ppm FILE`, or `--gif-fog-selftest`.
24 new groups include all byte coefficients and 65536 independent RGB
point cases, padding rejection, wire paths, primitive interpolation,
suppressed strip/fan attributes, TFX/TCC, AFAIL/blend/DATE, CPU reset,
REGLIST and nested DMA rollback/retry, budgets, damaged verifiers and
the complete previous texture-size guest. Full GIF total: 545.

On Vita run the startup tests, CIRCLE, TRIANGLE, L, DOWN and LEFT.
Return `ux0:data/VITASX2/test-0.53.0.log` and a photo of the fog scene.
This remains a diagnostic software GS lab, without BIOS/game boot.

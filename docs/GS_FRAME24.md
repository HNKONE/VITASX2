# Selected PSMCT24 framebuffer in 0.62.0

FRAME_1 now accepts FBP=0, FBW=1 and PSMCT24 (PSM=1), alongside
PSMCT32. The 64x64 color array remains independent of texture and depth;
this does not add shared or swizzled GS VRAM. Other formats, framebuffer
bases, strides and reserved bits still reject before any parser effects.

| Stage | PSMCT24 behavior |
| --- | --- |
| Color write | Replace RGB; preserve every previous high byte |
| FRAME.FBMSK | Combine with an implicit high-byte mask |
| ALPHA.C=destination alpha | Use 128, independent of the retained byte |
| Source alpha, ATST, PABE | Use the current shaded source alpha |
| FBA | Cannot change the retained byte |
| DATE enabled, either DATM | Reject the fragment, including depth |
| AFAIL | Retain independent color/depth routing |
| Z test, ZMSK, clipping, SCANMSK | Retain their existing behavior |

The DATE behavior follows PCSX2's PS2-tested software-renderer profile.
It deliberately rejects the draw: treating absent alpha as an automatic
pass would disagree with that profile. This early rejection precedes
texture sampling in the diagnostic counter model. Counters otherwise
retain the lab's existing meanings, including color write attempts when
FBMSK masks every bit; these are not hardware performance counters.

FRAME changes retain pending geometry and IMAGE transfer/carry. The
completing vertex uses the current FRAME format. CPU reset retains GS;
GS reset clears surfaces and restores PSMCT32. Whole-request DMA staging
also rolls back changes to FRAME and writes produced in either format.

Semantic references, pinned to the project's existing PCSX2 revision:

- [GSRendererSW.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/Renderers/SW/GSRendererSW.cpp): DATE rejection and high-byte mask.
- [GSDrawScanlineCodeGenerator.all.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/Renderers/SW/GSDrawScanlineCodeGenerator.all.cpp): 24-bit destination-alpha factor and FBA.

The new implementation is written for the bounded scalar lab; no new
upstream code or dependency is imported.

## Original guest and reference

Eight tiles first receive raw alpha 0,32,128,224 and RGB 0x202020.
The upper four tiles blend in PSMCT32 using their actual destination
alpha. The lower four blend in PSMCT24 using factor128, while retaining
their distinct raw high bytes. A magenta stripe with DATE enabled must
leave the lower tiles and their depth unchanged. A cyan point completes
the packet. The reference calculates each channel with floating-point
floor, independently of the renderer's integer blend implementation.

18 EE instructions; seven nested DMA tags,62 quadwords,peak depth2.
Two GIF tags,61 values (58 A+D,three REGLIST),37 vertices,19 primitives;
8257 color/depth writes,2080 blended pixels,no texture work. Verifier
checks all12288 surface words,registers,parser and selected CPU/DMA
completion. Color FNV-1a `41ebfad5`; depth `cc7ee821`.

![Native reference](../assets/gif-frame24-0.62.0.png)

24 new groups bring GIF to762. They cover all64 FRAME formats,invalid
fields,65536 source/destination alpha pairs,all mask bits,all81 ALPHA
equations in clamp/wrap modes,every source alpha and ATST,all AFAIL
routes,ZMSK,DATE/DATM,PABE,FBA,pending geometry,all geometry families,
texture views/filters,reset,EE delay slots,normal/nested DMA rollback,
budgets1..20,partial IMAGE24 carry and the previous COPY24 scene.

Host: `--gif-frame24-selftest`, `--gif-frame24-smoke`,
`--gif-frame24-ppm FILE`. Vita: startup tests,CIRCLE,TRIANGLE,L,DOWN,LEFT.
Expected LEFT: upper tiles vary in brightness,lower tiles have the same
RGB,no magenta stripe,a cyan point. Return
`ux0:data/VITASX2/test-0.62.0.log` and a photo. Physical0.62.0 testing is
pending. BIOS/game boot,shared VRAM,other framebuffer formats and
hardware raster precision remain outside this diagnostic profile.

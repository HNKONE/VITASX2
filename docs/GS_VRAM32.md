# Shared framebuffer/depth local memory (0.88.0)

`GifGs::Profile::Shared32` explicitly selects a shared 4 MiB GS memory bank
for PSMCT32/PSMCT24 framebuffer and PSMZ32 depth operations. Default Lab64
retains its isolated 64x64 color/depth/texture arrays, graphics fixture and
all previous qualification checkpoints. Normal host/Vita ELF loading still
selects Lab64; the SDK probe opts into Shared32 before executing any guest
instruction, alongside the existing KernelDisplay/KernelEntry selections.

## Addressing and storage

`GsVram32` stores 1,048,576 raw 32-bit words. PSMCT32 and PSMCT24 use identical
word addresses; a 24-bit write preserves the stored high byte. PSMZ32 uses
the same table layout with a final word-address XOR of 0x600. Color and depth
are views of the same physical storage, including aliased addresses.

| Address component | Unit/layout |
| --- | --- |
| Local-memory base BP | 256-byte block, 14-bit field |
| FRAME.FBP / ZBUF.ZBP | 8 KiB page; converted to BP by multiplying by 32 |
| Buffer width BW | 64 pixels, 6-bit field |
| Page | 64x32 pixels / 8 KiB |
| Block | 8x8 pixels / 256 bytes, swizzled within the page |
| Column | 8x2 pixels / 64 bytes, swizzled within the block |
| Coordinates | 11-bit X/Y fields |
| Physical wrap | Final word address modulo 1,048,576 |

Production code packs the address bits directly. Tests independently use
PCSX2's literal block/column reference tables. Z XOR happens after adding BP,
not before: non-page-aligned bases are tested explicitly. Standalone memory
addressing includes BW=0 and field masking; the selected renderer requires
FRAME.FBW 1..63. Stride does not impose an artificial X clipping boundary.

Cold memory and full `GifGs::reset()` are deterministically zero-filled for
this lab. This is a reproducibility policy, not a claim about power-on VRAM
contents. `soft_reset()` and CPU CSR RESET preserve every physical word and
cumulative graphics counters, while clearing parser/render configuration.

## Selected rendering behavior

FRAME accepts FBP 0..511, FBW 1..63, PSMCT32/24 and full FBMSK. ZBUF accepts
ZBP 0..511, PSMZ32 and ZMSK. Reserved bits and other formats reject before
effects. DTHE=0 is retained; dithering remains unselected. The existing
integer raster policy and fragment stages operate on the new color/Z views:
scissor, scan mask, alpha/DATE/Z tests, FBMSK, blending, PABE and FBA.
The coordinate domain is 2048x2048, bounded by SCISSOR. Points, lines,
triangles and sprites retain their existing integer raster rules; this is
not a new subpixel-accuracy claim.

Texture-enabled PRIM/PRMODE, TEX0 and transfer registers 50..53 reject in
Shared32. They must not use the legacy isolated texture array while color/Z
use shared memory. Host-to-local IMAGE upload, local copies, texture formats,
CLUT, Z24/16, context 2 and display-circuit scanout need further work.

`local_memory()` is a host observer of physical words. `frame_pixel` and
`depth_pixel` observe current FRAME/ZBUF coordinates. The old array accessors
are Lab64 observations. Existing color/depth checksums cover the first 64x64
logical samples of their selected views; the new `gs_vram.hash` separately
covers every physical byte, low byte first, using FNV-1a. The old 64x64 PPM
exporter rejects Shared32 before opening a file because it lacks explicit
framebuffer geometry and display semantics.

GIF DMA stages a deep copy of the selected memory and parser. A late failed
payload discards that copy; no prefix color, depth, register, counter or DMA
completion commits. Allocation failure also rejects the request. Successful
commit moves the staged state into place without another 4 MiB allocation.
The synchronous lab temporarily needs the live and staged banks; performance
and asynchronous GS scheduling are outside this step.

## Original SDK checkpoints

The pinned Hello World executable, original EE instructions and existing
empty-ROM IOP FileIO peer remain unchanged. Qualification compares the whole
240-byte setup packet with `setupscr.2` in the linked ELF.

| Boundary | PC | Counted instructions |
| --- | --- | ---: |
| Before first GIF DMA start | 00101058 | 64246 |
| After successful setup DMA | 0010105c | 64247 |
| Original init_scr JR/delay-slot return to main | 0011e310 | 64256 |
| First font-setup DMA rejection | 00100054 | 64758 |

The first DMA commits 15 qwords, 14 A+D writes and one completed packet.
FRAME=000a0000, ZBUF=008c, XYOFFSET=(1728,1936), SCISSOR=(0..639,0..223).
The original sprite clears 640x224 pixels and writes the same number of Z
samples: 143,360 each. Both values are zero; the independently checked full
VRAM hash remains ce1c9dc5. D_STAT bit 2 becomes pending through the existing
normal DMA completion. No GS IRQ, display event or SDK result is fabricated.

`init_scr` returns through its real JR RA and ADDIU SP delay slot to
main+0x18. The program calls scr_printf/scr_putchar and prepares a six-qword
font-upload setup packet at 0011eca0. Its original SW at scr_putchar+0x20
sets the first glyph X/Y to zero. Qualification compares all 96 bytes with
the original `setupchar.1` template plus that observed guest write; live RAM
is never patched by the observer.

The real next stop is SW ac43ffe0 at scr_putchar+0x54, attempting D2_CHCR
1000a000=0x101. A diagnostic decoder copy accepts the header and rejects
BITBLTBUF value 000a000000000000 (DPSM32, DBW=10). The live previous packet,
shared memory, parser/registers and completed-transfer counts are unchanged;
CHCR remains 1, MADR=0011eca0 and QWC=6 remain pending. CP0 exception events
remain zero. Text glyphs and an SDK screen are not yet produced.

## Primary evidence

PCSX2 commit
[c83f7bd88f27f10f865942d2fc38cc7695f250c5](https://github.com/PCSX2/pcsx2/tree/c83f7bd88f27f10f865942d2fc38cc7695f250c5):

- [GSTables.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS/GSTables.cpp),
  blob 3581209b8217378f473f9de22a9dbc8c45ca49b6: blockTable32 and columnTable32.
- [GSLocalMemory.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS/GSLocalMemory.h),
  blob d4786e471570c9b1c6807d41f8a7b21518722cfa: GSOffset/GSSwizzleInfo,
  BP units, page-width addressing and swizzle32Z's final XOR.
- GSRegs.h fields and PS2SDK scr_printf.c at the commits/blob IDs in
  [GS_DISPLAY.md](GS_DISPLAY.md) establish FRAME/ZBUF units, the real setup
  sprite and font-upload requests. No upstream renderer or SIMD backend is
  imported into this bounded scalar implementation.

## Validation and device handoff

Mandatory `gs_vram32` has 17 groups: independent table comparisons,
non-aligned bases, field/wrap edges, a bijection over all physical words,
32/24/Z aliasing, deep-copy/reset, 640x224 exact color/Z writes and scissor,
PSMCT24/FBMSK, cross-view visibility, unsupported operations, DMA rollback
and commit, CSR reset, real EE DMA step/timed/split equivalence and Lab64
isolation. Release and Debug ASan/UBSan pass 101/101 CTests. All 123 canonical
0.87.0 reports remain byte-identical; all 150 reports, including 27 new
observations, match Release/Debug. Build-dependent provenance is excluded.

CI builds and verifies a real ARMv7 VPK, with candidate publication disabled.
This stage does not change the Vita-visible raw ELF profile, so no manual
Vita test is needed. Shared-memory font/IMAGE uploads and a display path are
the next work before a useful SDK graphics candidate can be handed over.

The later [0.89.0 SharedUpload32 selection](GS_UPLOAD.md) adds forward
CT32/24 IMAGE uploads and passes this font-upload checkpoint. Shared32
alone retains its earlier contract and stop above.

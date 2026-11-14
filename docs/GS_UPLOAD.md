# Shared-memory IMAGE uploads and SDK text (0.89.0)

`GifGs::Profile::SharedUpload32` inherits Shared32 color/depth storage and
adds bounded forward host-to-local PSMCT32/24 uploads. Lab64 and Shared32
retain their old maps, transfer rules and checkpoints. Normal Vita ELF
loading still selects Lab64; the SDK qualification selects the new renderer
before executing the unchanged guest.

## Selected transfer contract

| Register | Selected fields |
| --- | --- |
| BITBLTBUF 50 | DBP 0..16383 in 256-byte blocks; DBW 1..63 in 64-pixel units; DPSM CT32/24 |
| TRXPOS 51 | DSAX/DSAY 0..2047; forward traversal; source coordinates zero |
| TRXREG 52 | RRW/RRH 1..2048 |
| TRXDIR 53 | 0: begin host-to-local; 3: cancel |

Source BITBLTBUF fields, reserved bits, other formats/directions and local
copies reject. At TRXDIR=0, validate the whole register tuple and require
X+width and Y+height <=2048 before latching destination, format and cursor.
Physical 4 MiB wrap follows the existing GS word mapper. Coordinate wrap,
reverse traversal and local-to-host readback remain unselected.

IMAGE data is little-endian, row-major within the transfer rectangle.
CT32 consumes four bytes per pixel. CT24 consumes packed RGB triples and
preserves the stored high byte, including partial RGB triples across qwords
and IMAGE tags. Final qword padding is ignored. Headers retain the existing
64-qword bound and reject oversized/reserved fields before parser effects.
A larger transfer can use multiple bounded IMAGE tags.

Uploads write shared physical memory directly. FRAME masks, SCISSOR and
fragment tests do not affect them. A color/depth view of the same address
immediately observes the uploaded word. Texture sampling is still unselected;
no isolated texture fallback is used in the shared profile.

Active transfers reject BITBLTBUF/TRXPOS/TRXREG changes and another begin.
Cancel retains completed pixels, clears partial bytes and leaves the last
cursor observation until reconfiguration. Soft/CSR reset discards cursor and
partial state while preserving physical memory and cumulative counts. Full
reset clears both. GIF DMA deep-stages memory and cursor state; a later bad
payload rolls back the entire request, including upload completion counts.

`image_qwords` and `uploaded_pixels` count payload qwords and pixels.
`vram_uploads` counts completed shared transfers; the legacy `texture_uploads`
counter remains zero for this profile. Fragment `pixel_writes`/`depth_writes`
do not count uploads. New `gs_upload` reports expose the latched BP/BW/PSM,
active state, remaining pixels, partial bytes/RGB and cumulative counts.

## Unchanged PS2SDK result

The original Hello World now executes scr_putchar's setup and pixel-building
instructions, submits its original IMAGE DMA, writes `Hello, World!\n` into
the 640x224 framebuffer, and returns from scr_printf through its JR/delay
slot. No EE instruction, PC, GPR, source packet or framebuffer is patched by
the qualification host.

| Boundary | PC | Counted instructions |
| --- | --- | ---: |
| Before first glyph setup DMA | 00100054 | 64757 |
| After setup, waiting for 64 pixels | 00100058 | 64758 |
| Before first glyph IMAGE data DMA | 001000e0 | 65464 |
| After first 64 pixels commit | 001000e4 | 65465 |
| scr_printf returns to main+0x24 | 0011e31c | 134950 |
| Root waits in nanosleep / WaitSema | 001058b8 | 135384 |

The SDK emits 94 eight-by-eight blocks: 13 ordinary characters at seven-pixel
spacing, 80 blank cells clearing the next line, and cursor character 219 at
(0,8). The probe records the actual DMA source pixels for each block. An
independent Python reference reads the pinned ELF's 2048-byte MSX font and
checks every source pixel, position, character, color and payload size.
It applies the original spacing/clear/cursor policy and independent literal
GS block/column tables to a fresh reference memory image, then compares all
4,194,304 bytes with the actual GS memory. This also checks overlapping
eight-pixel glyphs at seven-pixel spacing and absence of unintended writes.

After the print call: 189 DMA transfers, 2083 qwords, 95 completed packets,
390 A+D writes, 1504 IMAGE qwords, 6016 uploaded pixels and 94 shared upload
completions. The initial sprite's fragment color/Z counts remain 143360 each.
The full physical FNV-1a hash is b91cc705; the first-64x64 color-view hash is
905c558c. The complete VRAM SHA256 is
c57124a804fbf4f789b180f074def9658ec49cf02a0938d964e163270f2a6579.

Qualification exports the verified, explicitly addressed framebuffer as
`gs-upload-frame.ppm` (640x224), records input glyphs/font/memory hashes in
`gs-upload-glyphs.json`, and retains the full physical snapshot. This is a
framebuffer capture, not emulated display-circuit scanout or a Vita screen.

The guest then enters its original sleep path. Root thread 1 waits on
semaphore 25; no thread is runnable. Timer 2 is at count 227, target 62179,
with zero IRQ events under the existing instruction-only clock. Qualification
preserves this genuine wait, all SIF completions and the framebuffer. It
injects no elapsed time, interrupt, semaphore signal or forced wakeup.
Idle timer progress and the Vita presentation path require further work.

## Primary evidence

PCSX2 at
[c83f7bd88f27f10f865942d2fc38cc7695f250c5](https://github.com/PCSX2/pcsx2/tree/c83f7bd88f27f10f865942d2fc38cc7695f250c5):
[GSLocalMemoryMultiISA.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS/GSLocalMemoryMultiISA.cpp),
blob 897a2513e7e778162672f75ca19558ebc7959469. WriteImage/WriteImage24 provide
forward destination traversal and packed 24-bit stream evidence. Existing
word-layout references and base units are in [GS_VRAM32.md](GS_VRAM32.md).

PS2SDK at
[631461f08e9586d31972b9a88a4b1b11a93e1026](https://github.com/ps2dev/ps2sdk/tree/631461f08e9586d31972b9a88a4b1b11a93e1026):
[scr_printf.c](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/debug/src/scr_printf.c),
blob 413aae83fafb7815388feb4d3f6f1892baa7616f, establishes the real glyph
setup, 8x8 MSX font expansion, DMA order, spacing, line clear and cursor.
The archive, sample sources and linked ELF remain pinned by qualification.

## Validation and handoff

Mandatory `gs_upload` has 17 groups: selection isolation; exact 32-bit
memory/stride/base/wrap/padding; 24-bit partial streams and retained alpha;
color/Z visibility and fragment bypass; busy/invalid/extent rejection;
edge coordinates and malformed headers; cancel/reset; DMA rollback/commit;
CSR lifetime and real EE step/timed/split execution. Release and Debug
ASan/UBSan pass 102/102 CTests. All 150 earlier canonical reports remain
byte-identical; all 182 reports agree between profiles, as do the framebuffer
and full-memory snapshots. Build-dependent provenance is excluded.

CI builds and validates the ARMv7 VPK. Candidate publication remains off:
normal Vita loading still uses the existing raw Lab64 path. A useful device
candidate needs a deliberate display/presentation path for the new SDK frame;
no manual Vita check is requested for this intermediate version.

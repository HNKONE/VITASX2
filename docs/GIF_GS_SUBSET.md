# Selected GIF/GS graphics probe in 0.37.0

This is an original, bounded graphics lab: EE SQ -> selected GIF PACKED/REGLIST registers ->
selected GS state -> a fixed 64x64 RGBA software target. It is not a full GS,
PS2 VRAM/scanout model or a hardware-accurate rasterizer.

## CPU boundary and ownership

A shared GifGs attachment is optional. One exact write-only quadword port at
10006000 (90006000/b0006000 aliases) accepts guest SQ. CPU SQ retains its
existing align-down behavior, so offsets 0..15 address the same selected port.
Both GPR 64-bit lanes reach the device together; no two partial writes occur.
Neighboring FIFO addresses are not selected. Scalar/wide/merge/read/fetch paths
cannot consume the stream. ELF loading still accepts main RAM only.

CPU reset retains the device, its stream and image; explicit device.reset
clears state. Test helpers restore the prior attachment before benchmark.
Ownership prevents dangling pointers. Execution is single-threaded. No GS
work is added to the timed EE ALU benchmark. No hardware interrupt is emitted.

## Selected packet profile

NLOOP uses bits 0..14, EOP bit 15, NREG bits 60..63 (zero means 16).
FLG=PACKED (0) supports PRIM(0), RGBA(1), XYZ2(5), A+D(E), NOP(F).
FLG=REGLIST (1) supports raw 64-bit PRIM(0), RGBAQ(1), XYZ2(5), NOP(F),
two values per quadword; final odd high half is padding. Other modes reject.
Reserved fields and unused descriptor nibbles must be zero. In PACKED, PRE may apply selected PRIM 0/3/6 or triangle IIP=0x0b
only after the header validates and only for nonzero NLOOP. Non-PRE PRIM bits
must remain zero. REGLIST ignores PRE and header PRIM bits. Descriptor index
advances per accepted register value and wraps at NREG, including between the
two halves of a REGLIST quadword. See GIF_PACKED.md and GIF_REGLIST.md for
wire fields, Q and padding semantics. The lab limit is 64 loops, at most 1024
register values per tag (1024 PACKED or 512 REGLIST payload quadwords).
Zero-loop tags are supported.
Multiple tags may precede EOP. A+D payload is a raw 64-bit value and an 8-bit
address; remaining high-word bits must be zero in this strict profile.

Rejected quadwords change no parser counter, GS register, pending vertex or
pixel. A valid prefix remains committed; the caller can retry the rejected
payload. REGLIST preflights both values before either changes state or draws;
this per-quadword rejection is a lab policy, not hardware bus timing.
Incomplete packets wait for another SQ; EOP count advances only when
the tag's final payload is accepted. There is no allocated packet queue,
DMA/path arbitration, FIFO fullness/backpressure or hardware transfer timing.

| A+D register | Selected behavior |
|---|---|
| PRIM 00 | 0=point, 3=triangle list (IIP optional), 6=sprite; other bits reject; clears pending vertices |
| RGBAQ 01 | Raw RGBA bytes, Q retained but unused |
| XYZ2 05 | 12.4 XY must be integer-aligned; Z=0; kick point/sprite/triangle vertex |
| NOP 0f | Accepted without changing drawing state |
| XYOFFSET_1 18 | Selected aligned 16-bit offsets, subtract before clipping |
| SCISSOR_1 40 | 11-bit inclusive bounds; empty/reversed ranges discard |
| TEST_1 47 | Zero only, all tests disabled |
| FRAME_1 4c | FBP=0, FBW=1, PSMCT32; upper FBMSK preserves destination bits |

Other addresses/fields reject. There are no textures, perspective interpolation, strips/fans,
alpha/depth/stencil tests, blending or GS IRQ registers. Sprites are integer
half-open rectangles between two vertices, flat current color at the second
vertex. Coordinates are clipped to target/scissor before writes. Each drawing
command performs at most 4096 pixel writes. Pixels store R in bits 0..7,
G 8..15, B 16..23, A 24..31; alpha is copied raw. This is an explicit lab
raster policy, without GS subpixel/VRAM layout/dither/scanout accuracy claims.
Triangles use three vertices and current third-vertex color when flat;
IIP stores per-vertex RGBA and interpolates as described in GS_GOURAUD.md.
Their integer pixel-center edge policy is detailed in GS_TRIANGLES.md. Reset initializes opaque black, a full-target scissor and the selected frame.

## Original guest probe and display

An EE LQ/SQ loop reads an original packet from RAM and sends it to GIF. It sets
state, paints background, three overlapping colored sprites and a yellow point.
Host code does not copy a prepared image as a substitute for guest execution.

The retained original A+D probe expects GIF SMOKE PASS: EE=132 instructions, fault PC=0010002c,
v0 low=00c00300/high=5, 21 quadwords, one tag/EOP, 20 A+D writes,
remaining=0, nine vertices/five primitives, 6145 pixel writes. Every pixel is
checked against an independent coordinate/color reference. FNV-1a over RGBA
bytes in row order is e806e93d. Test preview is a nearest-neighbor enlargement
of the actual host framebuffer, not a Vita screenshot.

LEFT on Vita now sends the mixed PACKED/REGLIST probe via GS_GOURAUD.md,
gets the current native display framebuffer
and copies the target at 4x scale to a 256x256 area. GIF DISPLAY READY means
the blit was submitted; actual console display still requires device testing.
In 0.37.0 expect three color-gradient triangles and one cyan point. The old
red/green/blue/yellow A+D and orange/purple/teal/white PACKED images were
confirmed by supplied Vita photos. REGLIST 0.32.0 is also confirmed;
normal DMA 0.33.0 is also confirmed. The 0.34.0 four-tag chain is also
confirmed. The 0.35.0 nested CALL/RET transport is also confirmed;
flat triangles in 0.36.0 are also confirmed. New Gouraud triangles in
0.37.0 await device testing.
CROSS/CIRCLE/other normal controls replace the demo screen; START exits.

Host: --gif-selftest, --gif-smoke, --gif-ppm FILE. The PPM exports native
64x64 RGB after the same guest probe, without changing graphics state.
The newer --gif-packed-smoke/--gif-packed-ppm and --gif-reglist-smoke/--gif-reglist-ppm
select their respective retained guest probes.
104 GIF groups are separate from EE=370, IOP=168, SIF=64 and DMA=56; CTest=47.
Tests cover all register/packet boundaries, NREG=16, malformed data atomicity,
SCISSOR/offset/mask/coverage, SQ aliases/lane/slot behavior, ownership/reset,
public step/budgets 1..32 and independent pixel/verifier negative controls.

## Primary references

Selected PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:

- [GS/GSRegs.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSRegs.h): GIFTag and selected GS register IDs/fields.
- [Gif.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Gif.h): NLOOP/EOP/PRE/FLG/NREG definitions.
- [HwWrite.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwWrite.cpp): quadword FIFO page 06 dispatch to WriteFIFO_GIF.

Additional primary reference for packed fields, Q and PRE/NLOOP handling:
[GSState.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/GS/GSState.cpp).

No upstream renderer, DMA/GIF engine, shader, VRAM implementation or game
content is imported. Strict subset limits, reset lifecycle and rendering are
original lab choices. Passing this pattern is not a BIOS/game-boot verdict.

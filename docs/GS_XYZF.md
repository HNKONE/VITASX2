# Selected XYZF2/XYZF3 in 0.54.0

XYZF combines a vertex's XY, unsigned 24-bit Z and eight-bit fog factor F.
It now feeds the existing integer 64x64 GS lab through all selected wire
formats. The previous separate FOG + XYZ2/3 path remains available.

| Encoding | X | Y | Z | F | Suppression |
| --- | --- | --- | --- | --- | --- |
| A+D / REGLIST XYZF2, 0x4 | 0..15 | 16..31 | 32..55 | 56..63 | Draw kick |
| A+D / REGLIST XYZF3, 0xc | 0..15 | 16..31 | 32..55 | 56..63 | Always suppressed |
| PACKED XYZF2, descriptor 0x4 | 0..15 | 32..47 | 68..91 | 100..107 | ADC bit 111 |
| PACKED XYZF3, descriptor 0xc | 0..15 | 32..47 | 68..91 | 100..107 | Always suppressed |

Bit positions are inclusive. PACKED padding must be zero. As before,
XY fractional nibbles must be zero: this remains integer rasterization,
not hardware subpixel GS precision. Other unsupported descriptors stay
strict. REGLIST odd high-half padding remains ignored.

Both XYZF forms replace current FOG before kicking or caching the vertex.
The common XYZ latch (register 5 in lab diagnostics) stores zero-extended
24-bit Z; the common FOG latch (register 0xa) stores F in bits 56..63.
There are no extra persistent XYZF2/3 registers or new storage arrays.
XYZF3 and ADC still update both latches and primitive assembly while
suppressing that draw. Later XYZ2/3 uses full 32-bit Z and preserves FOG.

All existing primitive assembly, winding, affine fog/color/UV/depth,
texture sampling, alpha/depth tests and framebuffer stages consume these
normalized attributes. CPU reset retains attached GS state; GS reset
clears it. A malformed PACKED value or REGLIST pair cannot partially
update FOG, coordinate latches or surfaces. Whole DMA failures restore
pending attributes and parser state before a corrected request retries.

## Mixed-wire original guest

The previous four textured fog panels and two-triangle gradient retain
their exact colors and depths. Their separate FOG + XYZ2 writes are
replaced by A+D XYZF2; a pending triangle then continues through PACKED
XYZF2. A final mixed REGLIST emits a yellow point at (4,60) with
Z=0xffffff through XYZF2, then a cyan point at (60,60) with Z=0xffffffff
through legacy XYZ2. The final FOG latch remains 255.

18 EE instructions; seven DMA tags / 112 quadwords, peak CALL depth two,
empty final stack. Five GIF tags / one EOP; 45 values (35 A+D, five
PACKED XYZF, five REGLIST), 18 vertices, nine primitives, 6402 color/Z
writes, no blends. 64 IMAGE payloads, 256 texels, one upload, 2304 samples.
The complete independent verifier checks all three surfaces, every GS
register, parser/counters and selected CPU/DMA completion state.

| Surface | FNV-1a checksum |
| --- | --- |
| Color | a7413485 |
| Depth | 73776e98 |
| Texture | bef5cd25 |

![Native reference](../assets/gif-xyzf-0.54.0.png)

23 new groups bring GIF to 568. Checks cover all F bytes and unsigned Z
boundaries on all wires, coordinate extremes, every PACKED padding bit,
fractional rejection, suppression, mixed legacy attributes, all primitive
kinds, nearest/bilinear textures, strip/fan continuation, REGLIST pairs,
reset/scissor/alpha/Z and both normal/nested DMA rollback with retries.
Guest step/budgets 1..20 agree, damaged verifiers reject, and the complete
previous separate-FOG guest remains unchanged.

Host: `--gif-xyzf-smoke`, `--gif-xyzf-ppm FILE`, `--gif-xyzf-selftest`.
Vita: startup tests, CIRCLE, TRIANGLE, L, DOWN, LEFT; return
`ux0:data/VITASX2/test-0.54.0.log` and a photo. Physical 0.54.0 validation
is pending. BIOS/game boot, STQ/perspective, other texture formats and
complete GS VRAM remain outside this diagnostic lab.

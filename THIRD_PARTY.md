# Third-party code and attribution

## PCSX2

- Project: https://github.com/PCSX2/pcsx2
- Revision: `8253ca6ca3508347b09bae31112be734214127b6`
- Files: `pcsx2/R5900OpcodeImpl.cpp`, `pcsx2/MMI.cpp`, `pcsx2/FPU.cpp`
- Copyright: 2002–2026 PCSX2 Dev Team.
- License: GPL-3.0-or-later, as stated in the upstream SPDX header.
- Original sources are retained under `third_party/pcsx2/`.
- `ee_integer_ops.inc` is mechanically generated from 49 selected functions;
  `ee_mmi_ops.inc` contains 99 selected functions from `MMI.cpp`, plus
  their required internal helpers. Explicit `Cpu& cpuRegs` parameters and
  helper-call arguments bind the standalone CPU state.
  MADD/MADD1 have one documented arithmetic adaptation: their accumulator is
  `u64` and their signed 32x32 product is converted to `u64` before addition,
  preserving modulo-2^64 result bits without C++ signed-overflow undefined
  behavior. PHMADH's two signed halfword products are added as `u32` values,
  defining the modulo-2^32 sum at INT16_MIN without signed-overflow UB.
  The extractor checks the exact expressions before replacement.
  The decoder permits QFSRV only for SA=0..15; other values stop before
  calling the imported implementation. No hardware masking rule is assumed.
  PMADDW/PMSUBW's undefined signed shift/overflow expressions are explicitly
  bound to modulo-2^64 high intermediates and modulo-2^32 low sums, followed by
  defined signed interpretation/division and word sign extension. The pinned
  correction/division rules are retained; this selected overflow profile has
  not been validated against PS2 hardware. Exact expressions are checked before
  replacement; see `docs/MMI_SUBSET.md`.
  Other imported operation logic is retained.
  A portable leading-sign-bit adapter supplies PLZCW's bit utility.
  `ee_fpu_ops.inc` contains eight selected control/bit-operation functions
  from `FPU.cpp` and their fp_min/fp_max helpers. The extractor binds FCR31
  references to `Cpu::fcr31`; macros bind raw FPR/control bits. No host-float
  arithmetic functions are imported. COP1 comparisons and branches are a
  separate limited implementation informed by the same source/opcode tables;
  comparisons use integer normalization instead of PCSX2's host-float helper.
  CVT.S.W/CVT.W.S are separately written integer implementations informed by
  pinned FPU.cpp, Pcsx2Config.cpp and x86/iFPU.cpp conversion/default-rounding
  behavior. No extra functions are mechanically extracted for conversions.
  Selection, original-file hash and revision are in
  `tools/extract_pcsx2_ops.py`. Other PCSX2 subsystems are not bundled here.
- VITASX2's remaining core and frontend code is GPL-3.0-or-later. The full
  GPLv3 license text is in `LICENSE`.

## Berkeley SoftFloat

- Project: https://github.com/ucb-bar/berkeley-softfloat-3
- Release 3e, revision `07ebd29db0cfb55723a79fbbffe99103ef38e305`.
- Author: John R. Hauser; copyright The Regents of the University of California.
- License: BSD-style three-clause license, retained in
  `third_party/softfloat/COPYING.txt` and included as `licenses/SoftFloat.txt` in the VPK.
- Twenty-six unmodified source/header/license files provide binary32 ADD/SUB/MUL/DIV/SQRT,
  required helpers and the upstream Linux ARM GCC platform header. File mappings
  and original Git blob hashes are in `third_party/softfloat/upstream.json`;
  `tools/verify_softfloat.py` verifies them at every build. CMake builds the
  subset with `INLINE_LEVEL=5`; reciprocal approximation helpers support DIV/SQRT.
  The platform header is shared by native GCC
  and the ARMv7 VitaSDK build. No upstream Makefile or other operations are compiled.
- `src/fpu_math.cpp` supplies the lab's normalization, chop or nearest rounding,
  output flushing/clamping and guest flag policy. Complete PS2 hardware FPU behavior
  is outside this subset; see `docs/FPU_SUBSET.md`.
  MAC and RSQRT use separately rounded primitive stages with explicit lab flag
  policies; SoftFloat fused multiply-add is not compiled or called.

## VitaSDK samples

- Project: https://github.com/vitasdk/samples
- Revision: `fe8fbef570f3280586c0c20157146e3faefb2181`
- Files: `common/debugScreen.c`, `debugScreen.h`, `debugScreen_custom.h`,
  `debugScreenFont.c`, retained unchanged under `third_party/vitasdk/`.
- Repository README declares sample code and build scripts CC0 1.0 Universal:
  https://github.com/vitasdk/samples/blob/fe8fbef570f3280586c0c20157146e3faefb2181/README.md#license
- The font file additionally retains its original PSP SDK BSD-license notice.

## Assets and test programs

LiveArea images are simple original text/shape assets, without Sony logos.
`tools/make_smoke_elf.py` builds seventeen original bare-metal tests, including
exception-handler, packed-arithmetic, accumulator, COP1, conversion, FPU arithmetic,
divide-unit, composed-operation, horizontal-MMI, word-MAC, ROM-vector, CP0-control, INTC-register, interrupt-handler and INTC-lane programs; no Sony SDK, proprietary
BIOS, game images, keys or game assets are included.
`src/rom_tests.cpp` creates an original synthetic 4 MiB ROM with deterministic
data, a callable function and a small BEV/ERET handler. It contains no Sony
firmware. ROM mapping is separately implemented, informed by pinned PCSX2
`Memory.cpp` (same revision above); no additional PCSX2 functions are imported.
`src/boot_tests.cpp` supplies another original synthetic ROM: a reset-state probe,
guest ROM-to-RAM copy loop and ErrorEPC/ERET handoff. Selected PC/Status/FCR31
start values and the Config reset constant follow pinned R5900.cpp/COP0.cpp;
this separately written profile is not a full PS2 reset or a Sony BIOS image.
`tools/make_boot_rom.py` generates a file-backed equivalent, checked on each
build and included as `boot.rom` in the VPK. The image is entirely original;
its expected execution is checked against the same independent CPU verifier.
Config write masking and EI/DI Status gates are separately implemented from
the pinned COP0.cpp rules, with bit positions from R5900.h and encodings from
R5900OpcodeTables.cpp. No additional upstream functions are mechanically
imported, and no IRQ scheduler or cache implementation is included.
The separately written INTC word-register bank follows pinned HwWrite.cpp
(W1C/XOR), HwRead.cpp (reads), Hw.h (addresses), and Hw.cpp (latch setting).
It models no peripheral source routing and imports no additional upstream
functions. Version 0.19.0 adds separately written byte/halfword lane reads and
shifted command writes from the same pinned HwRead.cpp/HwWrite.cpp rules.
It does not use RAM-style read/modify/write for W1C/XOR commands. Merge and
64/128-bit INTC accesses remain unsupported. The separately written
instruction-boundary INTC entry follows pinned R5900.cpp cpuIntsEnabled gates
and cpuException vector/Cause/EPC rules, plus Hw.cpp raw pending behavior. It
does not copy the upstream event scheduler, exact timing or counter HOLD effects.
Its synthetic IRQ ELF and handlers are original code with no Sony firmware.
`tools/make_fpu_vectors.py` creates original arithmetic vectors using exact
rational calculations, independently of the software floating-point backend.
`tools/make_fpu_unit_vectors.py` uses exact quotients and squared-midpoint
search to generate independent DIV/SQRT vectors.
`tools/make_fpu_accumulate_vectors.py` composes those exact reference methods
to generate independent MAC/RSQRT stage vectors.
`tools/make_word_mac_vectors.py` generates exact big-integer references for
the explicit signed-word accumulator profile, with independent modular reduction.

The source and changes in this prototype were prepared with AI assistance.
No contribution or automated issue/PR has been submitted to the PCSX2 project.

## Independent IOP subset in 0.20.0 / 0.21.0 / 0.22.0 / 0.23.0

`src/iop.cpp` and its tests are separately written GPL-3.0-or-later code,
informed by PCSX2 revision `8253ca6ca3508347b09bae31112be734214127b6`:
R3000AOpcodeTables.cpp (register arithmetic, division edges, load/store and
opcode slots), R3000AInterpreter.cpp (branch/link forms), and IopMem.cpp / IopMem.h
(RAM mirroring). No additional upstream functions are mechanically imported.
The lab chooses 2 MiB backing RAM, strict canonical encodings, explicit unknown
memory stops, a RAM-only entry and immediate load visibility. Version 0.21.0
adds selected CP0 transfers and RFE from R3000AOpcodeTables.cpp rules, exception
vectors and the KU/IE stack informed by R3000A.cpp. Checked arithmetic, alignment
exceptions, precise EPC/BD and event snapshots are separately implemented; no
new upstream function is mechanically imported. The lab omits privilege/cache
behavior, IRX/HLE hooks, scheduling and pipeline latencies. Its BREAK completion
marker is a lab convention, not a PS2 handler.
The IOP smoke program is original code compiled into the app; it contains no
Sony firmware, SDK or game data. No new third-party dependency is introduced.

Version 0.22.0 adds a separately implemented immutable 4 MiB IOP ROM copy,
physical/KSEG0/KSEG1 mapping informed by the pinned IopMem.cpp main-ROM table,
and selected PC/Status/PRId reset values from R3000A.cpp. EE/IOP BIOS storage
is not shared yet; no other ROM/device windows or scheduler are imported.
The exact-size file loader is shared with the existing EE loader. The original
`tools/make_iop_boot_rom.py` / `src/iop_rom_tests.cpp` fixture is a ROM-to-RAM
copy and BEV SYSCALL/JR/RFE program, with no Sony BIOS or proprietary data.
No additional upstream function or third-party dependency is introduced.

Version 0.23.0 adds selected 32-bit IOP INTC registers and one raw IRQ line,
informed by the same pinned revision: IopHw.h (addresses),
ps2/Iop/IopHwRead.cpp (I_CTRL read/clear), ps2/Iop/IopHwWrite.cpp (word
AND/assignment rules), IopIrq.cpp (latching), and R3000A.cpp (pending tests,
exception vectors and KU/IE stack). The implementation and synthetic RAM/ROM
handlers are original. Pure AND acknowledgement does not reproduce the upstream
all-ones peripheral compatibility latch. Cause.IP2 and IEc/IM2 gates are selected
explicitly; instruction-boundary delivery does not import the event scheduler
or claim hardware latency. No new upstream function or dependency is imported.

## Shared SIF word subset in 0.24.0

The original SifRegisters implementation uses the same pinned PCSX2 revision:
Hw.h for EE addresses, HwWrite.cpp for selected MSCOM/flag writes, and
IopMem.cpp for the IOP main SIF word view, ignored IOP MSCOM writes, SMCOM
assignment and complementary flag operations. Only four exact words and their
KSEG aliases are selected; broad upstream address mirrors, subword/wide access,
CTRL, DMA/FIFO, SBUS IRQ, BIOS/IRX and HLE/RPC are not imported. EE SMCOM stores
are explicitly unsupported in this lab rather than adopting generic upstream
hardware-array writes. All code, handshake programs and tests are separately
written; no new upstream function or dependency is copied.

## SIF CTRL and IOP SBUS signal in 0.25.0

Selected CTRL word behavior is separately implemented from the same pinned
revision: HwRead.cpp (EE forced read bits), HwWrite.cpp (raw bit 8 and EE bit 18
requesting IOP INTC source 1), and IopMem.cpp (IOP read mask and grouped low-field
writes). EE bit 19 PS1 reset is explicitly unsupported before any partial effect.
A coalescing shared queue hands the notification to IopCpu at its next advancing
step; this does not import PCSX2's scheduler or claim hardware latency. The new
IRQ handler and exchange programs are original, with no Sony BIOS or new
third-party dependency. DMA, FIFO, reverse SBUS IRQ and RPC remain outside scope.


## IOP merge operations in 0.26.0

The separately written IOP byte-merge implementation uses the selected
little-endian lane rules and opcodes from PCSX2 R3000AOpcodeTables.cpp,
psxLWL/psxLWR/psxSWL/psxSWR, at revision
8253ca6ca3508347b09bae31112be734214127b6. No new upstream function is imported
or mechanically extracted. Original tests use an independent byte-routing
oracle. RAM/ROM-only transactions and MMIO rejection are explicit lab limits;
the upstream device bus and hardware load-delay timing are not imported.


## Cooperative lab runner in 0.27.0

CooperativeRunner, its bounded alternating-turn policy, joint guest wait loop
and tests are original lab code. No PCSX2 clock/event scheduler is imported.
The existing selected CPU/SIF behavior and attribution remain unchanged.


## Selected IOP local memory page in 0.28.0

A separately written 4 KiB backing selects only 1f800000..1f800fff and strict
KSEG aliases. The source reference is pinned PCSX2 IopMem.cpp: the default
psxHu8/16/32 read/write branch within t==0x1f80, excluding specialized pages
1/3/8. R3000AInterpreter.cpp fetches through iopMemRead32. No new upstream
functions are imported or extracted. This selection does not imply all 64 KiB
of hardware ports or a complete hardware scratchpad/cache model. Local CPU
reset lifecycle, strict bounds, guest program and tests are separate lab code.


## Static IOP ELF loader in 0.29.0

The IOP loader, strict MIPS-I/O32 profile, original ELF generator and tests are
separate lab code. Header parsing follows the existing standalone EE loader's
layout but validates IOP main-RAM mirrors separately; no PCSX2 ELF/IRX loader
is imported. MIPS flag names/values were checked against the glibc elf.h
header (EF_MIPS_NOREORDER, EF_MIPS_ABI_O32, architecture/machine/ASE fields).
The fixture contains only original MIPS instructions, data and zero BSS.
No Sony SDK, IRX module, BIOS or game content is bundled.


## Selected GIF/GS graphics lab in 0.30.0

A separately written PACKED A+D parser and fixed 64x64 software target use
selected field/address definitions from pinned PCSX2 GS/GSRegs.h, Gif.h and
HwWrite.cpp (quadword GIF FIFO page 0x06). PRIM, RGBAQ, XYZ2, XYOFFSET_1,
SCISSOR_1, TEST_1, FRAME_1 and NOP fields informed the decoder. No upstream
GIF transfer engine, rasterizer, shader, VRAM layout or DMA code is imported.
Strict command rejection, integer half-open rectangles, fixed target/reset
policy, reference image and native Vita blit are original lab implementation.
This profile is not a hardware-accurate GS renderer or game compatibility claim.


## Direct GIF PACKED registers in 0.31.0

Separately written PRIM/RGBA/XYZ2/NOP payload conversion, mixed descriptor
cycling and PRE validation use pinned GS/GSRegs.h wire fields and GSState.cpp
GIFPackedRegHandlerRGBA/XYZ2 plus Transfer handling (nonempty-tag Q=1.0 and
PRE; zero-loop tags do not apply PRE). No upstream function is imported.
STQ, nonzero Z and ADC skip remain outside this strict lab profile. The new
guest packet, reference image and tests are original. The prior Vita photo
was inspected for shape/display confirmation and is not copied into the repo.


## Selected GIF REGLIST in 0.32.0

Separately written raw 64-bit register pairs and descriptor cycling use the
same pinned GSRegs.h fields and GSState.cpp Transfer REGLIST consumption,
final half padding and PACKED-only PRE handling. No upstream function or
new dependency is imported. Per-quadword preflight/rejection, bounded target,
original packet and independent image tests are lab implementation. Supplied
0.31.0 Vita photo was inspected and is not copied into the repository.


## Selected normal GIF DMA in 0.33.0

The optional synchronous GifDma controller, transactional staging, original
SW/LW guest and tests are separately written. Pinned PCSX2 Hw.h/Dmac.h
inform word addresses and STR/MOD/DMAE fields; Dmac.cpp informs low STAT W1C
and the unsupported normal zero-QWC wrap; Gif.cpp informs MADR/QWC progression,
STR clearing and source-2 completion. No upstream DMAC/scheduler/IRQ engine,
renderer or new dependency is imported. Strict 1..1024-QWC synchronous starts
and whole-request rejection are lab policy, not hardware DMA timing/atomicity.
The supplied 0.32.0 device photo/log were inspected, not copied into the repo.


## Selected GIF DMA source chains in 0.34.0

Separately written bounded CNT/REF/REFE/NEXT/END routing uses the same pinned
Dmac.h tag fields and Hw.cpp hwDmacSrcChainWithStack/hwDmacSrcTadrInc rules
for source/TADR progression; Dmac.cpp informs the CHCR TAG latch. No upstream
function, scheduler, CALL/RET stack or new dependency is imported. Physical
RAM-only sources, field rejection, 64-tag/1024-data bounds, synchronous whole-
request staging, original mixed-chain guest and tests are lab implementation.
The supplied 0.33.0 device photo/log were inspected, not copied into the repo.


## Selected DMA CALL/RET in 0.35.0

The separately written two-entry ASR stack follows pinned Hw.cpp
hwDmacSrcChainWithStack CALL/RET transitions: post-data return addresses,
pop/clear, empty RET termination, and retained outstanding stack on END/REFE.
Dmac.h defines ASP and tag fields. No upstream function or dependency is
imported. Transactional overflow rejection, strict ASR/field access, peak-depth
diagnostics, nested guest and tests are original lab code. Supplied 0.34.0
photo/log were inspected and are not copied into the repository.


## Selected flat triangles in 0.36.0

Pinned GS/GSRegs.h defines GS_TRIANGLELIST=3 and the PRIM attribute fields.
The three-vertex cache, signed-integer pixel-center/top-left lab raster rule,
clipped bounds and flat third-vertex color implementation are original; no
upstream rasterizer/renderer/shader function or new dependency is imported.
The nested DMA packet, coordinate-inequality image oracle and triangle tests
are separately written. Integer coverage is a lab policy, not hardware GS
subpixel accuracy. The supplied 0.35.0 photo/log were inspected, not copied
into the repository. The new native PNG comes from the actual host target.


## Selected Gouraud shading in 0.37.0

Pinned GS/GSRegs.h defines triangle PRIM and IIP bit 3 plus RGBAQ fields.
The vertex-color cache, integer barycentric RGBA/floor policy and shader
are separately written; no upstream shader/rasterizer or new dependency is
imported. Closed-form coordinate/color references, nested guest, tests and
native image are original. This deterministic lab policy does not claim
hardware GS interpolation/subpixel accuracy. Supplied 0.36.0 photo/log were
inspected, not copied into the repository.


## Selected triangle strips/fans in 0.38.0

PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6, GS/GSState.cpp
VertexKick triangle strip/fan index selection and GS/GSRegs.h primitive/IIP
fields informed the two-entry vertex-cache extension. No upstream function
or new dependency is imported. Connected-mesh assembly, transaction tests,
original nested-DMA packet and independent linear-color image oracle are
separately written. Existing integer raster policy is retained without a
hardware-accuracy claim. The supplied 0.37.0 photo/log were inspected and
summarized, not copied into the repository.


## Selected draw suppression in 0.39.0

PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:
GS/GSRegs.h GIFPackedXYZ2::ADC/Skip and XYZ3 descriptor/register fields,
GS/GSState.cpp GIFPackedRegHandlerXYZ2/GIFRegHandlerXYZ2 (adc template,
shared vertex latch) and VertexKick skip assembly informed this extension.
No upstream function or dependency is imported. The common vertex helper,
strict zero-Z/integer-XY profile, canonical diagnostic latch, skip counter,
transaction tests, original nested packet and direct image oracle are
separately written. The supplied 0.38.0 log/photo were inspected and
summarized, not copied into the repository. Raster/VRAM/game limits remain.


## Selected integer lines in 0.40.0

PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6,
GS/GSRegs.h primitive/IIP definitions and GS/GSState.cpp VertexKick
line-list/line-strip index and skip advancement informed the assembly
extension. No upstream renderer/rasterizer/shader function or dependency is
imported. The max-axis integer nearest-displacement half-open line policy,
RGBA floor interpolation, half-cell inequality tests, original guest and
coordinate-formula image oracle are separately written lab code. This does
not claim GS diamond-exit/subpixel accuracy. The supplied 0.39.0 log/photo
were inspected and summarized, not copied into the repository.


## Selected ALPHA RGB blending in 0.41.0

PCSX2 revision 8253ca6ca3508347b09bae31112be734214127b6:
GS/GSRegs.h PRIM.ABE, ALPHA and COLCLAMP fields, and
GS/Renderers/SW/GSDrawScanline.cpp AlphaBlend/WriteFrame plus
GSDrawScanlineCodeGenerator.all.cpp informed the selected 32-bit RGB equation,
source-alpha preservation and clamp/wrap ordering. No upstream renderer,
SIMD routine or shader is imported. Scalar signed-floor blend math, strict
selector/field validation, diagnostics, exact-dyadic/identity tests, original
nested guest and independent positive-weight image oracle are separately
written. This does not add full GS pipeline/VRAM accuracy. The supplied
0.40.0 log/photo were inspected and summarized, not copied into the repository.


## Selected source-alpha test in 0.42.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c:
GS/GSRegs.h TEST fields and GS/Renderers/SW/GSDrawScanline.cpp TestAlpha
framebuffer masks informed the selected 32-bit alpha test and AFAIL color
behavior. No upstream renderer/SIMD routine is imported. Scalar comparisons,
strict field validation, relation-table exhaustive tests, original nested
packet and coordinate/alpha-feedback image oracle are separately written.
ZB_ONLY implements only color suppression; there is no depth storage. The
supplied 0.41.0 log/photo were inspected and summarized, not copied into
source or the package. Existing licenses and game/GS limitations remain.


## Selected destination alpha, PABE and FBA in 0.43.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c:
GS/GSRegs.h DATE/DATM/PABE/FBA definitions and A+D addresses plus
GS/Renderers/SW/GSDrawScanline.cpp destination-alpha comparison, AlphaBlend
PABE selection and final FBA/frame-mask ordering informed this extension.
No upstream renderer/SIMD routine is imported. Scalar 32-bit controls,
strict validation, interaction/transaction tests, original nested packet
and independent coordinate/weighted-color image oracle are separately
written. The supplied 0.42.0 log/photo were inspected and summarized, not
copied into source or the VPK. Depth/VRAM/game limitations remain.


## Selected 32-bit depth buffer in 0.44.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c:
GS/GSRegs.h XYZ/TEST/ZBUF fields and ZTST enums,
GS/Renderers/SW/GSRendererSW.cpp ZTE/ZMSK write gates,
GSDrawScanline.cpp unsigned depth comparisons and AFAIL target masks, and
GSSetupPrimCodeGenerator.all.cpp sprite completing-vertex depth informed
the selected PSMZ32 extension. No upstream rasterizer, shader or SIMD
routine is imported. Isolated fixed target storage, scalar controls,
exact integer lab interpolation, work/checksum diagnostics, original nested
guest and coordinate/plane image/depth oracles are separately written.
Shared GS VRAM layout and hardware subpixel accuracy are not implemented.
The supplied 0.43.0 log/photo were inspected and summarized, not copied
into source or the package. Existing licenses and game limits remain.


## Selected IMAGE uploads and nearest DECAL sprites in 0.45.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c:
GS/GSRegs.h IMAGE/UV/TEX0/CLAMP/BITBLT/TRX fields,
GS/GSState.cpp UV handlers, IMAGE dispatch and TRXDIR directions,
and GS/Renderers/SW/GSDrawScanline.cpp DECAL/TCC channel selection informed
the extension. No upstream renderer, memory swizzler or SIMD routine is
imported. Isolated fixed texture storage, bounded upload/cancellation policy,
strict fields, integer pixel-center nearest sampling, state counters,
transaction tests, original nested guest/pattern and independent coordinate
oracles are separately written. Shared GS VRAM and hardware raster accuracy
are not claimed. The supplied 0.44.0 log/photo were inspected and summarized,
not copied into source or the VPK. Existing licenses and game limits remain.


## Texture functions in 0.46.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/Renderers/SW/GSDrawScanline.cpp AlphaTFX/ColorTFX switches informed the
selected MODULATE, HIGHLIGHT and HIGHLIGHT2 extension to DECAL. The scalar
byte equations, saturated arithmetic, guest, patterns and independent
coordinate/table oracles are separately written; no upstream SIMD shader
or rasterizer is imported. All existing licenses remain. The incoming
0.45.0 device log/photo are summarized in validation, not redistributed.


## Texture addressing in 0.47.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c:
GS/GSRegs.h CLAMP fields, GS/Renderers/SW/GSRendererSW.cpp WMS/WMT
setup, and GSDrawScanline.cpp masked repeat/saturation operations informed
the selected addressing extension. The bounded scalar sampler, strict
region validation, bit-table/coordinate oracles, original pattern and
nested guest are separately written. No upstream renderer/SIMD code is
imported. Incoming 0.46.0 attachments are summarized, not redistributed.
Existing licenses remain; no shared/swizzled GS VRAM is added.


## Fractional fixed UV in 0.48.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/GSState.cpp GIFPackedRegHandlerUV/GIFRegHandlerUV retain the full
fourteen-bit fixed UV lanes. That informed the selected 10.4 extension.
The exact scalar pixel-center interpolation, strict padding policy,
phase/bit/coordinate oracles and original nested guest/pattern are
separately written; no upstream rasterizer or SIMD routine is imported.
Incoming 0.47.0 attachments are summarized, not redistributed. Existing
licenses and game limits remain. This adds neither perspective nor filtering.


## Selected bilinear filtering in 0.49.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c:
GS/GSRegs.h TEX1 fields, GS/Renderers/SW/GSRendererSW.cpp fixed-UV
half-texel adjustment, GSDrawScanline.cpp four addressed neighbors and
horizontal/vertical interpolation, and GS/GSVector4i.h lerp16_4 floor
semantics informed this extension. The bounded scalar sampler, strict
equal min/mag policy, unsigned weighted arithmetic, signed-delta/coordinate
oracles and original guest are separately written. No upstream renderer
or SIMD routine is imported. Incoming 0.48.0 attachments are summarized,
not redistributed; existing licenses and game limits remain.


## Selected textured triangles in 0.50.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/Renderers/SW/GSRendererSW.cpp ConvertVertexBuffer FST UV conversion and
FST/IIP selector setup informed the selected affine fixed-UV extension.
Existing documented triangle edge/color/depth and texture equations remain.
The scalar barycentric UV interpolation, UV assembly latches, strict PRIM
profile, original guest and closed-form/independent-topology oracles are
separately written; no upstream renderer or SIMD routine imported.
Incoming 0.49.0 attachments are summarized, not redistributed. Existing
licenses remain; this adds no perspective STQ or shared GS VRAM.


## Selected textured points and lines in 0.51.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/GSRegs.h PRIM TME/FST/IIP/ABE fields and
GS/Renderers/SW/GSRendererSW.cpp ConvertVertexBuffer fixed-UV conversion
informed this extension. Existing documented scalar line coverage and
texture/fragment equations remain. Current-point UV, affine line UV,
strip continuation, strict PRIM profile, original guest, literal DDA
positions and independent surface oracles are separately written. No
upstream renderer or SIMD routine is imported. Incoming 0.50.0 attachments
are summarized, not redistributed. No licenses or texture formats change.


## Selected texture dimensions in 0.52.0

PCSX2 revision c8081bf5d63b1b83b77112632e1113a25b81058c,
GS/Renderers/SW/GSRendererSW.cpp TW/TH setup of repeat masks and clamp
limits and GSDrawScanline.cpp addressed nearest/bilinear neighbors
informed this extension. The bounded scalar addressing, strict size
profile, original guest and independent modulo/signed-delta/closed-form
oracles are separately written. No upstream renderer or SIMD routine
is imported. Logical TW/TH change repeat/clamp sampling, not the existing
64-stride isolated upload slot or region-address bounds. Incoming 0.51.0
attachments are summarized, not redistributed; licenses remain unchanged.


## Selected GS fog in 0.53.0

PCSX2 revision 82cac38b2af19d593dedfd9ddaa63448e7ec493c informed the
FOG/FOGCOL layouts and current-vertex attribute handling in
`pcsx2/GS/GSRegs.h` and `pcsx2/GS/GSState.cpp`. The RGB-only fog stage
and denominator 256 are consistent with `bin/resources/shaders/opengl/tfx_fs.glsl`
and `pcsx2/GS/Renderers/SW/GSDrawScanlineCodeGenerator.all.cpp`.
The bounded scalar implementation, byte-quantized integer lab interpolation,
strict padding validation, original guest and signed-delta/closed-form
reference equations are separately written. No upstream renderer,
shader or SIMD routine is imported. This is not a claim of hardware GS
subpixel/fog-interpolation accuracy. Existing licenses remain unchanged;
incoming 0.52.0 attachments are summarized, not redistributed.


## Selected XYZF vertices in 0.54.0

PCSX2 revision 82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSRegs.h` XYZF/GIFPackedXYZF2 layouts and
`pcsx2/GS/GSState.cpp` GIFRegHandlerXYZF2/GIFPackedRegHandlerXYZF2
informed the normalization of 24-bit Z and eight-bit F, including
suppressed kicks. The scalar strict decoder, common-latch integration,
original mixed-wire guest and reference/equivalence tests are separately
written. No upstream renderer, SIMD code or additional assets are
imported. Existing licenses remain unchanged. This retains integer lab
rasterization rather than claiming full hardware GS precision. Incoming
0.53.0 attachments are summarized rather than redistributed.


## Selected scanline masking in 0.55.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c informed the
SCANMSK register/address in `pcsx2/GS/GSRegs.h`, software renderer state
in `pcsx2/GS/Renderers/SW/GSRendererSW.cpp` and prohibited-line parity
in `bin/resources/shaders/opengl/tfx_fs.glsl`. The selected scalar early
fragment gate, strict0/2/3 profile, original guest and independent
row-parity/closed-form reference are separately written. No upstream
renderer or shader code is imported. Existing licenses are unchanged;
incoming0.54.0 attachments are summarized,not redistributed. Counters
remain lab work counters rather than hardware GS cycle timing.


## Selected primitive attribute control in 0.56.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSRegs.h` PRMODECONT/PRMODE layouts and
`pcsx2/GS/GSState.cpp` constructor,ApplyPRIM,GIFRegHandlerPRMODECONT and
GIFRegHandlerPRMODE informed reset AC=1 and write-source behavior.
In particular,inactive PRMODE writes are ignored and AC changes do not
restore a latent PRIM bank. The scalar strict implementation,diagnostic
history,original guest and independent/equivalence tests are separately
written. No upstream renderer or SIMD code is imported. Existing licenses
are unchanged. Incoming0.55.0 attachments are summarized,not redistributed;
this remains integer lab rasterization rather than full GS precision.


## Selected local texture copy in 0.57.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSRegs.h` BITBLTBUF/TRXPOS layouts and
`pcsx2/GS/GSState.cpp` GIFRegHandlerTRXDIR/Move informed XDIR=2 source/
destination rectangle handling. The scalar bounded copy,strict fixed
slot/format/disjoint-or-identical policy,counters,original guest and
independent reference are separately written. No upstream GS memory
implementation,renderer or SIMD routine is imported. Overlap/directions
and arbitrary shared/swizzled VRAM remain unsupported. Existing licenses
are unchanged;incoming0.56.0 attachments are summarized,not redistributed.


## Selected directed local copies in 0.58.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSRegs.h` TRXPOS DIRX/DIRY and
`pcsx2/GS/GSState.cpp` Move direction normalization informed this change.
The full upstream routine also handles GS buffered page overlap hazards;
those behaviors remain outside this traversal-safe isolated-slot profile.
The bounded scalar traversal, preflight rejection policy, original guest,
immutable source-snapshot corpus and independent before/after scene
reference are separately written. No upstream memory/SIMD code is imported.
Existing licenses are unchanged. Incoming0.57.0 attachments are summarized,
not redistributed. No arbitrary shared/swizzled GS VRAM is introduced.


## Selected PSMCT24/TEXA reads in 0.59.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSRegs.h` TEX0/TEXA layouts and
`pcsx2/GS/GSLocalMemory.h` Expand24To32/ReadTexel24 informed the selected
format and alpha behavior. PSMCT24 shares32-bit word addressing; TA0/AEM
replace stored alpha before filtering. The scalar fetch,strict register
profile,original guest and independent expansion/filter/scene oracles are
separately written. No upstream memory/SIMD routine is imported. TA1 is
retained but unused; packed24-bit transfers,PSMCT16 and arbitrary shared/
swizzled VRAM remain excluded. Existing licenses are unchanged;incoming
0.58.0 attachments are summarized,not redistributed.


## Selected packed PSMCT24 uploads in 0.60.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSRegs.h` BITBLTBUF DPSM and
`pcsx2/GS/GSLocalMemoryMultiISA.cpp` WriteImageX PSMCT24 handling informed
three-byte RGB advancement. `GSLocalMemory.h` WritePixel24 preserves the
stored high byte. The bounded byte-stream parser,partial-texel cursor,
strict preflight/abort policy,original guest and independent per-word
surface references are separately written. No upstream memory/SIMD
routine is imported. Arbitrary/swizzled GS VRAM,other transfer formats,
24-bit local copies and readback remain excluded. Existing licenses are
unchanged;incoming0.59.0 attachments are summarized,not redistributed.


## Selected local PSMCT24 copies in 0.61.0

PCSX2 revision82cac38b2af19d593dedfd9ddaa63448e7ec493c,
`pcsx2/GS/GSState.cpp` Move24-bit copy mask and
`pcsx2/GS/GSLocalMemory.h` WritePixel24 informed RGB-only writes with
preserved destination high bytes. The scalar strict matching-format
extension,original guest and immutable-source/destination-alpha oracles
are separately written. Existing direction normalization/traversal-safe
policy is retained; full GS page-buffer hazards,mixed formats and shared/
swizzled VRAM remain excluded. No upstream memory/SIMD routine is imported.
Existing licenses are unchanged;incoming0.60.0 attachments are summarized,
not redistributed.


## Coherent EE cache hit profile in 0.77.0

The separately written decoder selects DHWBIN/DHIN/DHWOIN operation IDs
from PCSX2 `pcsx2/Cache.cpp`, revision
`d983b2b0665c40acb0455433eb656eebcb9efaf2`. It copies no upstream function
and adds no cache arrays. With no resident or dirty lines, these operations
preserve the existing coherent RAM shared by CPU fetch/data and DMA.
Tag/data/index operations remain unsupported. See `docs/EE_CACHE_HIT.md`.


## Bounded SIF DMA submission in 0.78.0

Separately written GPL-3.0-or-later transport/descriptor code follows the
installed pinned PS2DEV2.0.0 SifDmaTransfer_t layout and attribute definitions.
Play! PS2OS.cpp at `1aba03844b08324ba99224f69cb8de5eb66357bc` informs selected
integer status/return,16-byte source/word destination alignment and rounded
size rules. Its timer-based completion shortcut is not used. PCSX2 Sif1.cpp
at `d983b2b0665c40acb0455433eb656eebcb9efaf2` documents the native
FIFO/DMA6/DMA10 mechanism that is not included. No additional upstream code
is copied. The explicit consumer copies real queued bytes into owned IOP RAM
without fabricating IRQs or an IOP runtime. See `docs/SIF_DMA_SUBMISSION.md`.


## Selected SDK RAM aliases in 0.79.0

The separately written canonical mapper follows UNCACHED_SEG/UCAB_SEG in
installed pinned PS2DEV2.0.0 kernel.h and the documented RAM views in PCSX2
Memory.cpp at `8253ca6ca3508347b09bae31112be734214127b6`. The lab preconfigures
only32 MiB at each SDK view; it does not implement the native TLB setup,
cache effects or accelerated bus. ELF and HLE overlap guards use the same
canonical addresses. No additional upstream function is copied. Exact
original SDK initialization and reply-wait evidence is in `docs/EE_RAM_ALIASES.md`.

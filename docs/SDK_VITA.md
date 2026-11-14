# PS2SDK display milestone (0.90.0)

Historical first-frame milestone. The current complete-process device test
is [0.94.0 SDK lifecycle](SDK_LIFECYCLE_VITA.md).

Physical test accepted on 2026-11-14: the supplied photo and log confirm
SDK LAB PASS, SDK DISPLAY PASS, original text/cursor and VRAM b91cc705.
See [accepted result](../builds/validation-0.90.0.md). No repeat test is
needed for the optional host-only [0.91.0 idle clock](EE_IDLE_CLOCK.md).

The Vita application now starts the bundled, unchanged PS2SDK Hello World.
Its EE instructions build and submit the same GIF/IMAGE packets verified in
0.89.0. A portable display view reads shared VRAM using PMODE, DISPFB and
DISPLAY, then presents the 640x224 source in a 960x336 viewport at (0,112).
This is an untimed single-read-circuit RGB preview, not a complete GS scanout
clock, BIOS boot, native IOP OS or game compatibility claim.

## Shared runtime

`SdkSession` is used by host tests and Vita. It loads KernelEntry HLE,
SharedUpload32, KernelDisplay and the existing decoded empty-ROM FileIO IOP
program. After each EE step it services actual SIF1 queues, resumes the IOP
from its natural PC, observes its produced replies and delivers them through
SIF0 when armed. It waits for the real DMAC callback to return before advancing
the peer to another request. It has no SDK PC checks, instruction-count gates,
hardcoded EE packet addresses, synthetic return values or framebuffer blits.

The peer is ready from the start rather than after the older qualification's
manual checkpoints. Therefore the original sample performs fewer polling
instructions: 113201 rather than 135384, with the same final 4 MiB memory and
framebuffer. Five replies, 94 uploads, 189 GIF DMA transfers and 2083 qwords
complete. The root then genuinely parks in nanosleep/WaitSema. Idle time,
interrupts and wakeups are not fabricated to continue execution.

Runs with budgets 1, 7 and 4096 have identical CPU/GPR/counter state and every
VRAM word. Zero-budget and repeated parked runs are stable. Rejected reloads
preserve the active scene. Destruction releases the selected control/buses;
the caller's EE RAM is reused. The Vita loop runs bounded chunks, yields to
the OS and allows SELECT cancellation.

## Display view and presentation

The presenter selects exactly one PMODE read circuit and requires configured
CRT state. DISPFB provides FBP (8 KiB), FBW (64-pixel stride), PSMCT32/24 and
DBX/DBY. DISPLAY's DW/DH count-minus-one values are divided by MAGH/MAGV+1.
Fractional dimensions, overflowing coordinate windows, zero stride, unknown
formats, dual/disabled circuits, background selection, reserved bits and DPMS
reject before writing output. DX/DY describe timing position, not VRAM offsets.

Single-circuit preview exports RGB; stored alpha and PMODE alpha routing are
not used for host composition. Output pixels have opaque ABGR alpha for Vita.
Nearest scaling uses integer arithmetic. Surface capacity, pitch, dimensions,
viewport and multiplication bounds are all checked before the first write.
Padding, letterbox and adjacent memory are untouched. No VRAM/register state
is changed by presentation. A shared portable implementation is used for the
host 960x544 surface and the actual sceDisplayGetFrameBuf framebuffer.

Primary register fields are pinned in
[PCSX2 GSRegs.h at c83f7bd88f27f10f865942d2fc38cc7695f250c5](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS/GSRegs.h),
blob c8d2b89a7671f3a6f4f071a38e7d299efdb146a9. Vita framebuffer API evidence:
[vita-headers include/psp2/display.h](https://github.com/vitasdk/vita-headers/blob/master/include/psp2/display.h),
blob 7ebc4426894928697a41f635da8ee61568ed94a4. The build still uses the pinned
VitaSDK archive from the workflow. Existing debugScreen framebuffer allocation
and VBlank API calls are reused.

## Bundled program and verification

The pinned ps2dev v2.0.0 archive and Hello World source hashes remain in
`ci/ps2sdk-probe.json`. `build_sdk_sample.py` builds the original source and
Makefile without modifications. Both are included in the VPK along with the
PS2SDK Academic Free License 2.0 text. No BIOS or external ELF is required.

Debug information embeds build paths, so whole ELF hashes can differ between
build directories while executable segments are identical. The configured
artifact must match the qualified entry/type/machine/flags, PT_LOAD metadata
and every loadable byte. The canonical SHA256 is
91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142.
The guest job rebuilds twice in the same directory and requires byte equality;
the full distributed ELF hash is recorded in the package receipt. VPK checks
also require exact bundled ELF equality with this run's guest artifact,
original source hashes, license, ZIP CRC, SFO and the earlier compiled guest.

Host qualification still runs every older explicit profile. The portable
runtime's DISPFB/DISPLAY capture equals the independently reconstructed
0.89.0 MSX-font framebuffer byte for byte. Release/Debug also agree on the
complete 960x544 viewport. The 8 presenter groups test geometry, both circuits,
CT24, clipping/pitch/canaries and atomic rejection. The 19 session checks test
the real SDK, teardown, reload, parking and budget partitions. All 104 CTests
pass in Release and Debug ASan/UBSan; the 182 canonical SDK reports also agree.

## Device test

Install builds/VITASX2-0.90.0.vpk and launch. The new demo starts automatically.
Expected: SDK LAB PASS, the actual guest's white Hello, World! and block cursor
on black, and SDK DISPLAY PASS. The screen remains static in the original
sleep wait. This version intentionally does not advance the parked timer.

The requested photo and ux0:data/VITASX2/test-0.90.0.log have been accepted. R+LEFT repeats
the SDK demo; LEFT shows the earlier compiled 64x64 graphics fixture. SQUARE
still loads ux0:data/VITASX2/test.elf through its old raw path. CROSS remains
optional diagnostics; a full device regression run is not required.

Publication happens only after guest, both host profiles and Vita jobs pass.
The publish job checks cross-profile captures and package checksums, then
commits the real VPK, sources, validation and SDK preview through normal Git
into this version's branch. The physical result was pending at publication and has now been accepted.

# Validation of 0.52.0

Base: codex/gs-textured-lines-0.51.0 at
8e61d887d6040974b14e3560ecf94db84cf23c08.
New branch: codex/gs-texture-sizes-0.52.0.

## Incoming physical Vita result

Supplied test-0.51.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 492/492, DMA 56/56, all 17 EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes. No line starts
FAIL or ERROR. Intentional BREAK stops are successful diagnostic exits.

The point/line scene matches host: 18 instructions, seven DMA tags/414
quadwords, peak=2/final empty stack; eight GIF tags/343 values,151 vertices,
143 primitives,4489 color/Z writes,120 blends. IMAGE=64,texels=256,
uploads=1,samples=392,pending=0. Color 1296f8a9, depth eba5e761,
texture bef5cd25. Photo matches two point grids, six separate lines, the
orthogonal strip and cyan point. Exact checksums come from the log; photo
confirms layout only. Attachments are summarized, not redistributed.

Benchmark times: 242339,242287,241850,242449,242608 us. Median242339 us
(4.126 guest MIPS), min/max241850..242608 (4.122..4.135). Previous
median242189 us: +150 us/+0.06194% elapsed. No material speed change is
demonstrated. This measures EE throughput, not game FPS.

## Implementation and host verification

- TEX0 accepts TW/TH independently in0..6:49 logical power-of-two sizes.
  REPEAT masks and CLAMP limits follow each axis for nearest and all
  independently addressed bilinear neighbors. Existing slot-space region
  min/max or mask/fix remain. TBP=128,TBW=1,PSMCT32 and zero CLUT/reserved
  fields remain strict; TW/TH7..15 reject. No new storage or counters.
- Logical dimensions do not change the64-word upload stride, clear texels
  or alter active upload state. They apply on completing kicks while
  pending UV is retained. Existing geometry,TFX/TCC and fragment stages,
  parser/preflight and whole-request heap DMA transactions are preserved.
- 62/62 CTest pass with ASan/UBSan. Local ASAN_OPTIONS=detect_leaks=0
  handles ptrace/LeakSanitizer limitations; address/undefined checks stay
  active, UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF521/521 (+29 groups). All49 sizes and TFX/TCC; every combination of
  size/address/filter at rawUV edges; all16384 rawUV coordinates per axis
  over seven sizes,repeat/clamp,both filters (917504 samples total); unit
  textures; independent region fields; all seven textured geometry kinds;
  pending line/triangle/sprite UV; reset; slot corner uploads; live IMAGE;
  scissor/XYZ3; alpha/PABE/FBA; TME-off; strict retry; REGLIST preflight;
  late ordinary/nested DMA rollback; complete scene,budgets1..20,damaged
  verifiers and exact preceding point/line scene. Earlier TEX0 reserved
  bit walk excludes newly supported TW/TH; dedicated tests reject every
  exponent7..15 and all non-profile base/stride/format/CLUT bits.
- Original guest:18 instructions,seven DMA tags/150 quadwords,peak2,empty
  final stack;five GIF tags/one EOP,82 values (79 A+D/3 REGLIST),64 IMAGE
  payloads,256 texels,one upload,1920 samples,19 vertices,10 primitives,
  6017 color/Z writes,no blends,pending0. Four logical-size columns:
  1x1,2x4,4x2,16x8; nearest repeat above,bilinear clamp below,cyan point.
  Draw-tag split keeps the last sprite's first UV pending. Independent
  closed-form sprite coordinates/modulo/clamped-channel/checker formulas
  compare all12288 surface words plus exact CPU/DMA/GIF state.
  Color5fb4d89d,depth2b15e9a1,texture bef5cd25. Native PNG inspected.

## Vita build and package

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Final host/Vita compiler output has no warnings. Existing SCE link-gap
fix retained. Original ELF LOAD gap=35828 bytes; converted VELF gap=
V35828 bytes, no overlap. Actual ELF→VELF→SELF→VPK conversion passes.
Local -fstack-usage maximum static frame=57696 bytes; previous
release57696 bytes. This is not a full call-chain bound or physical
validation. Heap-staged DMA copies and texture/depth/color storage remain.

VPK CRC passes,APP_VER=05.20,TITLE_ID=HNKVITA02. Packaged licenses match
source exactly. All20 original ELF/ROM fixtures match host,Vita and the
preceding VPK byte for byte. Available prior VPK SHA256 entries verify;
complete previous repository tree retained on publication. No Sony
firmware,games or user attachments included.

Package: VITASX2-0.52.0.vpk, 843999 bytes.
SHA256: 896dfd07beb40e98c6dafbf09ff52de16ba6e20692f5733616cb2a5e9bd503c2.
Source,VPK,full host logs and native PNG accompany this version.

## Physical 0.52.0 execution pending

Install over the preceding VPK. Expect EE370,IOP168,SIF64,GIF521,DMA56 all
PASS. Run CIRCLE,TRIANGLE,L,DOWN,LEFT. Expect GIF SIZE SMOKE PASS;
eight panels in four logical-size columns,nearest/repeat above,bilinear/
clamp below,cyan point. Color5fb4d89d,depth2b15e9a1,texture bef5cd25;
6017 color/Z writes,1920 samples,no blends,pending0. Return
ux0:data/VITASX2/test-0.52.0.log and a photo. No arbitrary TBP/TBW,
other texture formats,STQ/perspective,fractional XY,CLUT,mipmap/LOD,
shared/swizzled VRAM,full hardware GS precision,JIT,BIOS or PS2 game boot.

# Validation of 0.51.0

Base: codex/gs-textured-triangles-0.50.0 at
50e23c2fe4c2f24e8bfcf85724906812c4f36504.
New branch: codex/gs-textured-lines-0.51.0.

## Incoming physical Vita result

Supplied test-0.50.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 460/460, DMA 56/56, all 17 EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes. No line starts
FAIL or ERROR. Intentional BREAK stops are successful diagnostic exits.

The triangle scene matches host: 18 instructions, seven DMA tags/157
quadwords, peak=2/final empty stack; five GIF tags/89 values,25 vertices,
12 primitives,6017 color/Z writes,480 blends. IMAGE=64,texels=256,
uploads=1,samples=1920,pending=0. Color f9839720, depth 841c6821,
texture bef5cd25. Photo matches the four textured regions and cyan point.
Exact checksums come from the log; photo confirms layout only. Attachments
are summarized, not redistributed.

Benchmark times: 242100,242189,242328,242281,242080 us. Median242189 us
(4.129 guest MIPS), min/max242080..242328 (4.127..4.131). Previous
median241958 us: +231 us/+0.09547% elapsed. No material speed change is
demonstrated. This measures EE throughput, not game FPS.

## Implementation and host verification

- Selected FST/TME points, line lists and line strips, optional ABE and
  line IIP. Points sample current UV. Lines interpolate raw unsigned10.4
  UV with 64-bit weighted sums, before existing texture/fragment stages.
  Original half-open integer DDA coverage and affine RGBA/Z stay intact.
  Strip UV advances after suppressed, zero-length and off-target segments.
  Reuse existing latches; no new storage/surfaces or texture formats.
- 61/61 CTest cases pass with ASan/UBSan. Local ASAN_OPTIONS=detect_leaks=0
  handles ptrace/LeakSanitizer limitations; address/undefined checks stay
  active, UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF492/492 (+32 groups). All PRIM flags/wires; points at every address/
  filter combination and rawUV boundary; sixteen line directions against
  literal DDA positions; full TFX/TCC/filter/IIP; all endpoint fractional
  pairs on U and V with integral0/63/1022,lengths1/3/7/63,independent XY/UV
  reversals (227328 samples per axis); strip/list equivalence;
  ADC/zero-length/off-target advancement; scissor/XYOFFSET; rejected UV/
  state retry; reset; alpha/AFAIL/PABE/FBA/Z/DATE; Q; live IMAGE;
  TME-off bypass; REGLIST preflight, late ordinary/nested DMA rollback;
  budgets1..20, damaged verifiers and exact previous triangle guest.
  Earlier unsupported point/line PRIM fixtures now use still-unsupported
  IIP point or STQ point/line values. Older counts and scenes stay exact.
- Original guest and full independent point/orthogonal-strip oracle:
  18 instructions, seven DMA tags/414 quadwords,peak2,empty final stack;
  eight GIF tags/one EOP,343 values (340 A+D/3 REGLIST),64 IMAGE payloads,
  256 texels,one upload,392 samples,151 vertices,143 primitives,4489
  color/Z writes,120 blends,pending0. Nearest/bilinear point grids, six
  affine lines and a bilinear blended IIP strip plus cyan point. Compare
  all12288 surface words, exact parser/register/counter and CPU/DMA state.
  Color1296f8a9,depth eba5e761,texture bef5cd25. Native PNG inspected.

## Vita build and package

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Final host/Vita compiler output has no warnings. Existing SCE link-gap
fix retained. Original ELF LOAD gap=8636 bytes; converted VELF gap=
V8636 bytes, no overlap. Actual ELF→VELF→SELF→VPK conversion passes.
Local -fstack-usage maximum static frame=57696 bytes, unchanged
from0.50.0; this is not a full call-chain bound or physical validation.
Heap-staged DMA copies and texture/depth/color storage are unchanged.

VPK CRC passes,APP_VER=05.10,TITLE_ID=HNKVITA02. Packaged licenses match
source exactly. All20 original ELF/ROM fixtures match host,Vita and the
preceding VPK byte for byte. Available prior VPK SHA256 entries verify;
complete previous repository tree retained on publication. No Sony
firmware,games or user attachments included.

Package: VITASX2-0.51.0.vpk, 819336 bytes.
SHA256: e26c5a601d713d02e7f2b935cf9dcf9daee6ee11d306f2b00808225027b35bda.
Source,VPK,full host logs and native PNG accompany this version.

## Physical 0.51.0 execution pending

Install over the preceding VPK. Expect EE370,IOP168,SIF64,GIF492,DMA56 all
PASS. Run CIRCLE,TRIANGLE,L,DOWN,LEFT. Expect GIF TEXLINE SMOKE PASS;
nearest/bilinear point grids above,six lines below left,IIP blended strip
below right,cyan point. Color1296f8a9,depth eba5e761,texture bef5cd25;
4489 color/Z writes,392 logical samples,120 blends,pending0. Return
ux0:data/VITASX2/test-0.51.0.log and a photo. No STQ/perspective,
fractional XY,CLUT,mipmap/LOD,shared/swizzled VRAM,full hardware GS line
precision,JIT,BIOS or PS2 game boot.

Physical 0.51.0 subsequently passed; see [0.52.0 validation](validation-0.52.0.md).

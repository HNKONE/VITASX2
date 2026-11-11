# Validation of 0.50.0

Base: codex/gs-bilinear-0.49.0 at
de0d42d1cd5e9fe0a7ec60c9576fc8704511971f.
New branch: codex/gs-textured-triangles-0.50.0.

## Incoming physical Vita result

Supplied test-0.49.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 429/429, DMA 56/56, all 17 EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes. No line starts
FAIL or ERROR. Intentional BREAK stops are successful diagnostic exits.

The filter scene matches host: 18 instructions, seven DMA tags/147
quadwords, peak=2/final empty stack; four GIF tags/80 values, 19 vertices,
10 primitives, 6017 color/Z writes, no blends. IMAGE=64, texels=256,
uploads=1, samples=1920, pending=0. Color 5dad651d, depth b64de9a1,
texture bef5cd25. Photo confirms nearest above/bilinear below, four phase
columns and cyan point. Exact checksums come from the log; photo confirms
scene/layout only. Attachments are summarized, not redistributed.

Benchmark times: 241958, 241840, 242213, 241976, 241897 us. Median
241958 us (4.133 guest MIPS), min/max 241840..242213 (4.129..4.135).
Previous median 242292 us: -334 us/about -0.1379% elapsed. No material
speed change is demonstrated. This is EE throughput, not game FPS.

## Implementation and host verification

- Add selected FST/TME triangle lists/strips/fans with optional IIP/ABE.
  Cache both pending UV pairs, normalize winding with UV/color/Z still
  attached to XY, interpolate raw 10.4 UV using nonnegative barycentric
  weights and unsigned 64-bit arithmetic. Strip/fan continuation carries
  the proper edge/hub/rim UV even after ADC/zero-area completion. Existing
  coverage/scissor, nearest/bilinear/address/TFX and all fragment stages
  remain. Two new 32-bit latches; no new surfaces or VRAM model.
- 60/60 CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 addresses ptrace/LeakSanitizer limitations;
  address/undefined checks stay active,
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF 460/460 (+31 groups). PRIM flag/wire matrix; closed-form triangle
  UV/Z coverage; all six vertex orders for nearest/bilinear/flat/IIP;
  full TFX/TCC/filter/IIP matrix; Q independence; exact shared edges;
  strip/fan equivalence to independent triangle lists; ADC/degenerate
  continuation; negative-offset/scissor mapping; full UV/address modes;
  state/rejected retry; alpha/AFAIL/PABE/FBA/Z/DATE/FRAME; live IMAGE;
  reset; REGLIST/DMA rollback/retry; complete scene, budgets 1..20 and
  damaged verifiers. Every preceding sprite/UV/filter target/hash/count
  and CPU/IOP/SIF/DMA regression remains exact. An earlier unsupported
  triangle PRIM fixture now uses still-unsupported textured line 112.
- Original guest: 18 instructions, seven DMA tags/157 quadwords, peak=2,
  final ASP=ASR0=ASR1=0. GIF five tags/one EOP, 89 values (86 A+D/three
  REGLIST), 64 IMAGE payloads/256 texels/one upload, 1920 samples,
  25 vertices/12 primitives, 6017 color/Z writes, 480 blends. Four quads:
  nearest triangle list, bilinear IIP MODULATE list, mirrored strip and
  blended fan, plus cyan point. The 32/34 draw tag split retains a pending
  textured vertex. Independent rectangle/plane/checker formulas compare
  all 12288 surface words, without renderer assembly/edge helpers.
  Color f9839720, depth 841c6821, texture bef5cd25. Native PNG inspected.

## Vita build and package

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Final host/Vita compiler output has no warnings. Prior SCE link-gap fix
retained; original ELF LOAD gap=117084 bytes, converted VELF gap=
115556 bytes, no overlap. Actual ELF→VELF→SELF→VPK conversion passes.
Local -fstack-usage maximum static frame is 57696 bytes, versus
57688 in the previous release; not a full call-chain bound or substitute
for physical testing. Two raw UV words extend GS state; staged DMA
copies still live on heap, and no texture/depth/color storage increases.

VPK CRC passes, APP_VER=05.00, TITLE_ID=HNKVITA02. Packaged licenses
match source exactly. All 20 original ELF/ROM fixtures match host, Vita
and the preceding VPK byte for byte. Available prior VPK SHA256 entries
verify; complete previous repository tree retained on publication.
No Sony firmware, games or user attachments included.

Package: VITASX2-0.50.0.vpk, 791869 bytes.
SHA256: 8c32e69e6667e938d30d7d20eb6e0a4f4316a7ea31bf3274167b31ce912f4f85.
Source, VPK, full host logs and native PNG accompany this version.

## Physical 0.50.0 execution pending

Install over the preceding VPK. Expect EE 370, IOP 168, SIF 64, GIF 460,
DMA 56 all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT. Expect
GIF TEXTRI SMOKE PASS; four textured regions (triangle list, IIP/bilinear,
mirrored strip, blended fan) and cyan point. Color f9839720, depth
841c6821, texture bef5cd25; 6017 color/Z writes, 1920 logical samples,
480 blends, pending=0. Return ux0:data/VITASX2/test-0.50.0.log and photo.
This remains affine fixed-UV rendering: no STQ/perspective, fractional XY,
textured points/lines, CLUT, mipmap/LOD, shared/swizzled VRAM, full GS
precision, JIT, BIOS or PS2 game boot.

Physical 0.50.0 subsequently passed; see [0.51.0 validation](validation-0.51.0.md).

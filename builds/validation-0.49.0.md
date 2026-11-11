# Validation of 0.49.0

Base: codex/gs-fractional-uv-0.48.0 at
4b931167a92670d70a978609d5a36680a353bd68.
New branch: codex/gs-bilinear-0.49.0.

## Incoming physical Vita result

Supplied test-0.48.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 402/402, DMA 56/56, all 17 EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes. No line starts
FAIL or ERROR. Intentional BREAK stops are successful diagnostic exits.

The fractional scene matches host: 18 instructions; seven DMA tags/139
quadwords, peak=2/final empty stack; four GIF tags/72 values, 19 vertices,
10 primitives, 6017 color/Z writes, no blends. IMAGE=64, texels=256,
uploads=1, samples=1920, pending=0. Color 94ecc515, depth b64de9a1,
texture bef5cd25. Photo confirms four phase columns, forward/reversed
rows and cyan point. Exact hashes come from the log; the photo confirms
scene/layout only. Attachments are summarized, not redistributed.

Benchmark times: 242210, 242292, 242382, 242298, 242198 us. Median
242292 us (4.127 guest MIPS), min/max 242198..242382 (4.126..4.129).
Previous median 242325 us: -33 us/about -0.0136% elapsed. No material
speed change is demonstrated. This is EE throughput, not game FPS.

## Implementation and host verification

- TEX1_1 accepts only 0 (nearest) or 60 hexadecimal (equal base-level
  min/mag linear). Interpolate to 10.4, subtract half a texel, select
  four independently addressed neighbors; floor horizontal row results
  then vertical result for every RGBA byte with four-bit weights.
  Handle -1/upper neighbors through all existing address modes. Filter
  before TFX/alpha/depth/blend/masks; no new per-instance storage or
  counters. Logical texture_samples remains one per textured fragment.
- 59/59 CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 addresses ptrace/LeakSanitizer limitations;
  address/undefined checks stay enabled,
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF 429/429 (+27 groups). Every 65536 byte pair and all 16 weights
  independently on each axis, in every RGBA lane (2097152 samples);
  asymmetric 2D weight pairs, literal centers/means and staged-rounding
  counterexample. All 16 address combinations at negative half-texel and
  upper edges, clipping/reversal, state/reset, unsupported profile retry,
  nonlinear TFX/TCC ordering, filtered alpha/PABE/FBA/ZB_ONLY, TME/ADC,
  live uploads, REGLIST/DMA rollback/retry, complete targets, budgets and
  damaged verifiers pass. Earlier nearest frames, full targets, hashes,
  exact counts and all CPU/IOP/SIF/DMA regressions remain unchanged.
- Original guest: 18 instructions, seven DMA tags/147 quadwords, peak=2,
  final ASP=ASR0=ASR1=0. Four GIF tags/one EOP, 80 values (77 A+D/three
  REGLIST), 64 IMAGE payloads/256 texels/one upload, 1920 logical samples
  (960 nearest/960 linear), 19 vertices/10 primitives, 6017 color/Z writes,
  zero blends. Four quarter-texel phase columns compare nearest above
  and bilinear below, cyan point. Independent specialized coordinate
  formulas and checker row weights compare all 12288 surface words.
  Color 5dad651d, depth b64de9a1, texture bef5cd25. Native PNG inspected.
  Texture and Z retain prior hashes because their data/layout are unchanged.

## Vita build and package

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Host/Vita compiler output has no warnings. Prior SCE link-gap fix retained;
original ELF LOAD gap=32124 bytes, converted VELF gap=30596 bytes,
no overlap. Actual ELF→VELF→SELF→VPK conversion passes. Local
-fstack-usage maximum static frame remains 57688 bytes (depth
diagnostics), not a full call-chain bound or substitute for physical testing.
No new GS instance storage; staged DMA copies remain on heap.

VPK CRC passes, APP_VER=04.90, TITLE_ID=HNKVITA02. Packaged licenses
match source exactly. All 20 original ELF/ROM fixtures match host, Vita
and the preceding VPK byte for byte. Available prior package SHA256
entries verify; complete old tree retained on publication. No Sony
firmware, games or user attachments included.

Package: VITASX2-0.49.0.vpk, 765854 bytes.
SHA256: 13456e2304c2d877e9260952e866951c6e93b86cee1cedb62ea8671e9f107fa2.
Source, VPK, complete host logs and native PNG accompany this version.

## Physical 0.49.0 execution pending

Install over the preceding VPK. Expect EE 370, IOP 168, SIF 64, GIF 429,
DMA 56 all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT. Expect
GIF FILTER SMOKE PASS, four phase columns: nearest above/bilinear below,
cyan point. Color 5dad651d, depth b64de9a1, texture bef5cd25; 6017 color/Z
writes, 1920 logical samples, no blends, pending=0. Return
ux0:data/VITASX2/test-0.49.0.log and photo. This is a bounded software
GS lab: no fractional XY, STQ/perspective, textured triangles, mipmap/LOD,
CLUT, shared/swizzled VRAM, full GS precision, JIT, BIOS or PS2 game boot.

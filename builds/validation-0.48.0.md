# Validation of 0.48.0

Base: codex/gs-texture-addressing-0.47.0 at
e47664b1359320a2ba4afe1a3fac814ea1d87928.
New branch: codex/gs-fractional-uv-0.48.0.

## Incoming physical Vita result

The supplied test-0.47.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 376/376, DMA 56/56, all 17 EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes. No line starts
FAIL or ERROR. Intentional BREAK stops are successful diagnostic exits.

Physical addressing scene matches host: 18 instructions, seven DMA
tags/602 quadwords, peak=2/final empty stack; 11 GIF tags/80 values,
19 vertices/10 primitives, 6017 color/Z writes, zero blends. IMAGE=512,
texels=2048, uploads=1, samples=1920, pending=0. Color 01a6b925, depth
b64de9a1, texture 4599b0c5. Photo confirms the expected four U-mode
columns/two V-mode rows and cyan point. Exact hashes are from the log;
the photo confirms scene/layout. User attachments are summarized, not
redistributed in source or the package.

Benchmark times: 242227, 242142, 242325, 242327, 242340 us. Median
242325 us (4.127 guest MIPS), min/max 242142..242340 (4.126..4.130).
Previous median 242279 us: +46 us/about +0.0190% elapsed. No material
speed change is demonstrated. This is EE throughput, not game FPS.

## Implementation and host verification

- Accept all fourteen UV bits per lane through A+D/PACKED/REGLIST,
  including the low four fractional bits. Cache raw 10.4 endpoints and
  interpolate at original integer-XY pixel centers before the final
  /16 nearest floor. Defined signed 64-bit arithmetic handles reversals.
  Keep reserved/padding fields, integer XY and nearest-only TEX1 strict.
  No new device storage/counters. Existing address/TFX/alpha/depth/blend
  pipeline and heap-staged DMA transactions remain.
- 58/58 CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 addresses the ptrace/LeakSanitizer limit;
  address/undefined checks remain enabled,
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF 402/402 (+26 groups). Full 14-bit raw/PACKED/REGLIST wire corpora;
  all 16384 constant coordinates under REPEAT/CLAMP; all 16x16 endpoint
  phases across widths 1,3,7,64, three integral ranges, reversed XY/UV
  independently per axis (460800 samples). Literal boundary outputs,
  mixed regions, clipping/offset, strict non-UV controls, alpha/TFX/Z,
  TME/ADC/degenerate/off-target, live IMAGE, reset, REGLIST/DMA retry,
  complete targets, budgets and damaged verifiers pass. Earlier fraction
  rejection fixtures now reject only reserved bits; all previous integer
  scenes, surfaces, hashes and exact work counters pass unchanged.
- New original guest: 18 instructions, seven DMA tags/139 quadwords,
  peak=2/final ASP=ASR0=ASR1=0. Four GIF tags/one EOP, 72 values (69 A+D,
  three REGLIST), 64 IMAGE payloads/256 texels/one upload, 1920 samples,
  19 vertices/10 primitives, 6017 color/Z writes, zero blends. Four
  fractional quarter-texel phases, forward UV above and reversed below,
  cyan point. Independent specialized coordinate/layer formulas compare
  every one of 12288 color/depth/texture words. Color 94ecc515, depth
  b64de9a1, texture bef5cd25. Native host PNG inspected. Depth matches
  the prior release because geometry/Z values keep the same layout.

## Vita build and package

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Host/Vita compiler output has no warnings. Prior SCE link-gap fragment
retained; original ELF LOAD gap=133856 bytes, converted VELF gap=
132328 bytes, no overlap. Actual ELF→VELF→SELF→VPK conversion passes.
Local -fstack-usage largest static frame remains 57688 bytes (depth
diagnostics), not a full call-chain bound or substitute for physical testing.

CRC passes, APP_VER=04.80, TITLE_ID=HNKVITA02; licenses in VPK match
source exactly. All 20 original ELF/ROM fixtures match host, Vita and the
preceding VPK byte for byte. Available prior package SHA256 entries verify;
complete previous repository tree is retained when publishing. No Sony
firmware, games or user attachments are included.

Package: VITASX2-0.48.0.vpk, 744927 bytes.
SHA256: 63fd920216535dda18ae1e2b60d95d436c8f9242261d71fadb612c5d47a333ce.
Source, VPK, full host logs and native PNG accompany this version.

## Physical 0.48.0 execution pending

Install over the preceding VPK. Expect EE 370, IOP 168, SIF 64, GIF 402,
DMA 56 all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT. LEFT should show
eight textured rectangles: four fractional phase columns, forward UV
on top, reversed below, cyan point. GIF UV SMOKE PASS; color 94ecc515,
depth b64de9a1, texture bef5cd25; 6017 color/Z writes, 1920 samples, zero
blends, pending=0. Return ux0:data/VITASX2/test-0.48.0.log and photo.
No fractional XY, bilinear/mipmap, perspective/STQ, textured triangles,
shared/swizzled VRAM, palettes, full GS precision, JIT, BIOS or PS2 game
boot is added. This remains a bounded software lab.

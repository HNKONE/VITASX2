# Validation of 0.46.0

Base: codex/gs-textured-sprites-0.45.0 at
79fa176e12dce7be4eea71666750a9d4f358c10f.
New branch: codex/gs-texture-functions-0.46.0.

## Incoming physical Vita result

The supplied test-0.45.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 325/325 and DMA 56/56. All 17 bundled EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes pass. No line
begins FAIL or ERROR. Deliberate BREAK stops are successful diagnostic exits.

The texture scene matches host: 18 instructions; seven DMA tags/117
quadwords, peak=2/final ASP/ASR0/ASR1=0; six GIF tags/47 values, nine
vertices/five primitives, 6945 color/depth writes, 1120 blends. IMAGE=65,
texels=257, uploads=2, samples=2848, pending=0. Color 081c382d, depth
d4e5dba1, texture 8e71bc68. Photo layout agrees with the two overlapping
checker/gradient sprites, cyan clamp strip and point. Exact checksums
come from the log; the photo confirms scene/layout only. Attachments
are summarized, not redistributed in source or the VPK.

Benchmark times: 241897, 242235, 242297, 242271, 242366 us. Median 242271
us (4.128 guest MIPS), min/max 241897..242366 (4.126..4.134). Preceding
median 242001 us: +270 us/about +0.1116% elapsed. No material speed change
is demonstrated; this measures EE instructions, not game FPS/compatibility.

## Implementation and host verification

- TEX0_1 accepts all four TFX and both TCC settings in the existing fixed
  64x64 slot. Add scalar MODULATE/HIGHLIGHT/HIGHLIGHT2 to DECAL. Products
  floor at /128; texture arithmetic saturates regardless of COLCLAMP;
  highlight RGB adds vertex alpha. Computed alpha reaches ATST/AFAIL,
  PABE/ABE before FBA. TME-off bypasses TFX. No new GS storage/counters.
- 56/56 CTest cases pass with ASan/UBSan. Local ASAN_OPTIONS=detect_leaks=0
  addresses the ptrace/LeakSanitizer limitation; address/undefined checks
  stay enabled, UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF 349/349 (+24 groups). Exhaust all 65536 byte pairs in each RGBA lane
  for each TFX/both TCC settings (524288 samples), literal asymmetric
  vectors, saturation/unity/floor, pending UV/current color, TME bypass,
  every ATST, AFAIL, DATE/Z/PABE/FBA/blend/masks, live IMAGE, REGLIST
  preflight, late nested rollback/retry, step/budgets 1..20, zero/stopped
  work and damaged verifiers. Previous DECAL smoke retains all counts
  and three complete surfaces. EE=370, IOP=168, SIF=64, DMA=56 unchanged.
- New original guest: 18 instructions, seven DMA tags/99 quadwords, peak=2,
  final empty stack. Four GIF tags/one EOP, 80 values (77 A+D/3 REGLIST),
  16 IMAGE payloads/64 texels/one upload, 1920 samples/blends, 19 vertices,
  10 primitives, 6017 color/Z writes. Four TFX columns, top TCC=1/bottom
  TCC=0, source-over on dark background, cyan point. Independent specialized
  coordinate/layer formulas check all 12288 color/depth/texture words.
  Color 524679cd, depth 3f0e46a1, texture cbb763c5. Native host PNG inspected.

## Vita build and package checks

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Compiler emitted no warnings. Initial conversion exposed the SDK metadata
space constraint: gap after read-only LOAD was 84 bytes, metadata needed
1528 bytes. Add a linker INSERT fragment before .init_array to reserve an
extra page without extending LOAD 0. Original ELF now has a 4180-byte gap;
converted VELF has 2652 bytes remaining. Both LOAD layouts and actual
ELF→VELF→SELF→VPK conversion pass. CI uses the same committed link fragment.

Local -fstack-usage reporting: largest static function frame remains 57688
bytes (depth diagnostics). This is not a complete call-chain bound or a
substitute for physical testing. No per-instance storage increase.

ZIP CRC passes; APP_VER=04.60, TITLE_ID=HNKVITA02. Packaged license files
match source exactly. All 20 original ELF/ROM fixtures match host, Vita
and the preceding 0.45.0 package byte for byte. Previous locally available
VPK SHA256 entries verify; complete old tree is retained on publication.
No Sony firmware, games or user attachments are included.

Package: VITASX2-0.46.0.vpk, 710470 bytes.
SHA256: cb68754240fcb76ffc7c5053bc636cd217a5f137259e037b6da0934aa3ad3fc6.
Source, VPK, full host GIF/CTest logs and native host PNG accompany release.

## Physical 0.46.0 execution pending

Install over the previous VPK. Expect EE 370, IOP 168, SIF 64, GIF 349,
DMA 56 all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT. LEFT must give
GIF TFX SMOKE PASS; four TFX columns in two rows and a cyan point,
color 524679cd, depth 3f0e46a1, texture cbb763c5, 6017 color/Z writes,
1920 samples/blends, pending=0. Return ux0:data/VITASX2/test-0.46.0.log
and a photo. This remains a bounded software GS lab without shared/swizzled
VRAM, textured triangles, perspective, palettes or PS2 game boot.

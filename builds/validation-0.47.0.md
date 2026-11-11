# Validation of 0.47.0

Base: codex/gs-texture-functions-0.46.0 at
b88d804fb91cb24a7066d5cc6d339830f761ff4d.
New branch: codex/gs-texture-addressing-0.47.0.

## Incoming physical Vita result

The supplied test-0.46.0.log passes EE 370/370, IOP 168/168, SIF 64/64,
GIF 349/349, DMA 56/56, all 17 bundled EE ELFs, EE boot ROM, IOP
ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner probes. No line begins
FAIL or ERROR. Intentional BREAK stops are successful diagnostic exits.

The physical texture-function scene matches the complete host oracle:
18 instructions, seven DMA tags/99 quadwords, peak=2/final empty stack;
four GIF tags/80 values, 19 vertices/10 primitives, 6017 color/Z writes,
1920 blends. IMAGE=16, texels=64, uploads=1, samples=1920, pending=0.
Color 524679cd, depth 3f0e46a1, texture cbb763c5. Photo shows the expected
four TFX columns in two rows plus cyan point. Exact hashes are taken from
the log; the photo confirms scene/layout. Attachments are summarized,
not redistributed in source or the VPK.

Benchmark times: 242181, 242155, 242279, 242363, 242331 us. Median 242279
us (4.127 guest MIPS), min/max 242155..242363 (4.126..4.130). Previous
median 242271 us; +8 us/about +0.0033% elapsed. No material speed change
is demonstrated. This is EE instruction throughput, not game FPS.

## Implementation and verification

- CLAMP_1 selects independent U/V REPEAT, CLAMP, REGION_CLAMP and
  REGION_REPEAT. Mask/fix is bitwise AND/OR; active region fields are
  bounded to the isolated 64x64 slot, clamp intervals ordered. Ignored
  fields retain ten bits. Reserved/out-of-slot/invalid activation writes
  reject atomically. Sampling follows original affine UV and precedes
  TFX/alpha/depth/blend; no new per-instance storage or work counters.
- 57/57 CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 addresses the ptrace/LeakSanitizer limitation;
  address/undefined checks remain active,
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI unchanged.
- GIF 376/376 (+27 groups). Every UV 0..1023 in 16 mixed U/V modes; all
  4096 mask/fix pairs and 64 residues per axis (524288 samples); all 2080
  ordered intervals and 64 inputs per axis (266240 samples). Independent
  bit/remainder/bound oracles, literal overlap, strict/latent fields,
  descriptor restrictions, state/reset, reversed clipping, alpha/TFX,
  live upload visibility, REGLIST/DMA retry, complete targets, nested
  rollback, budgets and damaged verifiers pass. The final rebuild also
  repeats the full GIF suite after a whitespace-only warning cleanup.
  Earlier TFX/DECAL/depth probes and all CPU/IOP/SIF/DMA tests pass.
- Original guest: 18 instructions, seven nested DMA tags/602 quadwords,
  peak=2, final ASP/ASR0/ASR1=0. GIF 11 tags/one EOP, 80 values (77 A+D,
  three REGLIST), 512 IMAGE payloads/2048 texels/one upload, 1920 samples,
  19 vertices/10 primitives, 6017 color/Z writes, zero blends. Four U-mode
  columns, V CLAMP above and V REGION_REPEAT below, cyan point. Independent
  specialized coordinate/layer formulas verify all 12288 surface words.
  Color 01a6b925, depth b64de9a1, texture 4599b0c5. Native PNG inspected.

## Vita build and package

Pinned VitaSDK sdk-snapshot-20261015.850.1 Release. SDK archive SHA256:
801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
Final host/Vita builds emit no compiler warnings. The prior committed
SCE link-gap fragment is retained; original ELF LOAD gap=33672 bytes,
converted VELF gap=32144 bytes, with no overlap. Actual
ELF→VELF→SELF→VPK conversion succeeds. Local -fstack-usage maximum static
frame remains 57688 bytes (depth diagnostics); not a full call-chain
bound or a replacement for physical testing. No new GS instance storage.

VPK CRC passes, APP_VER=04.70, TITLE_ID=HNKVITA02. Packaged attribution
matches source exactly. All 20 original ELF/ROM fixtures match host, Vita
and the preceding VPK byte for byte. Available prior VPK SHA256 entries
verify; complete old repository tree is retained when publishing.
No Sony firmware, games or user attachments are included.

Package: VITASX2-0.47.0.vpk, 731281 bytes.
SHA256: b339c4656ec48950c903cdcdccae9367d3a81f144d3c9050444786b0887b67e4.
Source, VPK, complete host logs and native PNG accompany this version.

## Physical 0.47.0 execution pending

Install over the prior version. Expect EE 370, IOP 168, SIF 64, GIF 376,
DMA 56 all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT. LEFT should show
eight patterned rectangles: four U-mode columns, V CLAMP on top,
V REGION_REPEAT below, cyan point. GIF ADDRESS SMOKE PASS; color 01a6b925,
depth b64de9a1, texture 4599b0c5, 6017 color/Z writes, 1920 samples,
zero blends, pending=0. Return ux0:data/VITASX2/test-0.47.0.log and photo.
This is still a bounded lab without shared/swizzled VRAM, textured
triangles, signed/fractional/perspective UV, palettes, filtering/mipmaps,
full GS precision, JIT, BIOS or PS2 game boot.

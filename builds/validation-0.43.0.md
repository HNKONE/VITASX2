# Validation of 0.43.0

Base: codex/gs-alpha-test-0.42.0 at
bb99e36f73980200ad7cfbf7928f7540d420c88c.
New branch: codex/gs-destination-alpha-0.43.0.

## Incoming physical Vita test

The supplied test-0.42.0.log reports EE 370/370, IOP 168/168, SIF 64/64,
GIF 226/226, DMA 56/56, all PASS. All 17 bundled EE ELF checks, EE boot ROM,
IOP ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner smoke checks pass.
No line begins FAIL or ERROR. Intentional BREAK stops terminate the original
diagnostic programs successfully.

The graphics counters match the host oracle: 18 instructions, seven DMA
tags/95 quadwords, peak=2/final empty stack, three GIF tags/93 values,
35 vertices/14 primitives, 6017 color writes/768 blends, f94484e8.
The photo agrees with the four AFAIL bands and cyan marker; the log provides
the exact checksum. User attachments are summarized, not copied into source
or the package.

Five benchmark times: 242012, 241961, 242145, 242025, 242109 us.
Median 242025 us (4.132 guest MIPS), range 241961..242145 (4.130..4.133).
The prior median was 242023 us: +2 us, about +0.00083% elapsed time.
This series shows no material speed change. Guest MIPS is instruction
throughput, not game FPS or a compatibility result.

## Implementation verification

- TEST_1 now accepts DATE/DATM and rejects depth/reserved bits. DATE compares
  old destination alpha MSB; no AFAIL mode rescues a rejected destination.
  One-bit PABE gates ABE using shaded source alpha >=128. FBA_1 forces
  output alpha bit seven after alpha tests/blending and before FRAME mask.
  RGB_ONLY still preserves destination alpha. Context 2 remains unsupported.
- 53/53 host CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 avoids the ptrace/LeakSanitizer limitation;
  address/undefined checks remain enabled and
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI is unchanged.
- GIF 255/255 (+29 groups): all 65536 TEST combinations, every source and
  destination alpha byte, ATST/AFAIL/DATE interaction, PABE 127/128 and
  equation/clamp modes, FBA ordering/masks/RGB_ONLY, IIP and primitive
  coverage, cache/reset lifecycle, invalid controls, REGLIST/DMA retry,
  SQ slots, clipping/ADC, full-frame oracle, nested rollback, budgets and
  negative verifiers. EE=370, IOP=168, SIF=64, DMA=56 remain unchanged.
  All prior graphics, ELF, ROM and SIF probes pass.
- Original nested guest: 18 instructions, seven DMA tags/57 quadwords,
  peak=2/final ASP=ASR0=ASR1=0. GIF two tags/one EOP, 56 values
  (53 A+D/three REGLIST), 19 vertices/nine primitives, 7905 color writes,
  531 blends, hash 8125f1e7. Independent coordinate/layer/weighted-color
  formulas verify all 4096 RGBA words, including hidden alpha.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without warnings.
  SDK archive SHA256 remains
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
- ZIP CRC passes; APP_VER=04.30, TITLE_ID=HNKVITA02; packaged license files
  exactly match source. All 20 original ELF/ROM fixtures match between host
  and Vita builds; all 17 EE ELFs match the prior committed blobs. No Sony
  firmware, games or user attachments are included.

Package: VITASX2-0.43.0.vpk, 646269 bytes.
SHA256: 1cd8c7a833c2316c38dc54fcd5425e3f743e63508e3e6d83534810db0cf8ad43.
Full source, VPK, host GIF/CTest logs and actual native host PNG accompany
the version. Previous branches, packages and probes remain available.

## Physical 0.43.0 test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64,
GIF 255, DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT.
LEFT should show an orange rectangle with yellow upper-left and cyan
lower-right regions, a cyan PABE gradient, the bottom FBA line and cyan
point. Expect GIF DEST ALPHA SMOKE PASS, 7905 writes, blend=531 and
hash 8125f1e7. Return ux0:data/VITASX2/test-0.43.0.log and a photo.
Physical execution of 0.43.0 is pending. This remains a bounded GS lab:
no textures, depth, full hardware raster/VRAM/scanout or game boot added.

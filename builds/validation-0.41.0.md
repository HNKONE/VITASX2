# Validation of 0.41.0

Base branch: codex/gs-lines-0.40.0 at
d228d6a75c5d86f603d688f85a46e97fd7df392b.
New branch: codex/gs-alpha-blend-0.41.0.

## Incoming Vita result

The attached test-0.40.0.log reports EE 370/370, IOP 168/168, SIF 64/64,
GIF 176/176 and DMA 56/56, all PASS. All 17 EE ELF checks, IOP ELF, boot
and other smoke checks pass. No FAIL/ERROR line was found. The line guest
matches host: 18 instructions/seven DMAtags/34 quadwords, peak=2/final empty
stack; GIF eight tags/37 values, 18 vertices/13 primitives, skip=1,
4361 writes, hash 334d53b5. The photo shows the frame, crossing lines,
zigzag and cyan point. User attachments are summarized, not copied here.

Five benchmark times: 241991, 241937, 242184, 242062, 242057 us.
Median 242057 us (4.131 MIPS), range 241937..242184 us (4.129..4.133).
Elapsed median is about 0.124% below 0.39.0's 242358 us. No material speed
change is shown; guest MIPS measures instruction throughput, not game FPS.

## Implementation verification

- Debug host: 51/51 CTest cases pass with ASan/UBSan. Locally
  ASAN_OPTIONS=detect_leaks=0 is needed because ptrace prevents
  LeakSanitizer; address/undefined checks remain enabled and
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI settings are unchanged.
- GIF 200/200 PASS (+24 groups). All 81 ALPHA selector equations and clamp
  modes match an exact-dyadic floor oracle. All 65536 half-average byte
  pairs and all 256 factor values are checked. Other groups cover signed
  floor boundaries, clamp/wrap limits, output/source IIP alpha, masks,
  clipping/skips, all primitive identities, state/cache lifecycle, strict
  fields, REGLIST/DMA retry, guest SQ slots, full-frame/budgets/negatives.
- EE=370, IOP=168, SIF=64, DMA=56 unchanged. All prior ELF/boot/graphics
  probes pass. Four prior rejection groups adapt to newly legal ABE flags.
- New oracle checks all 4096 target words with independent shape/layer
  formulas and positive-weight blends. Guest: 18 instructions, seven
  DMAtags/28 quadwords, peak=2/final empty stack. GIF five tags/33 values
  (10 AD/23 RL), 12 vertices/six primitives/6885 accepted writes,
  1892 blend evaluations, hash 713f7b59.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without compiler
  warnings. SDK archive SHA256 remains
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
- ZIP CRC passes, APP_VER=04.10, TITLE_ID=HNKVITA02; packaged attribution
  matches source. All 20 ELF/ROM payloads are byte-identical to 0.40.0 and
  independently reproduced from the four original GPL fixture generators.
  No Sony firmware/game bytes or user attachments are included in the VPK.

Package: VITASX2-0.41.0.vpk, 616368 bytes.
SHA256: db347a2b9d972fba52e08452e1ab6ec587c531d201546610d05ce03ff61a563e.
Full source, VPK, logs and native host PNG accompany this version; older
release files are retained. See docs/GS_ALPHA_BLEND.md,
host-ctest-0.41.0.txt, host-gif-0.41.0.txt and host-gif-blend-0.41.0.txt.

## Physical test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64, GIF 200,
DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN, LEFT. The demo should show
overlapping colored sprites, a translucent gradient triangle, an alpha-ramp
line and cyan point. Expect GIF BLEND SMOKE PASS, blend=1892, 6885 writes
and hash 713f7b59. Return ux0:data/VITASX2/test-0.41.0.log and a photo.
Physical execution of 0.41.0 is pending. This selected RGB equation does
not implement full GS raster accuracy, PABE/FBA, textures/depth/VRAM or games.

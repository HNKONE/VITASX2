# Validation of 0.40.0

Base branch: codex/gs-adc-xyz3-0.39.0 at
e425e6b2421868ca91d41ad3bd6c1d7d38ca6652.
New branch: codex/gs-lines-0.40.0.

## Incoming Vita result

The attached test-0.39.0.log reports EE 370/370, IOP 168/168,
SIF 64/64, GIF 152/152 and DMA 56/56, all PASS. All 17 EE ELF checks,
IOP ELF, boot and other smoke checks pass. No FAIL/ERROR line was found.
ADC guest matches the host counters: 18 instructions, seven DMAtags,
39 quadwords, peak=2/final empty stack; eight GIF tags/32 values,
13 vertices/ten assembled primitives, four skips/6089 writes, fde0f58d.
The photo shows both gradient panels without connecting triangles and the
cyan point. Attachments were inspected and summarized, not copied here.

Five benchmark times: 242285, 242535, 242535, 242170, 242358 us.
Median 242358 us (4.126 MIPS); range 242170..242535 us (4.123..4.129).
Elapsed median is about 0.099% above 0.38.0's 242118 us. This series shows
no material speed change; guest MIPS measures instruction throughput, not FPS.

## Implementation verification

- Debug host: 50/50 CTest cases pass under ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 is required because ptrace prevents
  LeakSanitizer; address/undefined checks remain enabled and
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI settings are unchanged.
- GIF 176/176 PASS (+24 groups), including 1089 endpoint offsets in all
  octants checked by independent half-cell inequalities, exact tie vectors,
  all RGBA byte lanes, endpoint/strip ownership, gradients, zero length,
  clipping/masks/extreme offsets, skip/cache lifecycle, REGLIST/DMA retry,
  guest SQ delay slots, maximum-loop stream and nested rollback/budgets.
- EE=370, IOP=168, SIF=64, DMA=56 unchanged. All earlier ELF/boot/smoke
  cases pass; three rejection groups adapt to newly legal line PRIM values.
- New full-frame oracle checks all 4096 words using separate coordinate
  equations for a gradient frame, crossing lines, zigzag and marker. Guest:
  18 instructions/seven DMAtags/34 quadwords, peak=2/final empty stack.
  GIF eight tags/37 values (13 AD/one direct PACKED/23 RL), 18 vertices,
  13 primitives/one skip/4361 writes, checksum 334d53b5.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without compiler
  warnings. SDK archive SHA256 remains
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
- ZIP CRC passes, APP_VER=04.00, TITLE_ID=HNKVITA02; packaged attribution
  matches final source. All 20 ELF/ROM payloads are byte-identical to 0.39.0
  and independently regenerated from the four original GPL fixture generators.
  The VPK contains no Sony firmware/game bytes or user attachments.

Package: VITASX2-0.40.0.vpk, 601956 bytes.
SHA256: 828324c13b0b4707ab6bdc560fa7eaf1628ad487678d2fee18a11cb7e3ccf78d.
The full source, VPK, test logs and native host PNG accompany this version.
Earlier release files are retained. See docs/GS_LINES.md,
host-ctest-0.40.0.txt, host-gif-0.40.0.txt and host-gif-line-0.40.0.txt.

## Physical test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64, GIF 176,
DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN, LEFT. The line demo should
show a gradient frame, two-color X, pink zigzag and cyan point. Expect
GIF LINE SMOKE PASS, skip=1, 4361 writes and hash 334d53b5.
Return ux0:data/VITASX2/test-0.40.0.log and a photo. Physical execution
of 0.40.0 has not been performed during development; GS hardware raster
accuracy, texturing/depth/blending/VRAM and game boot remain out of scope.

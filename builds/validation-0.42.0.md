# Validation of 0.42.0

Base: codex/gs-alpha-blend-0.41.0 at
05b8627f0098aec44286c3838f4480a9e0d4e38c.
New branch: codex/gs-alpha-test-0.42.0.

## Incoming physical Vita test

The supplied test-0.41.0.log reports EE 370/370, IOP 168/168, SIF 64/64,
GIF 200/200, DMA 56/56, all PASS. All 17 bundled EE ELF checks, built-in
boot ROM, IOP ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner smoke
checks pass. No line begins FAIL or ERROR. Intentional BREAK stops are
the expected successful termination of the original diagnostic programs.

The graphics result matches 0.41.0's host reference: 18 instructions,
seven DMA tags/28 quadwords, peak=2/empty final stack, five GIF tags,
33 values/12 vertices/six primitives, 6885 color writes/1892 blends,
checksum 713f7b59. The supplied photo shows the overlapping colored
sprites, translucent gradient triangle, bottom alpha ramp and cyan point.
The photo supports the scene/layout; the log provides the exact checksum.
User attachments are summarized, not copied into the repository/package.

Five benchmark times: 241969, 242023, 242353, 242074, 241907 us.
Median 242023 us (4.132 guest MIPS), range 241907..242353 (4.126..4.134).
Compared with the preceding 242057 us median, elapsed time differs by
about -0.014%. No material speed change is demonstrated. This is EE
instruction throughput, not game FPS or a game compatibility measurement.
The API reports FW 3.74; the log explicitly notes possible spoofing.

## New implementation

- TEST_1 accepts the ATE/ATST/AREF/AFAIL fields. All eight unsigned alpha
  comparisons execute after shading and before blending/masking. Failing
  KEEP/ZB_ONLY suppress color; FB_ONLY writes RGBA, RGB_ONLY preserves
  destination alpha while retaining ordinary RGB blend/FRAME-mask behavior.
  No depth storage is added. Unsupported TEST bits still reject atomically.
- Debug host baseline 0.41.0: 51/51 CTest cases pass. Updated host:
  52/52 cases pass with ASan/UBSan. Local ASAN_OPTIONS=detect_leaks=0
  avoids the ptrace/LeakSanitizer limitation; address/undefined checks remain
  enabled, UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI is unchanged.
- GIF 226/226 (+26 groups). Each ATST checks all 65536 alpha/AREF pairs
  against a relation truth table. All 16384 valid TEST combinations and
  unsupported bits are checked, along with disabled ATE, AFAIL boundaries,
  masks/blending/IIP, primitive/cache/lifecycle, failed A+D/REGLIST/DMA,
  SQ delay slots, nested rollback, budgets and negative verifiers.
  EE=370, IOP=168, SIF=64, DMA=56 and all old graphics/ELF/boot probes pass.
- Original guest: 18 instructions, seven DMA tags/95 quadwords, peak=2,
  ASP=ASR0=ASR1=0. GIF three tags/one EOP, 93 values (90 AD/three RL),
  35 vertices/14 primitives, 6017 color writes/768 blends, hash f94484e8.
  Independent coordinate/alpha-feedback formulas check every RGBA word.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without compiler
  warnings. SDK archive SHA256:
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
- ZIP CRC passes; APP_VER=04.20, TITLE_ID=HNKVITA02. Packaged attribution
  exactly matches source. All 20 ELF/ROM fixtures are identical between
  independently generated host/Vita builds; all 17 EE ELFs match the prior
  committed blobs. No Sony firmware, game bytes or user attachments included.

Package: VITASX2-0.42.0.vpk, 629470 bytes.
SHA256: bbd4954d3136fe6aa2a6ad0e7991c0b9386431424b7ba80aa33d6647635fc89b.
Source, VPK, full host GIF/CTest logs and actual native host PNG accompany
the branch. Previous releases and probes remain. See docs/GS_ALPHA_TEST.md.

## Physical 0.42.0 test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64,
GIF 226, DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT.
LEFT should show four bands in KEEP/FB_ONLY/ZB_ONLY/RGB_ONLY order;
the bottom half of each band visualizes saved destination alpha. Expect
GIF ALPHA TEST SMOKE PASS, 6017 writes, blend=768 and hash f94484e8.
Return ux0:data/VITASX2/test-0.42.0.log and a photo. Physical execution
of this new version is pending; no game boot or full GS accuracy is claimed.

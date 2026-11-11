# Validation of 0.39.0

Base branch: codex/gs-strips-fans-0.38.0 at
9be2ec7e178ee9e903c271102889c989881d3213.
New branch: codex/gs-adc-xyz3-0.39.0.

## Incoming Vita result

The attached test-0.38.0.log reports EE 370/370, IOP 168/168,
SIF 64/64, GIF 128/128 and DMA 56/56, all PASS. All 17 EE ELF checks,
IOP ELF, boot and other smoke checks pass. No FAIL/ERROR line was found.
Strip/fan guest: 18 CPU instructions, seven DMA tags/29 quadwords,
peak=2/final ASP=ASR0=ASR1=0; GIF five tags/37 values (10 AD/27 RL),
15 vertices/ten primitives/6089 writes, hash d68bc60d. The photo confirms
both gradient panels and cyan point. Attachments are summarized, not copied.

Five EE benchmark times: 242046, 242172, 242330, 242118, 241712 us.
Median 242118 us (4.130 MIPS), range 241712..242330 us (4.127..4.137).
Elapsed median is about 0.044% below 0.37.0's 242224 us. This series shows
no material speed change; guest MIPS is not game FPS.

## Implementation verification

- Debug host: 49/49 CTest cases pass under AddressSanitizer and
  UndefinedBehaviorSanitizer. Local ASAN_OPTIONS=detect_leaks=0 because
  ptrace prevents LeakSanitizer from running; address/undefined checks
  remain active, UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1.
  GitHub CI settings are unchanged.
- GIF 152/152 PASS, adding 24 groups. EE=370, IOP=168, SIF=64, DMA=56
  unchanged. Previous graphics, ELF, boot and system cases pass.
- New oracle checks all 4096 target words using direct channel formulas.
  GIF ADC smoke: eight tags/32 values (12 AD, 16 direct PACKED, 4 RL),
  13 vertices/ten assembled primitives/four skips/6089 writes, fde0f58d.
  Two bridge triangles and two gap points contribute no pixels.
- Original nested EE guest: 18 instructions, seven DMAtags/39 quadwords,
  peak=2, final empty stack; public step/budgets and late DMA rollback pass.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without
  compiler warnings. Archive SHA256 remains
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
- VPK ZIP CRC passes, APP_VER=03.90, TITLE_ID=HNKVITA02. All 20 bundled
  ELF/ROM payloads are byte-identical to 0.38.0 and to generated build
  files. Packaged THIRD_PARTY.md matches the final source attribution.

Package: VITASX2-0.39.0.vpk, 585390 bytes.
SHA256: f833d1ff62b67bfc875b68333cc9a1942371277419fad7907b22f97ef81ff60f.
The PNG is exported from the actual host framebuffer. Prior VPKs and probes
are retained. Logs: host-ctest-0.39.0.txt, host-gif-0.39.0.txt,
host-gif-adc-0.39.0.txt. Protocol/semantics: docs/GS_ADC_XYZ3.md.

## Physical test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64, GIF 152,
DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT. LEFT should show
two gradient panels with an empty gap and cyan point, GIF ADC SMOKE PASS,
skip=4 and hash fde0f58d. Return ux0:data/VITASX2/test-0.39.0.log and photo.
No physical execution of 0.39.0 has been performed during development.


## Publication status

Source, test logs and native reference image are ready for the version branch.
The locally built VPK has not been uploaded: automatic approval review blocked
binary publication and requires explicit permission for the VPK contents and
HNKONE/VITASX2 destination. Repository metadata confirms this is the user's
private repository with admin/push permission. All 20 test ELF/ROM payloads
were independently regenerated and matched from the four original GPL fixture
generators; there are no Sony firmware/game bytes or user attachments.
GitHub Actions are intentionally skipped for this source commit so that the
existing workflow's VPK artifact upload cannot indirectly perform the blocked
binary publication. Local 49/49 test and cross-build results above still apply.

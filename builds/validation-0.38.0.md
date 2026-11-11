# Validation of 0.38.0

Base: codex/gs-gouraud-triangles-0.37.0 at
97cada78c73796e4fe73db9f84e89643ddfed2be.
New branch: codex/gs-strips-fans-0.38.0.

## Incoming physical Vita result

The supplied test-0.37.0.log contains EE 370/370, IOP 168/168,
SIF 64/64, GIF 104/104, DMA 56/56, all PASS. All 17 bundled EE ELFs,
boot/IOP ELF and SIF smoke results pass. No FAIL or ERROR line was found.
Gouraud demo: 18 instructions, seven DMA tags/23 quadwords, peak=2,
empty final stack, three GIF tags/30 values/12 vertices/five primitives,
5125 pixel writes, hash 5f02d925. The photo shows the expected three
gradient triangles and cyan point. User attachments are not included here.

Five benchmark runs: 242250, 242235, 242219, 242224, 242078 us.
Median 242224 us (4.128 MIPS); range 242078..242250 us. The median elapsed
time is about 0.029% above 0.36.0's 242154 us. This series shows no material
speed change and measures guest instruction throughput, not game FPS.

## Host and cross build

- All 149 downloaded text/source blobs matched their Git blob SHA before
  development. Baseline 0.37.0: 47/47 CTest cases pass.
- 0.38.0 Debug build: 48/48 CTest cases pass with AddressSanitizer and
  UndefinedBehaviorSanitizer; UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1.
  ASAN_OPTIONS=detect_leaks=0 is required locally because ptrace prevents
  LeakSanitizer from running. Address/undefined checks remain enabled;
  CI's sanitizer settings are unchanged.
- GIF 128/128 PASS, including 24 new groups. Other suites remain
  EE=370, IOP=168, SIF=64, DMA=56. All previous smoke/ELF cases pass.
- Strip/fan target: all 4096 pixels match independent direct channel
  formulas; 6089 writes, 15 vertices/10 primitives, hash d68bc60d.
  Nested DMA: 18 instructions, seven tags, 29 quadwords, peak=2,
  final ASP=ASR0=ASR1=0. See host-gif-strip-fan-0.38.0.txt.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 archive SHA256 verified:
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
  Release VPK builds without compiler warnings. ZIP CRC passes,
  APP_VER=03.80 and TITLE_ID=HNKVITA02. All bundled ELF/ROM bytes match
  their generated build payloads; included attribution matches source.

VPK SHA256: 3143c2736163b3af19ac167e44e2411fa534e38be22d181183d9a0a8fa9f6ca8.
The package is builds/VITASX2-0.38.0.vpk; prior packages are retained.
The reference PNG is exported from the actual host framebuffer.

## Physical test still required

Install 0.38.0 over the previous version. Expect EE 370, IOP 168,
SIF 64, GIF 128 and DMA 56 groups, all PASS. Run CIRCLE, TRIANGLE,
L, DOWN and LEFT. LEFT should show two gradient rectangles (strip on top,
fan below) plus a cyan point, GIF STRIP/FAN SMOKE PASS and hash d68bc60d.
Return ux0:data/VITASX2/test-0.38.0.log and a photo. No physical execution
of 0.38.0 has been performed during this development session.

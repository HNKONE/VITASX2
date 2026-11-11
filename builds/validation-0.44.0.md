# Validation of 0.44.0

Base: codex/gs-destination-alpha-0.43.0 at
af985dc3bc45cbc1fd0aec82fdab4a04d3620681.
New branch: codex/gs-depth-0.44.0.

## Incoming physical Vita result

The supplied test-0.43.0.log reports EE 370/370, IOP 168/168, SIF 64/64,
GIF 255/255, DMA 56/56, all PASS. All 17 bundled EE ELF checks, EE boot ROM,
IOP ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner smoke checks pass.
No line begins FAIL or ERROR. Intentional BREAK stops are successful exits
from the original diagnostic programs.

Graphics matches the host reference: 18 instructions, seven DMA tags/57
quadwords, peak=2/final empty stack, two GIF tags/56 values, 19 vertices,
nine primitives, 7905 color writes/531 blends, hash 8125f1e7. The photo
agrees with the DATE regions, cyan PABE ramp, FBA line and cyan marker.
The log supplies the exact checksum; photo appearance alone is not treated
as an exact pixel measurement. User attachments are summarized only.

Five benchmark times: 242098, 242238, 241848, 241942, 241840 us.
Median 241942 us (4.133 guest MIPS), range 241840..242238 (4.128..4.135).
Compared with the preceding 242025 us median, elapsed time differs by
about -0.0343%. No material speed change is demonstrated. This measures
EE instruction throughput, not game FPS or compatibility.

## New implementation and verification

- Separate 64x64 unsigned PSMZ32 target, full-width Z transport through
  XYZ2/XYZ3 A+D/PACKED/REGLIST, TEST ZTE/ZTST, fixed ZBUF_1 ZBP=2/ZMSK.
  Unsigned reverse Z uses NEVER/ALWAYS/GEQUAL/GREATER. ZTE=0 disables depth
  writes; ZMSK retains comparisons while masking updates. Reset clears Z,
  masks writes and leaves previous ZTE-off probes unchanged. No shared GS
  VRAM layout/aliasing or hardware subpixel precision is claimed.
- Exact integer Z interpolation is independent of IIP color; sprites use
  the completing vertex Z. Strip/fan/line caches retain Z through skipped
  completions. Alpha AFAIL selects color/depth independently; ZB_ONLY now
  updates Z without touching color, while FB_ONLY/RGB_ONLY never write Z.
  DATE and failed depth comparisons suppress both outputs. Whole-request
  DMA staging includes both targets, caches and depth work diagnostics.
- All 54 host CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 avoids the ptrace/LeakSanitizer limitation;
  address/undefined checks remain enabled, with
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI settings are unchanged.
- GIF 289/289 (+34 groups). All 524288 TEST values, each Z bit/wire,
  all 65536 low-byte depth pairs per ZTST, uint32 boundaries, alpha/masks,
  flat/IIP interpolation, winding/octants, cache/skip/reset, clipping and
  extreme-coordinate arithmetic, REGLIST/DMA retry, SQ slots, complete
  color/depth arrays, nested rollback, budgets and negative verifiers pass.
  Prior zero-Z rejection fixtures now use invalid fractional XY/padding
  or reserved TEST bits. EE=370, IOP=168, SIF=64, DMA=56 are unchanged.
  All earlier graphics/ELF/ROM/SIF probes pass.
- Original guest: 18 instructions, seven DMA tags/47 quadwords, peak=2,
  ASP=ASR0=ASR1=0. GIF two tags/one EOP, 46 values (43 A+D/three REGLIST),
  17 vertices/eight primitives, 7901 color writes, 8333 depth writes, zero
  blends; color hash dc670102, depth hash 3a9d5d6d. Direct coordinate/plane
  formulas verify all 4096 RGBA words plus all 4096 Z words. An invisible
  432-sample ZB_ONLY occluder hides the subsequent green rectangle.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without compiler
  warnings. SDK archive SHA256 remains
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
  Compiler -fstack-usage reporting was enabled for the local build: the
  largest reported static function frame is 41240 bytes (depth tests).
  This is not a full call-chain bound or a substitute for physical testing.
  Depth adds 16 KiB of target storage per GS; DMA's staged copy is on heap.
- ZIP CRC passes, APP_VER=04.40, TITLE_ID=HNKVITA02; packaged attribution
  exactly matches source. All 20 original ELF/ROM fixtures match independently
  generated host/Vita builds; all 17 EE ELFs match previous committed blobs.
  No Sony firmware, games or user attachments are included.

Package: VITASX2-0.44.0.vpk, 666961 bytes.
SHA256: a2101625ec7613c3dc59115ee1078a17f62c836d9a4e3a20011bc25d27ee4299.
Source, VPK, full host GIF/CTest logs and actual native host PNG accompany
the version. Previous branches/packages/probes remain available.

## Physical 0.44.0 test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64,
GIF 289, DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT.
LEFT should show intersecting red/gradient triangles on a brown rectangle,
the bottom gradient line and cyan marker. The green rectangle must remain
hidden behind the invisible depth-only occluder. Expect GIF DEPTH SMOKE PASS,
7901 color writes, zwrite=8333, hash=dc670102, zhash=3a9d5d6d.
Return ux0:data/VITASX2/test-0.44.0.log and a photo. Physical execution of
0.44.0 is pending. This remains a bounded GS lab, without textures, shared
VRAM/scanout, full hardware raster accuracy or PS2 game boot.

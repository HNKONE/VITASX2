# Validation of 0.45.0

Base: codex/gs-depth-0.44.0 at
c7f4d16e0cbb5641e5bb082251d0ccab423b77de.
New branch: codex/gs-textured-sprites-0.45.0.

## Incoming physical Vita result

The supplied test-0.44.0.log reports EE 370/370, IOP 168/168, SIF 64/64,
GIF 289/289, DMA 56/56, all PASS. All 17 bundled EE ELF checks, EE boot ROM,
IOP ELF/boot/IRQ/merge/local and SIF polling/IRQ/runner smoke checks pass.
No line begins FAIL or ERROR. Intentional BREAK stops are successful exits
from the original diagnostic programs.

The graphics result matches the host oracle: 18 instructions, seven DMA
tags/47 quadwords, peak=2/final empty stack, two GIF tags/46 values,
17 vertices/eight primitives, 7901 color writes/8333 Z writes, no blends,
color dc670102 and depth 3a9d5d6d. The photo agrees with the intersecting
red/gradient triangles, hidden green object, bottom line and cyan point.
The log supplies exact checksums; the photo is used for scene/layout only.
User attachments are summarized, not copied into source or the VPK.

Five benchmark times: 242001, 242044, 241985, 241914, 242229 us.
Median 242001 us (4.132 guest MIPS), range 241914..242229 (4.128..4.134).
The preceding median was 241942 us, a +59 us/about +0.0244% elapsed change.
No material speed change is demonstrated. This measures EE instruction
throughput, not game FPS or compatibility.

## Implementation and verification

- Add isolated 64x64 PSMCT32 texture storage and bounded host→local IMAGE
  uploads. BITBLTBUF/TRXPOS/TRXREG/TRXDIR select a fixed destination slot,
  latch validated rectangles, retain prefixes across packets and support
  cancellation. Final quadword padding is ignored. Busy reconfiguration,
  malformed/oversized IMAGE headers and unsupported fields reject atomically.
- Add integer UV through A+D/PACKED/REGLIST and selected TME/FST sprites,
  optional ABE, nearest clamped DECAL and TCC alpha selection. Original
  unclipped pixel-center UV supports reversed axes. Sampled RGBA uses the
  existing alpha/depth/blend/mask stages. DMA transactions now include
  texture data/cursor, cached UV and upload/sample counters. No shared or
  swizzled VRAM, textured triangles, perspective, CLUT or mipmapping added.
- 55/55 host CTest cases pass with ASan/UBSan. Local
  ASAN_OPTIONS=detect_leaks=0 avoids the ptrace/LeakSanitizer limitation;
  address/undefined checks remain enabled, with
  UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. CI is unchanged.
- GIF 325/325 (+36 groups). Strict fields/PRIM paths, UV bits/wires, IMAGE
  headers/order/row pitch/bounds/padding/splits/full surface, busy/cancel,
  nearest scaling/reversals/clamp, TCC/alpha/PABE/FBA/depth, clipping/ADC,
  cache/reset/live-prefix visibility, REGLIST/DMA retry, SQ slots, complete
  arrays, nested rollback, budgets and negative verifiers pass. Prior UV
  rejection fixtures now use still-unsupported descriptors. EE=370,
  IOP=168, SIF=64, DMA=56 and all earlier graphics/ELF/ROM/SIF probes pass.
- Original guest: 18 instructions, seven DMA tags/117 quadwords, peak=2,
  ASP=ASR0=ASR1=0. GIF six tags/one EOP, 47 register values (44 A+D/three
  REGLIST), 65 IMAGE payload quadwords, 257 texels/two uploads, 2848 samples,
  nine vertices/five primitives, 6945 color/depth writes, 1120 blends.
  Independent formulas verify all 12288 color/depth/texture words:
  color 081c382d, depth d4e5dba1, texture 8e71bc68.
- Pinned VitaSDK sdk-snapshot-20261015.850.1 Release builds without warnings.
  SDK archive SHA256 remains
  801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662.
  Local -fstack-usage reporting shows a largest static function frame of
  57688 bytes (depth diagnostics). This is not a full call-chain bound or
  a substitute for physical testing. The extra texture array is 16 KiB
  per GS; whole-request DMA copies remain on heap.
- ZIP CRC passes, APP_VER=04.50, TITLE_ID=HNKVITA02; packaged attribution
  exactly matches source. All 20 original ELF/ROM fixtures match between
  host/Vita builds; all 17 EE ELFs match the previous committed blobs.
  No Sony firmware, games or user attachments are included.

Package: VITASX2-0.45.0.vpk, 692137 bytes.
SHA256: 7205692c22789e269e3388067e7ecf9d28f599884d732fd2b304fb9e075b240b.
Source, VPK, full host GIF/CTest logs and actual native host PNG accompany
the version. Previous branches/packages/probes remain available.

## Physical 0.45.0 test still required

Install over the previous version. Expect EE 370, IOP 168, SIF 64,
GIF 325, DMA 56, all PASS. Run CIRCLE, TRIANGLE, L, DOWN and LEFT.
LEFT should show two overlapping textured gradient/checker sprites, a cyan
clamp strip and cyan point. Expect GIF TEXTURE SMOKE PASS, 6945 color/Z
writes, blend=1120, image=65, texels=257, uploads=2, samples=2848,
pending=0; color 081c382d, depth d4e5dba1, texture 8e71bc68.
Return ux0:data/VITASX2/test-0.45.0.log and a photo. Physical execution
of 0.45.0 is pending. This remains a bounded GS lab, without full GS
memory/raster accuracy, textured triangles, palettes or PS2 game boot.

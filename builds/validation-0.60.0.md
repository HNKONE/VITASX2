# VITASX2 0.60.0 validation — 2026-11-12

Base: `codex/gs-texa-0.59.0`, commit
`f5607181a3877013ea59cbe1bd32f56c563f03c1`.
New branch: `codex/gs-image24-0.60.0`.

## Incoming physical 0.59.0 test

| Suite | Result in attached test-0.59.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 687/687 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot ROM | PASS |
| IOP ELF, IRQ, merge and local probes | PASS |
| SIF mailbox, IRQ and cooperative runner | PASS |
| PSMCT24/TEXA scene | PASS |

All1345 self-test groups pass. No failure or crash is reported. The photo
agrees with the six nearest/bilinear panels and cyan point. Full-surface
verifier hashes match color `351c5d0f`,depth `40b429a1`,texture `991b3165`;
scene work counts also match. Photo inspection alone cannot establish
pixel equality. Incoming attachments are summarized,not redistributed.

Five timed EE runs after warm-up:median242012 us,range241973..242348 us;
median4.132 guest MIPS,range4.126..4.133. Versus0.58.0's242072 us,
-60 us/-0.025%; no material speed change in this series. This is a
synthetic instruction test,not PS2 game FPS.

## Implementation and host validation

Selected fixed-slot host-to-local PSMCT24 IMAGE uploads consume RGB
triples continuously across rows,qwords and GIF tags. Preserve each
destination high byte. Two small cursor fields retain incomplete RGB,
without a new surface/counter. Byte-based IMAGE preflight prevents an
oversized continuation before effects. Cancel discards carry while
retaining complete words. New starts clear carry. CPU reset retains it;
GS reset clears it. Normal/nested DMA staging includes both cursor fields.
TEX0/TEXA cannot reinterpret transfer bytes. The32-bit upload path and
raw32 local-copy profile retain their previous behavior.

Host GCC14 Debug with ASan/UBSan: **70/70 CTest PASS**,
**713/713 GIF groups PASS**,including26 new groups. LeakSanitizer is
disabled locally because process tracing prevents its operation;ASan
bounds/lifetime and UBSan remain enabled. No sanitizer findings were
reported in the passing run. CI retains its normal sanitizer settings.

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON
cmake --build build-host --parallel 4
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build-host --output-on-failure
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-image24-selftest
ASAN_OPTIONS=detect_leaks=0 build-host/vitasx2_host --gif-image24-ppm image24.ppm
```

Coverage:every channel/destination-alpha byte,widths1..64/heights1/3/64,
full4096-texel transfer (768 payloads),tail padding residues,one/two/zero
carry phases,little-endian half/qword/row/tag boundaries,every IMAGE chunk
size1..64,atomic invalid-header/busy rejection and retry,cancel/restart,
TEX0/TEXA during carry,pending UV,PSM32/24 sampling,copy limits,reset,
normal/nested rollback and step/budgets1..20. A failed normal DMA starts
with existing one-byte carry,restores it exactly,and retries to two-byte
carry. Prior TEXA scene retains every surface/register and work count.

Original guest:18 instructions,7 DMA tags/192 qwords,peak CALL depth2,
empty stack;7 GIF tags/74 values,15 vertices,8 primitives,6017 color/Z
writes,1920 samples/blends. IMAGE112 payloads/512 texels/two uploads,
no copies,zero final carry. Upper gray panels precede RGB24 upload;lower
colored panels follow it. All12288 surface words,every GS register,
parser/counters and selected CPU/DMA completion agree with independent
surface/filter/blend equations. Color `811d17ed`,depth `40b429a1`,
texture `0f8a4665`. See [exact profile](../docs/GS_IMAGE24.md).

## Vita package and physical check

Release cross-build succeeds without compiler warnings with pinned
official VitaSDK `sdk-snapshot-20261015.850.1` (GCC15.2). SDK archive SHA
matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.
VPK ZIP CRCs pass;SFO APP_VER `06.00`,Title ID `HNKVITA02`.
VPK SHA-256 is recorded in SHA256SUMS.

**Physical0.60.0 execution is pending.** Install the VPK,run startup tests,
CIRCLE,TRIANGLE,L,DOWN and LEFT. Expected:`GIF IMAGE24 SMOKE PASS`;three
gray panels above,colored panels below,cyan point at lower right. IMAGE
counts112/512/2,`pending=0 rgb=000000`. Return
`ux0:data/VITASX2/test-0.60.0.log` and a photo.

This remains a bounded diagnostic lab without BIOS/game boot,arbitrary
shared/swizzled VRAM,other transfer formats,24-bit local copies,readback,
STQ/perspective or hardware GS precision.

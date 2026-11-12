# VITASX2 0.62.0 validation — 2026-11-12

Base: `codex/gs-copy24-0.61.0`, commit
`50ea805faa3c2f80ffca1d65e224e8e5e5b75b5d`.
New branch: `codex/gs-frame24-0.62.0`.

## Incoming physical 0.61.0 test

| Suite | Attached test-0.61.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 738/738 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| EE/IOP boot, IOP ELF/IRQ/merge/local | PASS |
| SIF mailbox, IRQ, cooperative execution | PASS |
| COPY24 scene | PASS |

All1396 self-test groups pass. No failed result or crash is reported.
The photo agrees with the upper/lower tile panels and cyan point;
photo inspection cannot establish pixel equality. Logged full-surface
hashes match the0.61.0 reference:color `e11870a0`,depth `2cc96ba1`,
texture `1c22baf5`. Counts match:18 instructions,7 DMA tags/364 qwords,
5 copies/2560 texels,IMAGE304/1280/2,zero carry. Incoming attachments
are summarized here without redistributing the photo or log.

Five measured runs after warm-up:median242093 us,range241946..242201 us;
median4.131 guest MIPS,range4.129..4.133. Compared with0.60.0's241954 us,
the median is139 us slower (0.057%);this series does not establish a
material speed change. These are synthetic instruction results,not FPS.

## Implementation and local verification

See [GS_FRAME24](../docs/GS_FRAME24.md) for the exact bounded profile,
pinned PCSX2 semantic references and original scene. No new upstream
code is copied. FRAME accepts only FBP0/BW1 PSMCT32/24. Preserve raw
high bytes,use128 for destination-alpha blending,combine FBMSK,and
reject DATE in24-bit mode. Existing geometry,depth,source-alpha tests,
IMAGE carry and DMA rollback retain their behavior.

GCC14 Debug with ASan/UBSan: **73/73 CTest PASS**. The full GIF suite
passes **762/762**,including24 new groups;the focused FRAME24 suite
passes24/24. No compiler warnings or sanitizer findings in the passing
build. Local LeakSanitizer is disabled because of the execution sandbox;
ASan bounds/lifetime and UBSan checks remain enabled. Actions uses the
repository's normal sanitizer settings.

Original nested scene:18 EE instructions,7 DMA tags/62 qwords,peak
CALL depth2,empty stack;2 GIF tags/61 values,37 vertices,19 primitives,
8257 color/depth writes,2080 blends,no texture work. Every surface word,
all GS registers and selected CPU/DMA completion match the independent
reference. Color `41ebfad5`,depth `cc7ee821`. Coverage includes every
FRAME format,65536 alpha pairs,all mask bits,all81 blend equations,
all source alpha/ATST,AFAIL/ZMSK/DATE/PABE/FBA,pending geometry,textures,
reset,delay slots,normal/nested rollback,budgets and partial RGB24 IMAGE.
The prior COPY24 scene remains exact.

## Package and physical check

Actions must pass host and Vita jobs before publishing. It uses the
existing pinned official VitaSDK archive and SHA-256 check,verifies
VPK ZIP CRCs,SFO APP_VER `06.20`,TITLE_ID `HNKVITA02`,and package
checksums. The publication job commits the actual binary as
`builds/VITASX2-0.62.0.vpk` through ordinary Git,with SHA256SUMS and CI
logs. This report does not claim local Vita cross-compilation or
physical execution. CI publication provenance is appended after success.

**Physical0.62.0 testing is pending.** Install the new VPK;run startup
self-tests,CIRCLE,TRIANGLE,L,DOWN and LEFT. Expect `GIF FRAME24 SMOKE PASS`,
upper tiles with different brightness,lower tiles with matching RGB,
no magenta stripe and a cyan point. Return
`ux0:data/VITASX2/test-0.62.0.log` and a photo.

This is still a64x64 diagnostic lab without BIOS/game boot,shared GS
VRAM,other framebuffer formats or hardware raster precision.

CI publication: source `2fc93d839d10a8a7f28c7ab0094b49a0633bd84d`, [run 43240548647](https://github.com/HNKONE/VITASX2/actions/runs/43240548647). Host and Vita jobs passed. VPK SHA-256 `9295598ad9e0cf9dcefb595dc4c4bf9f588aafb13bdccbdf9c4d9bb4b0839b04`; 1015057 bytes. ZIP CRC, APP_VER 06.20, TITLE_ID HNKVITA02 and artifact checksums PASS. Physical testing remains pending.

## Physical 0.62.0 acceptance — 2026-11-12

Incoming test-0.62.0.log confirms EE370/370,IOP168/168,SIF64/64,GIF762/762,DMA56/56 and17 bundled EE ELFs PASS (1420 self-test groups). FRAME24 color41ebfad5/depthcc7ee821 and all work counts match. The photo agrees with the upper variable-brightness tiles,lower equal RGB and cyan point. The physical check is accepted;the earlier pending statements above describe the state at publication. Median benchmark242224 us,range242040..242316 us;no material speed change is established. Subsequent development uses automated checks and milestone-only device delivery.

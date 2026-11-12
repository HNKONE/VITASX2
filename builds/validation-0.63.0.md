# VITASX2 0.63.0 milestone validation — 2026-11-12

Base: `codex/gs-frame24-0.62.0`,commit
`6d11e49d790c1a99ef71f6bc47f1394be5a54324`.
New branch: `codex/milestone-homebrew-0.63.0`.

## Incoming physical 0.62.0 result

| Suite | Attached test-0.62.0.log |
| --- | --- |
| EE | 370/370 PASS |
| IOP | 168/168 PASS |
| SIF | 64/64 PASS |
| GIF | 762/762 PASS |
| DMA | 56/56 PASS |
| Bundled EE ELF | 17/17 PASS |
| Boot,IOP and SIF probes | PASS |
| FRAME24 | PASS |

All1420 self-test groups pass. No failed result is reported. FRAME24
counts and reference hashes match:18 instructions,7 DMA tags/62 qwords,
2 GIF tags/61 values,37 vertices/19 primitives,8257 color/depth writes,
2080 blends,color `41ebfad5`,depth `cc7ee821`. The photo agrees with
upper varying-brightness tiles,lower equal RGB and a cyan point. Photo
inspection cannot prove pixel equality. Attachments are summarized here
without republishing them.

Benchmark:median242224 us,range242040..242316 us. Compared with0.61.0's
242093 us,the median is131 us slower (0.054%);the series does not show a
material speed change. This is an instruction benchmark,not game FPS.

## Milestone and local checks

The external ELF path now attaches fresh GIF/GS and DMA on host and Vita.
Startup/LEFT loads an original C program compiled into a separate ELF;
SQUARE can display graphics from a user-selected static EE ELF. No host
packet setup is used for the new fixture. The existing interpreter and
hardware profiles are reused;no PS2SDK/BIOS/game compatibility is claimed.
See [precise scope](../docs/HOMEBREW_MILESTONE.md).

Local GCC14: **75/75 CTest PASS** in both Debug ASan/UBSan and Release.
The18 new integration groups pass,including all24 intermediate row
checkpoints,budgets1/2/3/7/31/64/257/4096,public step,cancellation,malformed
reloads,scope restoration,output errors and unsupported code. Existing
EE370,IOP168,SIF64,GIF762,DMA56 groups continue to pass. Local LSan is
disabled because of sandbox process-tracing limits;ASan/UBSan remain
active. No compiler warnings or sanitizer findings in the passing builds.

Pinned Zig0.13.0/Clang compiles little-endian MIPS-II O32 soft-float code.
Two clean output locations produce identical ELF bytes;the helper checks
its static executable header,ISA/ABI flags and bounded executable entry.
9844 instructions,26 normal DMA transfers/610 qwords,26 GIF packets,
584 A+D values,385 vertices,193 primitives,12289 color/depth writes.
Every final surface word and selected state matches the independent
reference;color `951421c6`,depth `a267a7a2`. The new path reports unsupported
COP2 and kernel syscalls instead of pretending they succeeded.

## Automation and package gate

Every push/PR runs compiled-guest reproducibility,all CTest cases in
Debug with sanitizers and optimized Release,and Vita cross-compilation.
JSON/JUnit outputs require every configured test to run,with no skips.
Only the explicitly named milestone candidate branch can publish to
builds,after all checks succeed. Publication verifies ZIP CRCs,SFO APP_VER
`06.30`,TITLE_ID `HNKVITA02`,artifact checksums,the bundled guest's exact
bytes and equal native Debug/Release images. The actual VPK and original
ELF are committed through ordinary Git. CI provenance is appended below
after success;no local Vita cross-compilation is claimed.

**Physical0.63.0 testing is pending.** Launch the VPK;startup should show
an8x8 colored tile grid and a cyan point,with `COMPILED HOMEBREW PASS`.
LEFT repeats the file-based run. Return `test-0.63.0.log` and a photo.
Full CROSS diagnostics remain optional;the previous long manual sequence
is not requested for this milestone.

CI publication: source `309828459c0aa5cd1bfc0f155fb4ad56c8eef735`, [run 43248393979](https://github.com/HNKONE/VITASX2/actions/runs/43248393979). Both host profiles, compiled guest and Vita jobs passed. VPK SHA-256 `c2f36c349d861b77668a3184bc6d4dc7bd25b7e521f389aacd99644e0e24eb3c`, 1019587 bytes; guest SHA-256 `6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`. ZIP CRC, SFO and bundled guest equality PASS. Physical testing remains pending.

## Physical 0.63.0 acceptance — 2026-11-12

Incoming test-0.63.0.log reports COMPILED HOMEBREW PASS:9844 instructions,26 DMA transfers/610 qwords,26 GIF packets,193 primitives,12289 color writes,color951421c6/deptha267a7a2. The photo agrees with the8x8 colored tile grid and cyan point. The file-based guest path is accepted on Vita. This targeted log does not rerun the full regression suites and does not establish ordinary PS2SDK or game compatibility. Time12162 us /0.809 guest MIPS measures this graphics fixture only,not the integer benchmark or game FPS. Earlier pending statements above are historical. Attachments are summarized without republishing them.

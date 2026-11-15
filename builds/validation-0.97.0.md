# 0.97.0 native EE MMU milestone

Base: 0.96.0 commit `8a2bc67999f0a4d7d7f8647940873ce771162b6b`.
Branch: `codex/ee-mmu-0.97.0`. Candidate publication is enabled only on that
branch after complete host/guest/Vita checks and native proof agreement.

Local Release passes 116/116 CTests. The new native suite exercises CPU
fetch and memory translation, permissions, physical bus isolation, fault
state/vectors and real guest handling. Its shared production Vita program
uses no HLE or BIOS and ends at BREAK after 113 counted instructions,
four TLBWI and four guest-handled exceptions. Results are even=12345678,
odd=2468ace0, XOR=365cfa98, Context=aa809000 and BadVAddr=01200000.

The new native proof is exported inside the existing complete CTest XML.
Publication requires exact Debug/Release record agreement with those values,
all 116 tests in both profiles, complete independent SDK memory/display
qualification, ZIP/SFO 09.70 and bundled compiled/SDK ELF checks. Native test
output is retained in the versioned host-homebrew reports and appended here.
The VPK is committed to builds through ordinary Git, never as Base64 via API.

The unchanged original SDK still uses its established flat/HLE profile; the
native fixture is a separate diagnostic. SPR, cache/timing, Random/TLBWR,
level-2 exception delivery and BIOS/game compatibility remain unsupported.
See [the detailed contract and device instructions](../docs/EE_MMU.md).

Local Debug ASan/UBSan and full qualification are repeated by CI. Locally,
detect_leaks=0 is necessary under sandbox ptrace; GitHub uses its normal
complete sanitizer configuration. CI publication appends the exact source,
run, package digest and native proof only after the required checks succeed.

Physical Vita test accepted on 2026-11-15: the supplied photograph and
[test-0.97.0.log](device-test-0.97.0.log) agree: NATIVE MMU PASS,
113 instructions, four handled faults, four TLBWI and XOR=365cfa98.
Context=aa809000, BadVAddr=01200000, EPC=801000dc, Cause=8000000c;
even=12345678, odd=2468ace0; elapsed 4432 us. Model=00010000; reported
firmware=3.74 (may be spoofed). No repeat device test is required.
Log SHA-256: f11ed2c5fa97bd0e8368d6f48dbfa3a5e0d3d1be0d4e6728979eaf59644136fe.
Photograph SHA-256: f95e8be49fa116c0e44ff272bbd8d51ef13387e235e4224f73a72f7a3f3243a6.

Native EE MMU proof agrees across Debug/Release: `{"context": "aa809000", "even": "12345678", "exceptions": 4, "hle": false, "instructions": 113, "last_bad_vaddr": "01200000", "odd": "2468ace0", "profile": "native_ee_mmu_lab", "success": true, "tlb_writes": 4, "xor": "365cfa98"}`. Guest TLB writes, translated fetch/data and four guest exception returns verified; no HLE in this diagnostic.

CI publication: source `d3fc611a8debb0c68de5db07fcecbd6222d36150`, [run 43637506624](https://github.com/HNKONE/VITASX2/actions/runs/43637506624). Both host profiles, compiled guest and Vita jobs passed. VPK SHA-256 `2d077a70d2b51aab1d748e5a1f2a4cd016d55db5df246d42bcdfb250b32d683f`, 1464393 bytes; guest SHA-256 `6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`. ZIP CRC, SFO and bundled guest equality PASS. SDK image fingerprint `91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142`, bundled SDK ELF SHA-256 `88bdae146c5606237f927d54418b0455ece4fecfde17598f52ad032c1d0fe2f5`. Complete SDK lifecycle, independently reconstructed full VRAM and final Vita viewport agree across host profiles. Physical testing accepted on 2026-11-15; see the recorded device evidence above.

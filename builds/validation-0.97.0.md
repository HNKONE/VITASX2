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

Physical Vita test: pending. Install the VPK, launch and expect NATIVE MMU
PASS with 113 instructions / 4 faults / 4 TLBWI / XOR=365cfa98. Send a photo
and ux0:data/VITASX2/test-0.97.0.log. R+RIGHT repeats; START exits. No full
CROSS regression run is required. R+LEFT retains the earlier SDK HLE demo.

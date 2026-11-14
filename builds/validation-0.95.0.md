# 0.95.0 EE TLB probe development

Base: accepted Vita milestone 0.94.0, commit
`96d81cfd7ced01742ec59e291e6b08b74fdc05df`.
Branch: `codex/tlb-probe-0.95.0`. Publication is disabled for this host step.
No new physical Vita test is requested; the verified device VPK is 0.94.0.

Canonical TLBP searches all 48 stored descriptors using each entry's page
mask and ASID/Global tag fields. It writes Index and a dedicated probe
counter without translating accesses or changing descriptors/staging words.
Random/TLBWR, MMU exceptions, privileges and pipeline hazards remain omitted.
See [the implementation contract and primary references](../docs/TLB_PROBE.md).

## Local evidence

- Release: 113/113 CTests pass, no skips or missing integration suites.
- Standalone TLBP: 21/21 groups pass, including every slot, all 256 ASIDs,
  seven legal page sizes, malformed opcodes, delay/annulment and partitioning.
- Original-SDK TLBP: 9/9 groups pass, 720 guest-instruction queries against an
  independent range oracle (574 hits and 146 misses).
- Full pinned PS2SDK qualification completes successfully in Release,
  including all earlier checkpoints and independent full-VRAM/viewport proof.
- Pinned PCSX2 operations, SoftFloat bytes and arithmetic vectors verify.
  Host compilation emits no warnings; git diff whitespace check passes.

Debug ASan/UBSan and the full qualification run are also required by the
unchanged GitHub CI, followed by the ARM/Vita package build and metadata
checks. Run links and final outcomes are recorded in the associated PR.
The local sandbox cannot run LeakSanitizer under ptrace; local Debug uses
`ASAN_OPTIONS=detect_leaks=0` while retaining ASan/UBSan. GitHub CI keeps its
normal sanitizer configuration and is the authority for the full Debug run.

The SDK executable's loadable-image SHA-256 remains
`91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142`.
The unchanged program completes at KExit(0), 2614043 instructions, zero CP0
exceptions, two wakes, 48 TLB writes, five IOP replies and 3394 uploads.
Final VRAM hash remains `a0a1acbc`. The sample does not itself execute TLBP:
the new integration test probes a copy of its genuinely guest-written bank.

The user's 0.94.0 log and photo are accepted and recorded in
[the milestone receipt](validation-0.94.0.md). They establish this limited
HLE/empty-ROM lifecycle on that device, not BIOS or game compatibility.

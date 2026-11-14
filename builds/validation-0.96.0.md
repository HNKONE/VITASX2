# 0.96.0 read-only EE TLB page resolver

Base: 0.95.0 commit `02092ff8134891c22d79a53a7eed88a9065cc122`.
Branch: `codex/tlb-translate-0.96.0`. Development publication is disabled;
no new physical Vita test is requested. Accepted device build: 0.94.0.

EeTlb::translate resolves ordinary mapped pages for Read, Write and Fetch
using seven legal sizes, the current ASID, both Global bits, selected-half
Valid/Dirty and aligned PFN plus original byte offset. Miss, invalid,
modified, duplicate and unsupported results never authorize a physical span.
Queries preserve all descriptor/register/counter state. CPU bus integration,
direct-segment/privilege rules, architectural exception entry, SPR and
Random/TLBWR remain separate work. See [the contract](../docs/TLB_TRANSLATE.md).

## Local evidence

- Release: 115/115 CTests pass without skipped or missing suites.
- Standalone translation: 19/19 groups pass, including seven sizes, both
  halves, every ASID, access rights, reserved fields and physical boundaries.
- Original SDK translation: 7/7 groups pass, 3024 queries compared with an
  independent range/division oracle: 2247 mapped, 240 invalid, 462 misses,
  54 unsupported SPR results, 21 modified; no duplicate original tags.
- Existing TLBP and descriptor suites pass after sharing tag decoding.
- Pinned PCSX2 operations, SoftFloat files and arithmetic vectors verify;
  host builds emit no warnings and git whitespace checks pass.

The unchanged SDK still completes its real KExit(0), 2614043 instructions,
zero CP0 exception events, two wakes, 48 TLB writes, five replies and 3394
uploads. Final full-VRAM hash stays a0a1acbc. The resolver tests use a copy
of its genuinely guest-written bank and do not patch or translate its live
CPU accesses. The SDK loadable-image fingerprint remains
`91d44a1226fa801cdd6364ac30ab8132b0e26a55194326543a2f45151d498142`.

The unchanged CI requires all 115 tests in both Release and Debug ASan/UBSan,
full independent SDK/VRAM/viewport qualification in both profiles and the
ARM/Vita VPK metadata/ELF verification. The associated PR records exact
source/run links and final results. Local Debug retains ASan/UBSan with
`detect_leaks=0` because LeakSanitizer cannot run under this sandbox's ptrace;
GitHub uses its normal complete sanitizer configuration.

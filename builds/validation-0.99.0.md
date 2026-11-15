# 0.99.0 native TLBR scratchpad correction

Base: 0.98.0 commit `be219a32ca92fbff90b7863132510862b7a9b392`.
Branch: `codex/native-tlbr-0.99.0`. Candidate publication is disabled.
The base push CI [43675203982](https://github.com/HNKONE/VITASX2/actions/runs/43675203982)
and PR CI [43675214583](https://github.com/HNKONE/VITASX2/actions/runs/43675214583)
are both successful, including both full host profiles and Vita packaging.

Native TLBR now preserves EntryLo0.S and clears reserved EntryLo1 bit 31.
A real guest can read its scratchpad mapping, change Dirty, write it back
with TLBWI and continue using the separate scratch array rather than RAM.
Historical flat/SDK HLE descriptor readback stays unchanged.
See [the contract and source comparison](../docs/NATIVE_TLBR.md).

The new 16-group regression passes only 7/16 on the previous implementation;
its failures include actual guest stores and guest Modified/ERET recovery.
The corrected code passes 16/16 in Release and Debug ASan/UBSan. Retained
outputs: [negative control](native-tlbr-before-0.99.0.txt),
[Release](native-tlbr-Release-0.99.0.txt), [Debug](native-tlbr-Debug-0.99.0.txt).
Coverage includes all 48 slots, all seven ordinary page sizes, Global,
reserved fields, GPR upper halves, invalid/unwritten slots, delay/annul slots,
and budgets 1/2/7/64. The original SDK also passes 9/9 translation groups,
including native readback/writeback on a copy of its actual SPR descriptor.

Local Release passes the full 118/118 CTests. Full Release SDK qualification
preserves all 204 data artifacts byte-for-byte against 0.98. Provenance agrees
after excluding the ELF container hash (build-directory debug metadata);
executable image digests agree. Complete Debug/Release regression and full
independent SDK/VRAM/viewport qualification are required in CI. The mandatory
checker and future publisher require native_tlb and at least 118 tests.
Missing or skipped new tests cannot silently pass the publication gate.

The unchanged native diagnostic retains its canonical 113 instructions,
four faults, four TLBWI and XOR=365cfa98. The 0.97 Vita result remains accepted;
this intermediate fix requires no new device test and does not publish a VPK.
CI still builds/verifies the package with SFO 09.90, guest/SDK ELF identity
and ZIP CRC. Local sanitizers disable LSAN under sandbox ptrace; CI uses its
normal sanitizer configuration. This does not establish BIOS/game, Random,
TLBWR, cache/timing or SPR instruction-fetch support.

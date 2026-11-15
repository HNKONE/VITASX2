# 0.100.0 native instruction-clock Random/Wired and TLBWR

Base: 0.99.0 commit `7c61df71cbb673fc9dd5dceb2107228e619daccc`.
Branch: `codex/native-tlbwr-0.100.0`. Candidate publication is disabled.
Both base runs succeeded: [push 43677541998](https://github.com/HNKONE/VITASX2/actions/runs/43677541998)
and [PR 43677551782](https://github.com/HNKONE/VITASX2/actions/runs/43677551782).

The native CPU can read Random, write/reset Wired, and execute TLBWR without
changing Index. Replacement stays within Wired..47. Random advances at the
existing one-virtual-cycle-per-counted-instruction boundary; this is not an
EE pipeline/cycle-accurate implementation. Wired reset has priority over its
own cycle. Unfetched faults, IRQ-only entry and observers do not advance it.
Flat/HLE execution keeps its separate loop and historical raw register API.
See [the selected contract and primary reference](../docs/TLB_RANDOM.md).

Local Release passes 119/119 CTests. New `tlb_random` passes 27/27 in Release
and Debug ASan/UBSan on the final native-wrapper implementation. Retained
reports: [Release](tlb-random-Release-0.100.0.txt),
[Debug](tlb-random-Debug-0.100.0.txt). Coverage includes all 48 Wired bounds,
protected entries, descriptor/cache normalization, register/control semantics,
real guest data and code refill/ERET, SPR, delay/annul slots, unusable COP0,
IRQ/fetch boundaries, copy/reset, step/run, budgets and optional timers.
The data refill takes ten counted instructions with a single insertion into
slot 41; code refill uses slot 42 because its original fetch was uncounted.
No guest PC replacement or host refill repair is used.

Full local Release SDK qualification preserves all 204 data artifacts
byte-for-byte against 0.99. Provenance agrees after excluding the ELF
container hash (build-directory debug metadata), and executable image digests
agree. Complete Debug/Release 119-test runs and independent SDK/VRAM/viewport
qualification are required in CI. The new test is mandatory in the checker
and future publication XML gate; missing/skipped coverage cannot pass.

The accepted 0.97 native diagnostic remains 113 instructions / four faults /
four indexed TLB writes / XOR=365cfa98. No new device test is requested for
this automated intermediate version. CI still builds and verifies SFO 10.00,
ZIP CRC and the exact bundled guest/SDK ELF bytes; it does not commit another
VPK into builds. Local sanitizer runs disable LSAN under sandbox ptrace;
CI retains its normal sanitizer configuration. BIOS/game, full cache,
pipeline timing and SPR instruction-fetch support are not established.

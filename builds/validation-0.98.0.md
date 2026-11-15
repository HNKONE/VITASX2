# 0.98.0 native scratchpad development

Base: accepted 0.97.0 publication commit
`82db491049ee2dce7372294c47ed97a085b1373e`.
Branch: `codex/scratchpad-mmu-0.98.0`. Candidate publication is disabled.
The accepted 0.97 Vita diagnostic remains the device milestone.

Native CPU data translation now supports defined 16 KiB SPR mappings with
separate target/offset, ASID/Global and V/D handling. Ordinary physical PFNs
retain their bus isolation. Undefined layouts, duplicate mappings and SPR
instruction fetch stop Unsupported. No SDK HLE or BIOS/game compatibility
claim follows from this increment. See [the contract](../docs/SCRATCHPAD_MMU.md).

Local Release passes all 117 CTests. The new scratchpad suite passes 21/21
in Release and separately in Debug with ASan/UBSan. It includes complete byte
coverage of four virtual windows, all ASIDs, 23 memory-operation families,
protected quadword/merge atomicity, guest TLBWI and guest Modified repair/ERET
retry. The original SDK's real guest-written SPR entry also resolves with the
independently asserted 70000000 address and exact 16 KiB boundaries.

Full Release SDK qualification preserves all 204 JSON/memory/VRAM/viewport
artifacts byte-for-byte against 0.97. The provenance matches after excluding
the ELF container hash, which contains build-directory metadata; executable
image digests match. The unchanged native guest proof is still 113 commands,
four faults, four TLBWI and XOR=365cfa98, with no HLE in that diagnostic.

CI requires complete Debug/Release 117-test runs, full independent SDK
qualification in both profiles, compiled guest checks and the Vita package
build. Missing/skipped scratchpad tests fail the required checker. Future
milestone publication additionally requires its successful CTest XML record
and at least 117 executed tests, and retains native proof agreement.
Development CI does not commit another VPK into builds.

The supplied 0.97 hardware photograph and log were accepted on 2026-11-15;
[validation](validation-0.97.0.md) preserves the prior CI/VPK receipt and
[the exact device log](device-test-0.97.0.log). All native results and CP0
values match; elapsed 4432 us. No repeat physical test is requested here.
Local sanitizer runs disable LSAN under sandbox ptrace; CI retains its normal
full sanitizer configuration.

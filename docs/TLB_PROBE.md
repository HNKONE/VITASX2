# EE TLB tag probe — 0.95.0

[0.96.0 adds a read-only page resolver](TLB_TRANSLATE.md) using the same
tag fields. TLBP keeps the contract below, including first-match selection.

The explicit EeTlb bank now accepts canonical `TLBP` (`42000008`). It searches
the 48 stored descriptors and writes the selected slot to Index. A miss writes
`80000000`; its low bits are a deterministic lab choice. No bank attached means
the CPU still stops Unsupported. Random and TLBWR remain unsupported.

| Input or field | Probe behavior |
| --- | --- |
| EntryHi | VPN2 in bits 31:13, ASID in bits 7:0; reserved 12:8 ignored |
| PageMask | Use bits 24:13 of each stored entry; ignore the staging mask |
| Global | Ignore ASID only when both stored EntryLo G bits are set |
| V, D, PFN, cache and SPR | Do not suppress a tag match or redirect memory |
| Unwritten lab slot | Its deterministic zero tag participates; `written` is diagnostic |
| Multiple matches | Lowest slot wins deterministically; hardware result is indeterminate |
| Other state | Preserve staging words, descriptors and transfer/indexed counters |

The probe counter advances once per executed TLBP. Malformed encodings stop
before mutation. Branch delay slots and annulment use the ordinary EE execution
path. MFC0 Index retains the established sign extension and upper-GPR behavior.
Reserved/illegal PageMask patterns retain raw field matching as a lab rule;
only the seven legal page sizes have architectural test coverage.

This extends the [descriptor bank](TLB_DESCRIPTORS.md). Address translation,
TLB exceptions, privilege enforcement and pipeline hazards remain future work.
Memory operations still use the existing flat RAM/MMIO/scratchpad bus. The
unchanged SDK sample itself does not execute TLBP; its startup and exit evidence
must not be described as a native translated-memory boot.

## Verification

The standalone suite covers all 48 slots, all 256 ASIDs, both Global bits,
every 8-KiB VPN in all seven legal page pairs, adjacent misses, staging versus
stored masks, reserved fields, invalid/SPR descriptors, replacement, duplicate
tags, canonical decoding, retirement, delay slots, annulment and partitioning.

A second test first completes the original PS2SDK Hello World with the proven
Vita lifecycle policies. It copies the resulting 48 guest-written descriptors
and executes MTC0/TLBP/MFC0 guest sequences for 720 boundary/ASID queries with
budgets 1, 7 and 4096. An independent division/range oracle supplies indices.
The original terminal CPU, all descriptor words and full-VRAM checksum are
preserved. Reload must install a new unprobed bank. Both suites are mandatory
in CI; the SDK suite is required whenever the SDK fixture is configured.

0.94.0 is [accepted on Vita](../builds/validation-0.94.0.md), including real
KExit(0), both wakes, 48 TLB writes and the second framebuffer. This is a host
development step with `publish=false`; it requests no new device test.

## Primary references and implementation choice

[SCEI EE Core Instruction Set Manual v6.0, April 2002](https://studylib.net/doc/28989088/ee-insns),
page 337 (TLBP), specifies the tag, stored mask and ASID/Global comparison.
The implementation uses explicit integer fields in the same units; it does
not copy the differently arranged temporary `EntryHi32` bit-field union in
the pinned interpreter's TLBP body.

PCSX2 commit `c83f7bd88f27f10f865942d2fc38cc7695f250c5`:
[R5900.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/R5900.h)
defines EntryHi and stored PageMask fields;
[COP0.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/COP0.cpp)
provides the existing descriptor normalization, first-slot selection and
deterministic miss convention. Its mapping routines are not introduced here.

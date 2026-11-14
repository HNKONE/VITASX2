# EE TLB page resolver — 0.96.0

[0.97.0 connects the resolver to explicit CPU MMU execution](EE_MMU.md).
The read-only resolver API below retains its original contract.

`EeTlb::translate(address, access)` resolves an ordinary mapped page without
accessing memory or changing CPU/TLB state. Read, Write and Fetch are explicit
access types. The current ASID comes from the low byte of staging EntryHi;
each stored descriptor supplies its own page mask and Global bits.

| Result | Meaning |
| --- | --- |
| Mapped | Unique supported tag, selected half valid and writable if needed |
| Miss | No matching tag |
| Invalid | Selected even/odd EntryLo has V=0 |
| Modified | Write to a valid selected half with D=0 |
| MultipleMatch | More than one matching tag; no physical access is allowed |
| Unsupported | Illegal access selector/page mask, or SPR mapping |

Mapped results include the physical address, slot, page size, cache mode,
even/odd half and number of contiguous bytes remaining in that single page.
Every other result has zero physical address and zero contiguous bytes.
Physical address zero is valid when and only when the status is Mapped.
The caller must split spans at the returned page boundary; this helper does
not authorize an access that crosses into another page.

Seven legal sizes are supported, 4 KiB through 16 MiB in factors of four.
The page-size bit chooses EntryLo0/1, low PFN alignment bits are discarded,
and the original byte offset is preserved. Stored reserved bits do not
contribute to the address. V is checked before D; reads and instruction
fetches do not require D. Cache modes report the normalization already
performed by TLBWI; no cache or UCAB behavior is simulated.

Tag matching shares the [TLBP](TLB_PROBE.md) field decoder. TLBP retains its
historical deterministic first-match lab result, while translation rejects
ambiguous tags because hardware does not define them. Unwritten slots have
the established zero lab descriptors; `written` is diagnostic, not a hidden
validity flag. No lookup result is cached, so ASID and indexed writes take
effect immediately. Staging registers, descriptors and counters stay intact.

## Integration boundary

CPU memory/fetch, DMA and HLE still use their existing bus contracts. This
helper deliberately does not choose direct segments, apply privilege/ERL
rules, deliver exceptions or modify BadVAddr/Context/EntryHi. SPR has a
separate fixed-size mapping contract and rejects here instead of becoming
RAM. Connecting these results to CPU access and exception entry is the next
step. The unchanged SDK does not run with native translated memory yet.

There is no new Vita test or published development VPK. The last accepted
device build remains [0.94.0](../builds/validation-0.94.0.md).

## Automatic coverage

The standalone suite tests both PFNs at seven sizes, physical zero/top
boundaries, ASID/Global, V/D precedence, cache attributes, reserved fields,
illegal masks, SPR, overlap rejection, replacement and read-only state.
Its expected PFN alignment uses division instead of the production bit mask.

The SDK suite completes the original Hello World, copies its 48 real
guest-written descriptors and checks 3024 boundary/access/ASID combinations
against a separate range/division oracle. It verifies all result fields,
query immutability, terminal process stability, reload, IOP counts and the
same full-VRAM checksum. Neither oracle calls production tag matching.
Both suites are required in CI alongside all earlier tests and full SDK proof.

## Primary references

[SCEI EE Core User's Manual v6.0](https://docs.alexrp.com/mips/ee.pdf),
sections 3.2 (PageMask/EntryLo), 4.2.6–4.2.8 and 5.2.2–5.2.4 describe
page selection, address construction and access-result distinctions.
The implementation returns classifications; architectural exception delivery
is not inferred from a successful helper result.

PCSX2 `c83f7bd88f27f10f865942d2fc38cc7695f250c5`:
[R5900.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/R5900.h)
defines PFN/cache/flag fields;
[COP0.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/COP0.cpp)
provides the existing stored-PFN alignment and mapped-page layout.

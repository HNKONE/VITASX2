# Native TLBR scratchpad readback — 0.99.0 development

## Problem and resulting behavior

A native guest could access scratchpad through its TLB mapping in 0.98,
but reading that mapping with TLBR lost EntryLo0 bit 31 (S). If the guest
changed Dirty and executed TLBWI, it installed an ordinary physical mapping.
A subsequent store could reach RAM instead of the separate scratch array.

Native CPU TLBR now uses `EeTlb::read_indexed_native`. It keeps S in
EntryLo0, clears reserved bit 31 in EntryLo1, and preserves the existing
PageMask/EntryHi, shared Global and observer-counter behavior. A real guest
can execute TLBP, TLBR, MFC0/ORI/MTC0, TLBWI and then read/write scratchpad.
A Modified handler can perform that sequence and ERET to retry the original
store, including a fault in a branch delay slot.

| Readback field | Native TLBR | Historical descriptor lab |
| --- | --- | --- |
| EntryLo0 allowed bits | 31, 25:1, reconstructed G | 25:1, reconstructed G |
| EntryLo1 allowed bits | 25:1, reconstructed G | 31, 25:1, reconstructed G |
| PageMask | Bits 24:13 | Unchanged |
| EntryHi | Clear stored PageMask coverage and reserved 12:8 | Unchanged |
| Global | Both stored G bits must be set; expose result in both halves | Unchanged |
| Index | Low six bits select one of 48 slots; preserve staging Index | Unchanged |
| Invalid index | Unsupported before bank mutation | Unchanged |
| Successful TLBR | One indexed-read increment; no explicit-transfer increments | Unchanged |

The older public `read_indexed()` and flat/SDK HLE CPU path retain their
pinned raw descriptor contract. Native mode selects the new readback path
explicitly. No bus translation is enabled by reading a descriptor. Storage,
TLBP, ASID, PFN/cache normalization and exception timing are not expanded by
this fix; the 0.98 native SPR resolver continues to ignore PFN/cache fields.
A TLBR read/write round trip preserves translation for supported ordinary
and SPR descriptors, including Invalid and clean permissions.

## Reproduction and checks

The new `native_tlb` CTest contains 16 groups. Before the fix it passes only
7/16, including failures of the actual guest store and guest exception repair.
After the fix it passes 16/16. The [versioned before/after outputs](../builds/validation-0.99.0.md) retain this
negative control; a bit-mask assertion alone would not establish correct CPU
behavior or protection of physical RAM.

Coverage includes all 48 slots, four Global combinations, seven ordinary
page sizes, reserved register bits, sign extension with upper GPR preservation,
unwritten/invalid slots, canonical encoding, delay/annul slots and execution
budgets 1/2/7/64. Fault handlers use the descriptor they read, not hard-coded
replacement EntryLo values. The original SDK integration also reads/writes an
independent copy of its actual guest-installed SPR entry and verifies the
last scratch byte still resolves without changing the exited source session.

The mandatory checker now requires this CTest. Future milestone publication
requires successful native_tlb and scratchpad_mmu XML records and at least
118 executed tests, alongside the earlier native guest/SDK/package gates.

## Primary source and compatibility boundary

[SCEI EE Core User's Manual v6.0](https://docs.alexrp.com/mips/ee.pdf),
section 3.2, EntryLo0/EntryLo1 register layouts on page 65, places S in
EntryLo0 bit 31 and reserves that bit in EntryLo1. Sections 5.2.4 and 5.2.5
identify the scratchpad selector and descriptor restrictions.

The historical raw masks came from pinned PCSX2
[COP0.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/COP0.cpp).
Those particular TLBR masks clear S in Lo0 and allow bit 31 in Lo1. They
remain frozen for the old inspection profile, but are inappropriate for the
new native scratchpad read/modify/write operation. The native path follows
the documented register layout and the executable guest regression instead.
Stored cache-mode normalization remains the established lab policy; this fix
does not claim full hardware cache readback or timing fidelity.

## Device status

The 0.97 Vita diagnostic was accepted on 2026-11-15. Its program and expected
113 instructions / four faults / four TLBWI / XOR=365cfa98 remain unchanged.
This version is an automated intermediate fix: publication is disabled,
CI still builds/verifies the Vita package, and no new Vita test is requested.
Random/TLBWR, SPR instruction fetch, caches, timing and BIOS/game compatibility
remain outside this increment.

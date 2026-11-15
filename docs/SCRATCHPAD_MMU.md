# Native EE scratchpad data translation — 0.98.0 development

The 0.97 Vita diagnostic has passed on hardware. This intermediate version
adds native CPU **data** access to the existing separate 16 KiB scratch array.
It retains that diagnostic and does not request another physical Vita test.
Candidate publication is disabled; CI still compiles the Vita package.

`EeTlb::translate_native` is a read-only resolver used by the native CPU.
`translate` and TLBP retain the older raw descriptor-inspection contracts,
including Unsupported SPR in `translate`. No SDK HLE profile is switched to
native execution by this change. Native instruction fetch from SPR remains
explicitly Unsupported; it neither executes scratch bytes nor invents a fault.

| Native SPR property | Implemented behavior |
| --- | --- |
| EntryLo0.S | Select a distinct Scratchpad target, never an ordinary PFN |
| Virtual window | EntryHi identifies a 16 KiB aligned virtual address |
| Offset | Low 14 bits of VA, contiguous length to the end of the array |
| PageMask | Zero required; nonzero selected layouts are Unsupported |
| V/D | Both halves must agree; invalid-dirty layouts are Unsupported |
| Permissions | Invalid before Modified; clean valid data can be read |
| ASID/Global | Current ASID must match unless both Global bits are set |
| PFN/cache | Ignored for SPR data; effective uncached attribute is 2 |
| Overlapping entries | MultipleMatch; CPU stops Unsupported |
| Ordinary high PFN | Existing physical bus rejection remains in force |
| CPU privilege/alignment | Existing checks run before translation |

A successful SPR result has an explicit target and `scratch_offset`;
`physical` remains zero. Only that result can enter the CPU's host scratch
view. Ordinary mapped physical addresses cannot become scratch aliases.
The complete access span is checked before any memory operation. Existing
scalar/COP1, quadword and merge instructions then use the same byte-lane
implementation as the accepted flat scratch API. Native TLB faults retain
the original effective VA, EPC/BD and common/refill vector rules.

Raw descriptor storage retains its established PCSX2 cache normalization,
including C=3 for stored SPR words; native SPR resolution ignores those C
fields and exposes the effective uncached attribute. In 0.98, TLBR and TLBP still use the prior descriptor lab.
[0.99 adds native TLBR readback](NATIVE_TLBR.md) with EntryLo0.S preserved;
the historical flat APIs keep their earlier masks. This is not a complete
hardware MMU. Cache
coherency, SPR instruction fetching, DMA arbitration, TLBWR/Random, timing,
level-2 faults and BIOS/game compatibility remain outside this increment.

## Verification

Mandatory `scratchpad_mmu` tests cover every byte of four aligned windows,
all 256 ASIDs, both Global bits, V/D combinations, invalid layouts, ambiguity,
adjacent ordinary pages and exact boundaries. CPU coverage includes all 23
memory-operation families, fault atomicity, branch-delay EPC/BD, alignment,
shared aliases, live remapping, a real guest MTC0/TLBWI setup and a guest
Modified handler that repairs the entry and uses ERET to retry the same store.

The original SDK integration also resolves its actual guest-written SPR
entry, independently asserting EntryHi=70000000, PageMask=0 and both flags.
Its old 3024 descriptor queries and complete HLE lifecycle remain required.
Both host profiles run the full regression suite and independent SDK memory,
VRAM and viewport qualification. The unchanged native lab must still emit
113 instructions / four faults / four TLBWI / XOR=365cfa98.

## Primary sources and address encoding

[SCEI EE Core User's Manual v6.0](https://docs.alexrp.com/mips/ee.pdf),
sections 5.2.5 and 6.4, defines SPR size, alignment, mask, PFN/cache and V/D
restrictions. Its 6.4.3 sample's VA shift notation is ambiguous when read as
an entire address-register operation. The implemented EntryHi encoding is
cross-checked against executable open-source initialization:

- [PS2SDK kernelTLB](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/src/tlbfunc.c)
  starts with `{0, 0x70000000, 0x80000007, 7}`. The unchanged pinned compiled
  SDK actually produces that entry, with existing stored cache normalization.
- PCSX2 pinned commit `c83f7bd88f27f10f865942d2fc38cc7695f250c5`:
  [R5900.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/R5900.h)
  reconstructs VPN2 in its original address bit positions;
  [COP0.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/COP0.cpp)
  maps the SPR buffer from that address. A whole-register VA>>1 transform
  would map the SDK's real entry to the wrong virtual window and is not used.

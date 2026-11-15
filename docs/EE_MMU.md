# Native EE MMU execution on Vita — 0.97.0

The CPU now has an explicit native MMU execution profile. It uses the
[0.96.0 page resolver](TLB_TRANSLATE.md) for instruction fetch and supported
data instructions. The host/DMA/HLE flat access APIs keep their prior purpose;
translated physical addresses never pass through SDK virtual RAM aliases.
This is a bounded MMU/exception lab, not a BIOS or game compatibility claim.

## CPU contract

`set_native_mmu(true)` requires an attached EeTlb bank and no HLE bootstrap.
Attaching a bootstrap or detaching the bank later stops native execution
Unsupported. Reset disables native mode, clears Context and detaches the
CPU bank without altering its external owner. The default CPU/SDK profile
remains flat. `instruction_word` observes the selected CPU instruction view
without raising exceptions or changing registers/counters.

| Virtual region/state | Native guest behavior |
| --- | --- |
| User space below 80000000 | TLB mapping; direct physical while ERL is set |
| Kernel kseg0/kseg1 | Direct physical address masked to 29 bits |
| c0000000..dfffffff | Supervisor/kernel TLB space |
| e0000000..ffffffff | Kernel TLB space |
| Forbidden user/supervisor segment | AdEL/AdES before translation |
| Missing/invalid/clean page | TLBL/TLBS refill, Invalid, or Modified |
| Physical bus unavailable/read-only | IBE/DBE; no virtual alias fallback |
| SPR/illegal mask/duplicate tag/reserved KSU | Explicit Unsupported |

EXL/ERL select kernel privilege. Scalar alignment is checked before lookup;
LQ/SQ retain EE align-down and merge operations retain their existing lanes.
Data accesses resolve the whole aligned operation before effects. Existing
MMIO command and GIF/DMA rollback rules operate on the resulting physical
bus address. Fetch reads only installed RAM/ROM, never command registers or
HLE gates. Physical addresses above 1fffffff cannot become legacy SDK,
scratchpad or HLE aliases. DMA source/destination fields remain physical.

Faults record EPC/BD and BadVAddr, update Context.BadVPN2 and EntryHi.VPN2
while preserving PTEBase/ASID, and enter refill or common vectors according
to BEV and nested EXL. Nested entry preserves architectural EPC/BD. Native
MFC0/MTC0 Context expose read-only BadVPN2 and writable PTEBase. COP0 without
kernel privilege or CU0 raises unusable with CE=0. The existing limited
ERL vector-entry guard remains: level-2 exception delivery is not added.
The lab counts fetched faulting data instructions, but not unfetched faults;
its optional clock remains one virtual cycle per counted instruction.

The historical 0.97 mode does not add caches, UCAB timing, SPR translation, Random/TLBWR,
hardware hazards, a page-table walker, a BIOS kernel or an asynchronous bus.
For aligned-down/merge diagnostics, the original effective address remains
the recorded fault address. Public read/write/copy APIs are flat observers
and physical DMA/HLE helpers, not guest virtual accesses in this profile.

## Original shared diagnostic

The production host/Vita lab is an original encoded EE program, not an ELF
compatibility fixture. It starts in direct kseg0 and performs its own Context,
PageMask, EntryHi/EntryLo and indexed TLB writes. An even virtual page maps
to physical 00200000; the odd page maps to 00300000. It stores and reloads
12345678 and 2468ace0, calls a function through virtual 00600000 and computes
their XOR 365cfa98 through real JR/JALR delay slots.

The guest then protects an even page, attempts an unmapped load, invalidates
an odd page and performs an unmapped store in a branch delay slot. Guest
instructions at the real refill/common vectors collect Cause/BadVAddr,
advance EPC by four or eight according to BD and execute ERET. No HLE syscall,
host PC/count substitution, synthetic success or host exception repair is used.
Only the terminal verifier knows the expected results.

Expected terminal evidence:

| Field | Value |
| --- | --- |
| Stop / counted instructions | BREAK / 113 |
| Guest TLBWI / exception events | 4 / 4 |
| Even / odd / translated-code XOR | 12345678 / 2468ace0 / 365cfa98 |
| Last BadVAddr / Context | 01200000 / aa809000 |
| Handler cause union | ffffffff8000000c |
| HLE | absent |

Vita runs 32-attempt chunks with SELECT cancellation, OS yields and a 4096
attempt cap. Replaying starts a fresh bank/process fixture. Optional SDK HLE
and compiled ELF controls remain separate; the unchanged SDK does not use
the native mode. Device time is diagnostic and is not game FPS.

## Checks and handoff

The mandatory native suite covers selected load/store families, translated
fetch, physical MMIO, physical DMA, ROM protections, privileges, address and
TLB fault precedence, BEV/nesting/BD, guest refill-and-retry, observation,
ASID fault updates, HLE exclusion, reset and partition/clock equivalence.
Debug and Release must emit the identical canonical native record in their
CTest XML. The ordinary-Git publisher checks it against expected values,
alongside every earlier test, complete independent SDK/VRAM/viewport proof,
package CRC/SFO/ELF bytes and the branch-head lease before writing builds.

Install builds/VITASX2-0.97.0.vpk and launch. Expect NATIVE MMU PASS and the
values above. The original test requested a photo and test-0.97.0.log. CROSS full
diagnostics are optional. R+RIGHT repeats this lab; R+LEFT starts the previous
SDK HLE example; LEFT starts the compiled color ELF; START exits. No BIOS,
external ELF or extra plugin is required. Physical verification was accepted
on 2026-11-15: all displayed values and CP0 state match the supplied
[device log](../builds/device-test-0.97.0.log), including 113 instructions,
four faults, four TLBWI and XOR=365cfa98 (4432 us on the reported device).
No repeat of the 0.97 diagnostic is required.

The subsequent 0.98 development adds [native scratchpad data mapping](SCRATCHPAD_MMU.md);
the diagnostic and its canonical native proof remain unchanged.
[0.99 fixes native TLBR scratchpad readback](NATIVE_TLBR.md), allowing guest
permission updates without losing the scratchpad target.
[0.100 adds native Random/Wired and TLBWR](TLB_RANDOM.md) in the existing
one-virtual-cycle-per-counted-instruction model, with real guest refill/ERET.

## Primary references

[SCEI EE Core User's Manual v6.0](https://docs.alexrp.com/mips/ee.pdf),
sections 3.2, 4.1–4.2 and 5.1–5.2 define Context/EntryHi, privilege regions,
fault classification and vector/EPC rules. The selected implementation omits
the hardware timing and level-2 mechanisms listed above.

The descriptor/address layout remains pinned to PCSX2
`c83f7bd88f27f10f865942d2fc38cc7695f250c5`:
[R5900.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/R5900.h)
and [COP0.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/COP0.cpp).

# Indexed TLB descriptor lab — 0.92.0

Historical 0.92.0 contract. [0.95.0 adds TLBP](TLB_PROBE.md) to the
explicit bank; Random/TLBWR and address translation remain unsupported.
The Vita lifecycle is [accepted at 0.94.0](../builds/validation-0.94.0.md).

The unchanged SDK now executes its own installed SetTLBEntry handler, writes
all 48 descriptors, and returns from InitTLB in an explicit descriptor profile.
The next real blocker is KExit(0), syscall 4. No successful process exit is
invented. The profile is host-only and milestone publication remains disabled;
the [accepted Vita 0.90.0](../builds/validation-0.90.0.md) needs no repeat test.

This is descriptor storage, not address translation. RAM aliases, scratchpad,
MMIO and instruction fetch still use the existing flat lab bus. TLB misses,
invalid/modified exceptions, refill vectors, ASID lookup, Random and random
replacement are outside this step. Do not use a completed InitTLB call as
evidence of translated program, BIOS or game compatibility.

## Explicit contract

Cpu::attach_tlb installs an EeTlb bank. Without it, the new register transfers
and indexed operations retain their original Unsupported result. Cpu::reset
detaches the bank without altering an externally held instance. The optional
SdkSession::Tlb::Descriptors argument creates a fresh bank after a successful
ELF load; the default remains Disabled. Vita uses the default. The clock and
descriptor profiles are independent choices.

| Operation | Selected behavior |
| --- | --- |
| MFC0/MTC0 | Raw 32-bit Index (0), EntryLo0 (2), EntryLo1 (3), PageMask (5), Wired (6), EntryHi (10) |
| MFC0 result | Sign-extended low 64 bits, upper 64 bits of GPR preserved; r0 unchanged |
| TLBWI 42000002 | Commit all four staging words to slot Index & 63, with cache-mode normalization |
| TLBR 42000001 | Read selected slot into staging registers with R5900/PCSX2 masks and shared Global bit |
| Slot 48–63 | Count the attempted instruction, stop Unsupported before changing bank state |
| Wired | Raw staging word; indexed writes may replace wired slots |
| TLBWR/TLBP/Random | Explicit Unsupported; no guessed random/probe algorithm |
| Unwritten slot | Deterministic zero lab descriptor; TLBR does not mark it written |

Only canonical instruction encodings are accepted. Successful indexed
operations count as normal EE instructions, including in delay slots; an
annulled likely-branch slot has no effect. The bank is global CPU state and
is not rolled back by HLE callback return or switched with an EE thread.
This allows the original guest kernel-work handler to change persistent
descriptors while the dispatcher restores the calling thread's GPRs/PC.

Cache-mode handling follows the pinned PCSX2 descriptor implementation:
SPR in EntryLo0 forces both halves to cached mode 3; otherwise modes 2, 3
and 7 are retained, with reserved modes converted to 2. Staging transfers
remain raw. TLBR emits PageMask bits 13–24, clears covered VPN/reserved bits,
clears the documented EntryLo reserved fields, and sets G only when both
stored halves have it. There is no cache simulation or mapping side effect.
The raw storage convention and invalid-index rejection are bounded lab
choices, not a complete hardware privilege/reserved-register model.

## Original SDK proof

The SDK previously copied its original tlbsrc blob to 80075000 and installed
its own handlers through SetSyscall. Handler 86 starts at 80075118. Its real
MTC0 sequence and TLBWI at 8007514c now execute normally; no host syscall 86
implementation, PC substitution or guest patch is added.

| Boundary | Counted instructions | Raw bank writes | Indexed writes |
| --- | ---: | ---: | ---: |
| Before first MTC0 Wired | 2612427 | 0 | 0 |
| First original TLBWI | 2612462 | 6 | 1 |
| Last original TLBWI | 2614023 | 242 | 48 |
| InitTLB returns to Exit+0x14 | 2614039 | 242 | 48 |
| KExit(0) syscall | 2614043 | 242 | 48 |

The ELF supplies 13 kernel, 18 default and 8 extended entries. The guest sets
Wired to 31 and initializes the remaining 9 invalid descriptors with distinct
E0000000 + (index << 13) tags. The qualifier decodes TLBInfo and all three
source tables directly from the unchanged ELF, independently normalizes each
descriptor, and compares all 48 slots. It also verifies the original opcode,
callback depth at TLBWI and the genuine InitTLB return delay slot.

Dispatcher calls/returns grow from 15 to 63: exactly 48 original SetTLBEntry
calls, all returned. The next syscall is the real KExit at 001078d4 with
a0=0, v1=4, one diagnostic syscall exception, cause 20 and no active callback.
Repeated run attempts leave that terminal state unchanged. Process exit and
worker teardown need a separate contract.

The earlier two timer wakes, idle cycles 4423638035 and second-frame VRAM
a0a1acbc are preserved. Total virtual EE cycles are 4426252078, equal to
instructions plus idle cycles; they are not host wall time. Full VRAM is
compared with the independent second-message reference from 0.91.0.

## Automated evidence

108 CTests run in Release and Debug ASan/UBSan. Nineteen descriptor groups
exercise transfers, sign extension, every slot, invalid/malformed operations,
cache-mode pairs, SPR/global/read masks, branch slots, flat-bus isolation and
reset. Twenty-four original-SDK checks cover budgets 1/7/4096, complete table,
register/GPR/VRAM equality, real write boundaries, terminal stability,
transactional rejected reload, successful reload and attachment ownership.
All 187 earlier canonical SDK reports remain unchanged, including the
explicit idle-only profile's earlier CP0 Wired blocker. CI exports the five
new sdk-tlb.json reports and complete sdk-tlb.json.vram.bin.

## Primary references

PCSX2 commit c83f7bd88f27f10f865942d2fc38cc7695f250c5:
[COP0.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/COP0.cpp)
(WriteTLB, TLBR/TLBWI, raw transfers) and
[R5900.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/R5900.h)
(register bit fields and cache modes). The mapping routines in PCSX2 are
explicitly not implemented by this storage lab.

PS2SDK commit 631461f08e9586d31972b9a88a4b1b11a93e1026:
[tlbfunc.c](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/src/tlbfunc.c),
blob c80fc7bb7b601e556dd558438c636e1e7bc98f8e, and
[tlbsrc.c](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/src/tlbsrc/src/tlbsrc.c),
blob 2e11fc8350a5927b508dc82bf665cb4ada233de5. SDK source, loadable-image
fingerprint and all bundled bytes remain pinned and unchanged.

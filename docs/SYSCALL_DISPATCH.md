Historical 0.67.0 baseline; the INTC12 blocker below is resolved by
[0.68.0 INTC12_DISPATCH](INTC12_DISPATCH.md).

# 0.67.0 development: guest syscall handlers

This stage extends the explicitly enabled root bootstrap HLE profile. It
does not publish a physical Vita candidate. The normal Vita/host ELF path
retains native syscall exceptions; use --qualify-bootstrap for this profile.

## Registration and execution contract

SetSyscall (116) now installs, replaces or removes a handler in a 256-entry
process table. A root must already exist. Address zero removes an override;
successful updates return zero while preserving the independent upper64
bits of v0. Overrides take precedence over native HLE services and removal
restores the native lookup. SetSyscall itself cannot be overridden.

Entry addresses must be aligned, file-backed executable ELF bytes (including
direct KSEG0/KSEG1 aliases), or the explicit SDK kernel work window
00070000..0008ffff. Work entries that overlap a loaded non-executable segment
reject. The CPU executes those functions through its ordinary instruction
decoder and RAM mappings. No host copy routine substitutes for guest kCopy.
Special IDs outside the table, including INTC12 registration 300, reject
without changing the registry. Negative/interrupt-safe syscall variants are
not normalized into this selected unsigned table contract.

Each dispatch saves a bounded context capsule and assigns RA to a protected
HLE return address. The capsule contains all128 bits of every GPR, HI/LO,
COP1 registers/accumulator/control, SA and the selected CP0 state/Config.
The guest handler runs using the current guest stack and arguments. A real
JR and delay slot reach the return instruction, which restores the capsule
and the post-syscall PC pair, keeping only the handler's scalar v0 low64
result. Memory, devices, timer progress and registry updates persist.

The return address 1fff0000 contains exactly one immutable MIPS SYSCALL
instruction with a private immediate. It is an explicit HLE instruction
source, not a BIOS image or a patched guest opcode. Adjacent addresses are
unmapped. Data access is read-only; plain RAM copy/zero APIs cannot alter it.
The instruction observer uses the same RAM/ROM/HLE sources without touching
MMIO, so the return appears as a fetched/counted instruction in traces.

Nested custom handlers use up to four capsules. Selected native HLE calls
may also be made from a handler. An unarmed, forged or delay-slot return
cannot pop a capsule. A new CPU exception inside the handler prevents its
later return from hiding that event. Unsupported instructions, unknown
services, cancellation and instruction budgets retain their normal stops.
Normal custom dispatch remains disabled in Vector mode and existing EXL/ERL.
The HLE return restores its saved CP0 context if no new exception occurred;
this is a selected calling convention, not native BIOS trap/scheduler code.

Accepted ELF reloads/reset detach the process table and gate; rejected loads
preserve them. New bootstrap sessions start with an empty table. There is no
automatic timer interrupt handler bridge yet, which is why ID300 stops.

## SDK evidence

The official unmodified PS2DEV v2.0.0 Hello World now reaches14797 counted
instructions. It has completed six table updates and seven guest handler
calls/returns with peak depth one. Its guest kCopy transfers two original
SDK blocks into the work area. The copied entry-address function then runs
from80076000 and returns the alarm/release handler addresses.

The final table contains IDs90,91,252,253,254,255. The next call is
SetSyscall(300,80076478), the special timer3/INTC12 registration. It produces
the ordinary syscall exception at0010788c. The earlier stop had the same
syscall PC but arguments90/00107838 and only11395 instructions; that earlier
registration now succeeds. The program has not reached main.

CI independently reconstructs the work area from the ELF's srcfile/eenull
symbols, size words and original PT_LOAD data. Its FNV-1a32 checksum must
match actual guest RAM (b962f3d4). Original block sizes and SHA256 hashes are
also retained in provenance. The script does not patch guest RAM, opcodes or
PC; the normal emulator dispatch/gate performs the new control transfers.
The raw SetupThread baseline stays11349 instructions.

The calling sequence and table conventions were checked against pinned
PS2SDK [alarm.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/alarm.c),
[setup.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/setup.c),
[setup_syscalls.S](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/setup_syscalls.S),
[srcfile.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/srcfile/src/srcfile.c)
and [Play! PS2OS.cpp](https://github.com/jpd002/Play-/blob/1f27232772e484bfb79364b751b84f41f4c87481/Source/ee/PS2OS.cpp).
The actual release archive/source hashes and executable disassembly remain
the qualification authority. The context/gate implementation is original
code for this narrower HLE ABI, not a copied BIOS or a claim of full kernel
compatibility.

## Verification and next work

35 new dispatch groups cover table bounds, validation/aliases, replacement,
unregistration, context lanes, guest execution, nested calls, the fixed depth
limit, immutable/forged gates, CP0 guards, faults, cancellation, run/step/budget
equivalence, actual RAM copying/execution, reset and reload ownership. Four
black-box gate checks bring qualification coverage to26 checks. The complete
suite configures80 CTest cases and runs in Debug ASan/UBSan and Release.

Next work is the explicit INTC12 handler installation and interrupt-return
contract required by SDK alarm setup, then the remaining startup services.
Timing is still the instruction-clock lab from0.66.0; BIOS, IOP modules,
multi-thread scheduling and games remain outside this milestone.

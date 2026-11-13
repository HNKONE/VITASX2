Historical 0.69.0 baseline; the CreateSema blocker below is resolved by
[0.70.0 SEMAPHORES](SEMAPHORES.md).

# 0.69.0 development: selected INTC handler lists

The opt-in root-bootstrap HLE profile now implements AddIntcHandler2 (16),
RemoveIntcHandler (17), EnableIntc (20) and DisableIntc (21). It also selects
the pinned SDK's negative interrupt-safe mask IDs -26 and -27 explicitly.
Other negative calls are not normalized into the unsigned syscall table.
Custom SetSyscall overrides retain precedence over ordinary positive HLE IDs.
A root is required; raw ELF/Vector execution keeps native exception behavior.

## Registry and mask contract

The process owns a fixed32-slot global queue. Each record has a positive ID,
cause, validated executable/work-window entry, opaque32-bit argument and the
registering caller's GP. IDs increase monotonically for the process lifetime;
freed storage can be reused, but retired IDs cannot refer to new callbacks.
The selected ID space ends at signed32 max rather than wrapping. This is a
bounded HLE resource limit, not a statement of native BIOS capacity.

Causes0..14 are selected except12, which remains reserved for the separate
SetSyscall(300) kernel handler from0.68.0. A next argument of0 inserts at the
front, -1 appends, and a positive existing ID inserts before that global queue
entry, including one belonging to another cause. Null/misaligned/non-executable
callbacks, reserved/invalid causes, unknown anchors and full capacity return
sign-extended -1 without changing the registry or consuming an ID. Success
returns the new handle. Removal requires a matching cause and live handle;
success returns the number of handlers remaining for that cause, failure -1.
All scalar results preserve the EE's independent upper64 v0 lane.

Mask services accept causes0..14 including the special source12. They return
1 if the enable state changes, 0 if it already matches, or -1 for an invalid
cause. They use the existing toggle-on-write I_MASK bus exactly once when a
change is needed. Other mask bits and all pending status bits are retained.
They do not synthesize peripheral events or enable CPU Status bits. An HLE
mask update that activates a pending line yields the CPU's fast run loop
before the next guest instruction, also when no instruction-clock device is
attached.

## Callback dispatch

The dispatcher continues to accept only a single enabled pending source,
with IE/EIE/IM2 set, EXL/ERL clear and no active interrupt capsule. A selected
general source must have a registered callback; unknown or mixed enabled
sources retain native traps without acknowledgement. Source12 keeps its
separate registration, calling convention and diagnostic counters.

A known general source snapshots the ordered IDs matching its cause, saves
the complete interrupted context and acknowledges only that I_STAT bit.
Entry fetches/counts no instruction and advances no timer cycle. The existing
immutable IRQ return gate at1fff0010 separates ordinary guest execution from
dispatch transitions. The callback receives cause in a0, the sign-extended
registered argument in a1 and captured GP. Each callback starts from the saved
interrupted register context with IE/KSU cleared, uses the current guest
stack, and returns through an actual JR/delay slot/gate sequence. A negative
signed32 callback result stops the chain; non-negative results continue it.
After the chain, all register lanes and the original PC/next-PC/delay-slot
triple are restored. Device, RAM and registry effects persist. Existing
syscall depth ownership, new-exception guards, budgets and cancellation apply.

In this selected ABI a2 is explicitly null: no native BIOS saved-register
frame is supplied. The SDK header names that third parameter addr and timer.c
can forward it to scheduled timer callbacks. Code needing that native frame,
user-mode alarm callback continuation or a native IRQ dispatcher is outside
this stage. A callback that ignores addr can execute normally; a successful
registration is not evidence that arbitrary SDK callbacks are compatible.

The queue snapshot is bounded to32 IDs. New handlers wait until the next IRQ;
a handler removed before its turn is skipped, including remove/reallocate
cases. A running handler may remove itself and still return. These mutation
rules are explicit HLE semantics, not a claim about every BIOS implementation.
CPU reset/accepted reload detach process ownership and start clean registries;
rejected reloads preserve both the queue and any outstanding capsule.

## Evidence and validation

The conventions were checked against the SHA256-pinned PS2DEV v2.0.0 archive,
PS2SDK [kernel.h](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/include/kernel.h),
[syscallnr.h](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/include/syscallnr.h),
[timer.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/timer.c)
and the registration, queue and mask conventions in pinned
[Play! PS2OS.cpp](https://github.com/jpd002/Play-/blob/1f27232772e484bfb79364b751b84f41f4c87481/Source/ee/PS2OS.cpp).
The implementation is original code for the narrower ABI described above.

The unchanged official Hello World now completes InitTimer: one INTC11 handler
at001094c0, GP0012a270, I_MASK00000800, and timer2 mode00000382. The next actual
stop is CreateSema (64) at00105874 in InitThread after19429 counted instructions
and23 handled HLE calls. It remains before main. Status at the stop is00000012;
CPU interrupt enables are not all set, and the sample reports zero IRQs. The
raw SetupThread baseline remains11349. Original SDK kCopy work RAM still
matches independently reconstructed original ELF blobs, FNV-1a32 b962f3d4.
No actual SDK guest, opcode or PC patch is used.

44 new groups cover resource/validation boundaries, ordering and cross-cause
anchors, stale handles, masks, live timer2 IRQ delivery, callback ABI/context,
negative chain returns, guest queue mutation, nested syscalls, native fallbacks,
fast-loop polling, faults, delay slots and lifecycle. Four new black-box
qualification checks bring that coverage to34; the full suite has82 CTest cases.
GitHub CI runs Debug ASan/UBSan, Release, unchanged SDK qualification and Vita
cross-build/package checks. Candidate publication stays false and no physical
Vita retest is requested for this intermediate source stage.

Next work is the root semaphore/thread startup contract required by CreateSema.
Native saved-register frames, multiple simultaneous IRQ sources, external-clock
alarm timing, BIOS boot, IOP modules, scheduling and games remain unimplemented.

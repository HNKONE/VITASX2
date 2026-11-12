Historical 0.68.0 baseline; general INTC handler lists and the INTC11 blocker
are covered by [0.69.0 INTC_HANDLERS](INTC_HANDLERS.md).

# 0.68.0 development: selected INTC12 HLE dispatcher

The explicit root-bootstrap profile now accepts SetSyscall(116) with ID 300
(0x12c). PS2SDK uses this special ID to replace the timer3/INTC12 handler;
it is not a 257th or aliased ordinary syscall slot. A live root is required.
Zero removes the override, replacement is explicit, and validation uses the
same aligned file-backed executable/KSEG aliases or 00070000..0008ffff work
window as ordinary callbacks. Invalid changes preserve the old registration.
The scalar result is zero with the independent upper64 v0 lane preserved.
Separate report fields count this registry's updates and interrupt entries.

## Entry and return

The HLE dispatcher is used only in diagnostic Stop mode, with a root and
validated callback, IE/EIE/IM2 enabled and EXL/ERL clear. The complete set of
enabled pending INTC bits must be exactly bit12. Other or mixed sources,
missing registrations, Vector mode and re-enabled nested interrupts retain
the existing native exception behavior. Masked pending bits are preserved.

Entry captures a single bounded interrupt capsule before clearing I_STAT bit12.
The timer's own W1C flags remain the guest's responsibility. No instruction
is fetched/counted and no timer cycle is advanced on this entry boundary.
All128 bits of every GPR, both HI/LO lanes, COP1 state, SA, selected CP0 and
Config, the exception diagnostic and exact PC/next-PC/delay-slot triple are
saved. The callback uses the current guest stack and arguments. IE and KSU
are cleared for this selected kernel HLE calling convention. EIE is retained.
The dispatcher does not synthesize a native BIOS trap or CP0 exception event;
its own entry/return counters make the interception explicit.

RA receives 1fff0010, a separate immutable SYSCALL instruction with private
immediate. The handler executes through the normal EE decoder, including JR
and its delay slot. Returning through this gate restores the entire capsule,
including v0; an interrupt has no scalar return value to the interrupted code.
Memory, device activity, timer progress and registry updates persist. The
interrupted delay slot resumes with its exact previously computed target.
The gate appears in instruction observations/traces and consumes one normal
instruction/clock tick. Adjacent bytes remain unmapped; RAM write/copy/zero
operations cannot modify it. Existing syscall gate 1fff0000 is unchanged.

One interrupt capsule can suspend an existing bounded syscall invocation.
The handler can call native HLE services or additional guest syscall handlers
within the existing four-frame limit. Return gates enforce the entry depth:
an IRQ cannot pop the interrupted syscall capsule, and an IRQ return cannot
skip a nested syscall. Unarmed, copied-opcode or delay-slot returns reject.
A new CPU exception prevents return from erasing the fault. Unknown services,
unsupported instructions, instruction limits and cancellation retain their
ordinary stops. Accepted reload/reset detach the registry and gate; rejected
reloads preserve them.

## SDK evidence and remaining work

The unchanged official PS2DEV v2.0.0 Hello World now executes19276 counted
instructions. It completes special registration300 at80076478 and ordinary
registration8 at800766a4; the latter is only registered, not claimed to have
executed a user-mode alarm continuation. The ordinary table has seven updates
and eight completed guest calls. Guest kCopy's independent work-area checksum
remains b962f3d4. Raw execution still stops at SetupThread after11349 instructions.

The next actual stop is syscall16/AddIntcHandler2 at00109774, with cause11
and callback001094c0, called by InitTimer. main has not been reached. Reports
require zero interrupt entries, no timer writes, no INTC mask bits, and no
pixel writes for this SDK probe. Registering a copied alarm handler is not
proof that the SDK alarm system works.

The registration convention and handler return were checked against pinned
PS2SDK [alarm.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/alarm.c),
[srcfile.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/srcfile/src/srcfile.c),
[alarm handler](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/srcfile/src/alarm.c),
[dispatcher](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/srcfile/src/dispatch.s)
and kernel.h in the checksum-verified release archive. That header's
ExitHandler macro emits sync/ei before the C function's ordinary return;
no invented ExitHandler syscall is intercepted here. Implementation is
original code for this narrower HLE ABI, not copied BIOS/kernel code.

36 new groups cover registry validation, masks/status guards, full context,
delay slots, live timer3 delivery, nested calls and invalid gate/fault cases,
run/step/budget agreement and lifecycle. Four new black-box gate checks bring
qualification coverage to30 checks; the complete suite contains81 CTest cases.
The live timer test uses the existing instruction clock and selected CLK0
counter mode, not PS2 wall-clock or the SDK's external-clock alarm setup.

Next work is AddIntcHandler2 and the general INTC handler-list ABI required
by timer2 startup, followed by remaining startup services. Native exception
vectors, multiple registered callbacks, SDK user-mode alarm callbacks and
CLK3/hblank timing are not implemented by this dispatcher. BIOS, IOP modules,
thread scheduling and games remain outside the current executable milestone.
No physical Vita candidate is selected for this intermediate source branch.

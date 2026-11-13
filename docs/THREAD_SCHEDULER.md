# 0.71.0 development: selected cooperative EE threads

Historical SDK blocker:0.72.0 subsequently implements OSD configuration and
reaches BGEZAL/BAL in `_init`, before main. See [OSD_CONFIG](OSD_CONFIG.md).

The opt-in root-bootstrap HLE profile now creates, starts and switches actual
EE guest threads. The unchanged SDK's KernelTopThread executes through the
normal decoder, blocks in WaitSema and yields the CPU back to its root.
This is a cooperative HLE scheduling contract, not native BIOS dispatch or
an instruction/cycle-accurate implementation of kernel thread scheduling.

## Selected lifecycle

| SDK service | v1 ID | Contract |
| --- | ---: | --- |
| CreateThread | 32 | Validate a descriptor, reserve a stack, create a dormant record |
| DeleteThread | 33 | Delete an existing non-root dormant record |
| StartThread | 34 | Start/restart a dormant child with a fresh context and a0 argument |
| ExitThread | 35 | Make the current thread dormant and select another runnable thread |
| ChangeThreadPriority | 41 | Set priority0..127 and return its prior value |
| RotateThreadReadyQueue | 43 | Rotate the selected priority queue |
| GetThreadId | 47 | Return the current thread's identity |
| _iGetThreadId | -47 | The exact selected SDK negative query variant |

SetupThread creates the running root, ID1. There are8 fixed slots including
the root. Child handles are positive and monotonically increasing within a
process, without recycling retired IDs or wrapping the signed32 range.
Invalid descriptors, entries, priorities, stacks, IDs, states or capacity
return sign-extended -1; successful Create/Start/Delete return the child ID.
ChangeThreadPriority returns the previous priority and Rotate returns the
selected priority. Independent upper64 v0 lanes are preserved. Exit has no
returning caller. Custom positive syscall overrides retain precedence, except
for the private thread-return gate's internal exit operation.

CreateThread requires the complete36-byte aligned main-RAM descriptor. It
reads only entry(+4), stack base(+8), size(+12), GP(+16) and initial priority(+20).
The SDK's status/current-priority/attr/option fields are not treated as inputs.
Entry validation uses the existing executable/work-window rules. Stacks must
be aligned to16, have size at least0x2a0+32 and fit direct main RAM, including
KSEG aliases. A stack must lie in writable ELF BSS or above the loaded image.
Code/file data, descriptor overlap, the bootstrap argument object and all
existing root/child stack reservations are excluded. Dormant stacks remain
reserved until Delete. Neither Create nor Start clears guest stack memory or
writes a native kernel context structure into RAM.

Start prepares zeroed GPR/HI/LO/COP1/SA state with selected CP0/Config inherited
from its caller, SP/FP at stack top minus32, captured GP, sign-extended32-bit
a0 argument and a protected exit RA. Restart uses the initial priority and
fresh context. No guest instruction or PC is skipped to create this state.
The caller's post-syscall context and return value are saved before dispatch.

The immutable instruction at1fff0020 is a private thread-exit gate. An actual
guest JR and delay slot reach it; it is fetched, traced and counted normally.
It can exit a running child only, outside IRQ/custom-call capsules and delay
slots, with no new CPU exception. Root/unarmed/copied-opcode/delay-slot returns
cannot silently discard ownership. It is an HLE instruction source, not a
patched RAM opcode or a native BIOS epilogue. Adjacent bytes remain unmapped;
RAM copy/zero/write APIs cannot alter the gate. Reset/reload detach its owner.

## Selection, blocking and wakeup

Selection occurs at supported syscall boundaries and after deferred capsule
returns. Smaller priority values run first. A running thread retains an equal-
priority CPU until it blocks, exits or the queue is rotated; ready peers use
FIFO insertion order. There is no timeslice/preemption scheduler. Scheduling
is independent of IE/EIE in this explicit cooperative profile; EXL/ERL, native
Vector mode and new CPU exceptions still prevent context replacement. Raw
execution is unchanged. IRQ delivery keeps its separate Status/mask guards.

Every switch preserves all128 bits of every GPR, HI/LO, COP1/accumulator/control,
SA, selected CP0/Config and the exact PC/next-PC/delay-slot triple. CPU instruction
count, exception-event count, RAM, devices and timer progress are process-global
and never rolled back. A new CPU exception cannot be hidden by switching to a
saved context. The diagnostic exception event is kept separate from saved
register state. Saved contexts are host-owned selected HLE capsules, not a
native BIOS saved-register frame supplied to guest interrupt callbacks.

A valid empty WaitSema now queues the running thread rather than failing as
in0.70.0. Waiting inside an IRQ or a custom syscall capsule still retains a
native exception, because those capsules cannot migrate between threads.
An immediately satisfied acquisition and the existing Poll contract remain.
Signal wakes the oldest FIFO waiter with its semaphore ID directly, without
incrementing count or losing a token; otherwise it increments below maximum.
DeleteSema wakes every waiter with sign-extended -1 before retiring the ID.
ReferSemaStatus now reports the real number of waiting threads. Queue membership
changes are included in semaphore update diagnostics.

Wakeups from interrupt-safe services or an active guest syscall defer scheduling
until the owning capsule has returned. If an IRQ interrupted a branch delay
slot, that slot executes exactly once before handing off to a woken thread.
The explicit bootstrap run path polls these boundaries even without an attached
instruction-clock device. There is no thread switch inside a saved IRQ capsule.

If no thread is ready, the process stops with Stop::Blocked and qualification
reason no_runnable_thread. It does not synthesize a CPU exception, spin an idle
loop, consume clock cycles, return a fake Wait success or report a diagnostic
BREAK. This is a quiescent inspection stop, also when all threads are dormant.
run/step do not automatically resume it. There is no idle-time clock advance,
external-event resume contract or joint EE/IOP thread scheduling in this stage.
The existing cooperative EE/IOP runner treats it as an EE diagnostic stop.

## Evidence and validation

The descriptor, syscall IDs, statuses and startup calling sequence were checked
against the checksum-pinned PS2DEV v2.0.0 archive, PS2SDK
[kernel.h](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/include/kernel.h),
[syscallnr.h](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/include/syscallnr.h),
[thread.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/thread.c)
and lifecycle, stack-reserve, queue and semaphore conventions in pinned
[Play! PS2OS.cpp](https://github.com/jpd002/Play-/blob/1f27232772e484bfb79364b751b84f41f4c87481/Source/ee/PS2OS.cpp).
Implementation is original code for the narrower ABI described above.

Unchanged Hello World now reaches19511 counted instructions and29 intercepted
calls. Root1 is running at priority1. Child2 has executed once, entry00107260,
stack00124b20/size1024, GP0012a270, argument00124710. It is waiting on semaphore1
at PC001058b8 with SP00124ed0. Two context switches and one block are required;
no wakeup, quiescent stop or IRQ has occurred. The qualifier independently ties
entry/stack/GP/argument/continuation to original ELF symbols topThread, stack,
_gp, topArg and WaitSema+8, also checking the actual original syscall opcode.

The next real stop is GetOsdConfigParam (75), PC00107974 in InitExecPS2, before
main. Raw SetupThread stays11349 instructions. Original guest kCopy work RAM
still matches b962f3d4; archive/source provenance and exact timer/INTC, syscall,
semaphore and complete thread-record baselines remain required. No actual SDK
guest, opcode or PC patch is used.

51 new scheduler groups cover descriptors/capacity/stacks, lifecycle and identity,
full context restoration, priorities/rotation, FIFO waits, direct handoff and
semaphore deletion, deferred IRQ/custom-call scheduling, delay slots without
a clock, gate/fault guards, budgets, quiescence and reset/reload ownership.
Four additional black-box checks bring qualification to42 and the full suite
to84 CTest cases in Debug ASan/UBSan and Release. Vita cross-build/package checks
remain enabled, but the ordinary Vita ELF path is still raw. No physical Vita
candidate is selected until a substantial executable path can be tested there.

Next work is the explicit OSD/startup contract and a compiled threaded guest
milestone for the device. Sleep/wakeup, suspension/termination, dispatch masking,
native register-frame ABIs, timed preemption, idle IRQ wakeup, BIOS/IOP modules
and PS2 games are not established by this scheduler.

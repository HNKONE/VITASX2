Historical 0.70.0 baseline; blocking waits and the CreateThread blocker below
are superseded by [0.71.0 THREAD_SCHEDULER](THREAD_SCHEDULER.md).

# 0.70.0 development: selected root semaphores

The opt-in root-bootstrap HLE profile now implements a bounded semaphore
lifecycle. This stage advances the actual PS2SDK InitThread path beyond its
CreateSema call, but does not create or schedule the SDK's helper thread.
Raw ELF/Vector execution and unselected calls retain native exceptions.

## Services and resource model

| SDK service | Selected v1 ID | Behavior |
| --- | ---: | --- |
| CreateSema | 64 | Validate an SDK descriptor and allocate a resource |
| DeleteSema | 65 | Remove a live resource |
| SignalSema | 66 | Increment count below its maximum |
| WaitSema | 68 | Acquire immediately when count is positive |
| PollSema | 69 | Acquire or return an empty-resource error |
| ReferSemaStatus | 71 | Write selected status fields |
| iSignalSema | -67 | Explicit interrupt-safe signal variant |
| iPollSema | -70 | Explicit interrupt-safe poll variant |
| iReferSemaStatus | -72 | Explicit interrupt-safe status variant |
| iDeleteSema | -73 | Explicit interrupt-safe delete variant |

A root must exist. The process owns32 fixed slots. Positive handles increase
monotonically within a process; storage can be reused, retired handles cannot.
The selected handle space ends at signed32 max without wrapping. Reload/reset
starts new ownership and fresh counters. This is an explicit HLE limit, not a
claim about native BIOS capacity. Invalid pointers/counts/handles, exhaustion,
empty Poll and saturated Signal return sign-extended -1. Success returns the
resource handle. Scalar results preserve the independent upper64 v0 lane.
Only successful mutations increment updates; successful Refer increments queries.

A valid empty Wait requires a wait queue and a scheduler. It therefore retains
the real CPU SYSCALL exception without consuming count, changing resource state,
returning success or incrementing handled-call diagnostics. No fake sleeper or
waiter is inserted. There is no cancellation/wakeup/delete-waiter contract yet.
Inside an active HLE IRQ, only the four explicit interrupt-safe variants above
are selected. Non-interrupt-safe services, including an immediately satisfiable
Wait, retain native exceptions. Negative IDs are matched exactly; other calls
are not converted by a blanket absolute-value operation. Registered positive
SetSyscall overrides still take precedence over native semaphore services.

## SDK descriptor and memory effects

The pinned SDK's24-byte ee_sema_t layout is:

| Offset | Field | Create input | Selected Refer output |
| ---: | --- | --- | --- |
| 0 | count | Ignored | Current count |
| 4 | max_count | Required | Maximum count |
| 8 | init_count | Required | Preserved destination bytes |
| 12 | wait_threads | Ignored | Zero; no wait queue exists |
| 16 | attr | Ignored | Preserved destination bytes |
| 20 | option | Opaque32-bit value | Recorded option |

Input/output pointers must be non-null, aligned to4 and map the complete24-byte
record in direct main RAM, including KSEG0/KSEG1 aliases. MMIO, ROM, scratchpad,
protected gates, wraparound and partial ranges reject before any access/effect.
Create reads only max_count, init_count and option: the actual SDK InitThread
leaves count/wait_threads/attr uninitialized. Maximum must be1..INT32_MAX and
initial count0..maximum. Create never rewrites the input descriptor or clears
guest stack bytes. Signal cannot exceed maximum; acquisition cannot underflow.

Refer preflights the whole destination, preserves init_count/attr, and writes
count/max_count/wait_threads/option transactionally. The ignored status bytes
are not invented native state. Input/output aliasing and a complete record at
the end of RAM are allowed. Option is stored, never interpreted as a host or
guest string/pointer by the semaphore implementation.

These conventions were checked against pinned PS2SDK
[kernel.h](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/include/kernel.h),
[syscallnr.h](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/include/syscallnr.h),
[thread.c](https://github.com/ps2dev/ps2sdk/blob/4fd3f642eae95d027d62d6bdd0ac87182b1be75c/ee/kernel/src/thread.c)
and semaphore service conventions in pinned
[Play! PS2OS.cpp](https://github.com/jpd002/Play-/blob/1f27232772e484bfb79364b751b84f41f4c87481/Source/ee/PS2OS.cpp).
The code is original and deliberately narrower than a native kernel/scheduler.

## SDK evidence and verification

The unchanged official PS2DEV v2.0.0 Hello World creates semaphore1 with count0,
maximum255, initial0 and option00121818. Qualification independently checks
that the original ELF bytes at that option address contain KernelTopThread.
It then stops at CreateThread (32), PC001078e4 in InitThread, after19451 counted
instructions and24 intercepted calls, before main. Its helper thread has not
been created or started. The raw SetupThread baseline remains11349; original
guest work-RAM reconstruction still matches b962f3d4. Timer2/INTC setup and
the prior syscall registry remain checked exactly, with zero SDK IRQ entries.
No actual SDK guest, opcode or PC patch is used.

44 new groups cover resource capacity and stale handles, descriptor/count
boundaries, KSEG aliases, ignored input fields, preserved status bytes, overflow/
underflow, empty Wait stops, real guest IRQ use of interrupt-safe variants,
invalid contexts, syscall overrides, run/step/budget agreement, cancellation
and reload/reset ownership. Four new black-box report checks bring qualification
to38 checks; the full suite contains83 CTest cases. CI runs both host profiles,
unchanged SDK qualification and Vita cross-build/package checks. This stage
selects no physical Vita candidate and requests no device test.

Next work is validated CreateThread records, StartThread and the scheduling/
context-switch contract needed to execute KernelTopThread and block on its
semaphore. That is a separate executable milestone. Native BIOS, multiple
threads, blocking waits/wakeups, IOP modules and games remain unsupported here.

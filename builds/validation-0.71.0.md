# 0.71.0 development validation — 2026-11-13

Candidate publication remains false. The standard Vita ELF path is still raw;
this intermediate scheduler stage requests no physical device test. The last
accepted device milestone remains0.63.0. A compiled threaded/device milestone
is planned after the current startup facilities are ready for that path.

Local Release and Debug ASan/UBSan each passed all84 configured CTest cases
without failures, skipped or missing cases. New scheduler coverage passed51
groups; black-box qualification passed42 checks. Existing semaphore, INTC,
CPU/IOP/SIF/GIF and compiled graphics coverage remained enabled. Both builds
were warning-free. Local LeakSanitizer was disabled for this workspace;
GitHub CI keeps its normal settings and performs an independent Vita package
cross-build/ZIP/SFO/bundled-guest check (application version07.10).

Both profiles rebuilt and qualified the unchanged official PS2SDK Hello World
from the checksum-pinned PS2DEV v2.0.0 archive. It now executes KernelTopThread,
blocks that child in WaitSema and returns to its root: current1, two switches,
one block, no wakeups or idle stops. Root priority is1; child2 is waiting on
semaphore1 at001058b8, SP00124ed0, entry00107260, stack00124b20/1024,
GP0012a270 and argument00124710. The qualifier independently matches these
fields against original ELF symbols and the actual WaitSema syscall opcode.
The next real stop is GetOsdConfigParam (75), PC00107974 in InitExecPS2,
after19511 counted instructions and29 intercepted calls, before main.

Raw SetupThread remains11349 instructions, and independent reconstruction of
the original guest-copied work blocks remains b962f3d4. Exact CP0, timers,
INTC, registered syscall, semaphore and thread-record baselines are required.
The SDK probe has no IRQ events, CPU/opcode/guest patches or compatibility
success claim. Its helper-thread execution uses the ordinary EE decoder.

Tests cover descriptor/code/stack validation, eight total thread slots and
stale IDs, lifecycle/priority/rotation/identity, all128-bit GPR lanes, HI/LO,
COP1/SA/CP0/Config restoration, FIFO semaphore waits, direct token handoff,
semaphore deletion, actual IRQ/custom-call scheduling deferral, interrupted
delay slots without a clock, immutable child-return gates, faults, quiescent
blocked stops, budget/step equivalence and reset/reload process ownership.

No-ready-thread state now stops explicitly as no_runnable_thread, without
fabricating an exception, BREAK, idle instructions or successful Wait return.
Scheduling is cooperative, independent of IE/EIE in this selected profile;
there is no native BIOS scheduler, timed preemption or idle IRQ wakeup.

The branch Actions runs carry actual CI status, full logs, reports, provenance
and an intermediate package artifact. The milestone publisher stays skipped;
no new manual-test VPK is committed to builds for this version.

Contract and limits: [THREAD_SCHEDULER](../docs/THREAD_SCHEDULER.md).

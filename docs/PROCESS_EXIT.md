# SDK root process exit — 0.93.0

The original SDK sample can now finish its lab process with its genuine
KExit(0), after both sleeps, second text and all 48 descriptor writes.
This is a separately enabled process terminal policy. The proven Vita
presentation stays unchanged; no new physical test or milestone VPK is
requested. Prior default, idle-only and descriptor-only profiles retain
their previous blockers and all older reports.

This is not native BIOS shutdown, an OSDSYS/menu boot, DMA cancellation or
full PS2 process management. The descriptor bank still does not translate
addresses. The completed program is the pinned original SDK sample in the
documented empty-ROM/HLE lab, not a game compatibility result.

## Terminal contract

SdkSession::Exit::Process explicitly enables the policy; the default is
Unhandled. BootstrapKernel::set_process_exit configures it before SetupThread
and refuses changes after root creation or terminal completion. A fresh
session load installs a fresh kernel/policy. Rejected loads preserve the
existing completed process and frame.

Only a canonical syscall 4 from the original executable image, with the
owned root Running and current, is accepted. No callback, IRQ, pending
schedule or stale exception epoch may be active. The existing diagnostic
mode, delay-slot and EXL/ERL guards apply. A SetSyscall(4) guest override
retains priority over terminal HLE. Worker exits, callback exits, malformed
syscalls and other unsupported contexts keep their native exception path.

The counted original syscall records the low 32-bit exit status, syscall PC
and instruction count, then produces Stop::Exited / process_exit. Zero,
nonzero and negative status words are preserved; Exited alone is not a
successful-program verdict. No return value, next guest instruction, BREAK
or syscall exception is synthesized. GPRs, FPU, HI/LO and CP0 stay intact.
The final instruction still advances the normal instruction clock once.

## Owned resource retirement

| Resource | Terminal behavior |
| --- | --- |
| Root and heap | Mark inactive; retain range metadata for inspection |
| EE threads | Mark owned records Dormant, clear semaphore waits and saved frames |
| Scheduler | Clear current thread and pending scheduling |
| Semaphores | Release process-local records |
| Syscall/INTC/DMAC callbacks | Release process-local registrations and pending lists |
| RAM, TLB descriptors, GS, SIF and DMA registers | Preserve as observable evidence |

Historical counters remain available. The process record counts retired
thread handles, semaphore records and callback registrations. Thread IDs
remain visible as retired records; they cannot be scheduled again. Device
attachments are not reset by this HLE operation. Cpu::run/step stay terminal,
and SdkSession::run checks terminal state before servicing queues, so no
further IOP delivery, timer advance or callback occurs. Re-running requires
a successful new load; this does not emulate a BIOS or hardware reset.

## Original SDK evidence

The pinned SDK declares KExit(s32) noreturn. Its Exit wrapper calls
TerminateLibrary before KExit; the observed cleanup executes the original
InitTLB handler described in [TLB_DESCRIPTORS.md](TLB_DESCRIPTORS.md).
KExit's actual ELF stub is LI v1,4 followed by syscall at 001078d4.

| Observation | Result |
| --- | --- |
| Before original exit syscall | 2614042 counted instructions, root running, worker waiting |
| Completed process | 2614043 counted instructions, code 00000000, PC 001078d4 |
| CP0 exception events | 0; cause remains 00000000 |
| Retired owned resources | 2 EE threads, 10 semaphores, 14 callbacks |
| Guest TLB callback calls/returns | 63 / 63, including 48 SetTLBEntry calls |
| Timer wakes / idle jumps | 2 / 262 |
| Idle / total virtual cycles | 4423638035 / 4426252078 |
| Final VRAM | a0a1acbc, complete original second-message frame |

Time remains an unpaced lab approximation, not SDK sleep duration in host
seconds. No new device speed or game FPS claim follows from these counters.

The qualifier observes the boundary before the original syscall, compares
all GPR/CP0 fields across it and checks the fetched/counted original opcode.
Retirement counts are independently derived from the pre-exit records.
Every peripheral/table snapshot and the complete 4 MiB VRAM are compared
with the independently reconstructed descriptor-profile result. The guest
image, sources, font and compiled sample remain unchanged.

## Automated checks

110 CTests run per Release and Debug ASan/UBSan profile. The new process
suite has 21 groups covering zero/nonzero status words, default rejection,
resource retirement, root/worker ownership, policy freezing, exception modes,
delay/annul behavior, callbacks, executable scope, terminal stability and
reload. The real SDK suite has 25 checks across budgets 1, 7 and 4096,
including full table/GPR/process/VRAM equality, pre-exit observation and
rejected/successful reload. All 192 earlier canonical SDK reports remain
unchanged. CI exports sdk-exit.json, sdk-exit.json.before-exit.json and the
complete sdk-exit.json.vram.bin; host job timeout allows all original-SDK
profiles to finish under sanitizers.

## Primary references

PS2SDK commit 631461f08e9586d31972b9a88a4b1b11a93e1026:
[exit.c](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/src/exit.c),
blob f04600ab8810e619a70f379023d2f31deebe2234;
[kernel.S](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/src/kernel.S),
blob b95ba4b1ba6e2e6707cb2660cd0feb69834a2044; and
[kernel.h](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/include/kernel.h)
for the nonreturning signed-status declaration. These sources support the
guest ABI and cleanup call order. Process-local retirement is this lab's
explicit HLE contract, not a claim about proprietary BIOS implementation.

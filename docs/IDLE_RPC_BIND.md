# All-waiting DMAC callbacks and absent-server RPC — 0.82.0

This absent-server regression remains unchanged in0.83.0. A separately
selected [empty-rom0 FileIO endpoint](EMPTY_ROM_FILEIO.md) now handles
the boot-time OPEN/READ/CLOSE path. Native IOP OS execution remains pending.

The core can now service a selected owned DMAC completion while every HLE
thread is waiting. The unchanged pinned PS2SDK Hello World receives an
actual absent-server RPC END, wakes through its own `iSignalSema`, and
retries FileIO binding. FileIO is still absent and no graphics are drawn.

## Idle event contract

Previously `Stop::Blocked` prevented every CPU step, including a legitimate
SIF0 interrupt arriving after the root's `WaitSema`. The new path allows
one uncounted callback-entry boundary through `Cpu::step` or `run(budget)`.
It is restricted to the attached initialized HLE process with no current,
ready or running thread and at least one waiter. It also requires:

- Diagnostic exception mode, unchanged native-exception epoch, no delay
  slot and no active syscall/interrupt capsule.
- Live IE/EIE/IM3 enabled, EXL/ERL clear, and a real masked DMAC completion
  with DMAE enabled. Only one selected GIF or SIF0 source is accepted.
- Valid guest callback addresses. Unregistered, multiple or mixed INTC/DMAC
  sources remain blocked with no acknowledgement or invented native trap.

The existing DMAC dispatcher validates the callbacks before acknowledging
the source. It runs on the parked context's valid stack while the thread's
saved frame and waiting state remain intact. Guest `iSignalSema` makes the
proper waiter ready; the callback retains the CPU until its return gate.
At return, the scheduler selects the saved ready frame. If no thread was
woken, it parks again. It never executes a stale waiting continuation.
Callback faults preserve their stop and capsule; an exited process with no
waiter cannot be revived by a completion.

No event and zero budget leave all state, counters and clock ticks intact.
Qualification records a serviced idle interrupt as one uncounted boundary;
a quiescent probe creates no trace entry. Break/cancel/error stops retain
their terminal behavior. Native vector idle handling and general INTC idle
dispatch are outside this selected HLE path. Ordinary running IRQ behavior
and the raw Vita ELF profile are unchanged.

## Original decoded IOP absence response

The optional extension to `tests/sif_cmd_lab_peer.hpp` is installed before
the first IOP instruction. It reads the genuine third SIF1 batch: the SDK's
FileIO BIND with client `_fio_cd` and packet pointer `20123f00`. It validates
header/phase, busy flag, positive RPC ID, pointer alignment and bounded
RAM ranges before committing a response. The learned EE receive buffer
must fit the full64-byte payload. It then builds this80-byte SIF0 stream
in IOP RAM with its own decoded instructions:

```text
70000004 00125200 00000000 00000000
00000040 00000000 80000008 00000000
00000000 20123f00 00000000 00125b40
80000009 00000000 00000000 00000000
00000000 00000000 00000000 00000000
```

The response CID is RPC END, its embedded operation is BIND, and server,
buffer and callback-buffer are NULL. The packet/client addresses come from
the actual request. The fixture has no registered service, so it never
advertises a FileIO endpoint. PS2SDK's IOP dispatcher uses the same NULL
server/buffer result when searching for an unregistered server. Unused
fields in this original laboratory response are deterministic zeros.

The host supplies those IOP-produced bytes unchanged to the existing
bounded SIF0 receive seam. It never edits EE PC, registers, client fields,
semaphores or packet flags to advance execution. No native IRX, IOP OS or
DMA9/10 scheduler is claimed. This fixture is not a working FileIO service.

## Unmodified SDK checkpoints

All positions refer to the unchanged ELF rebuilt from the verified archive
in `ci/ps2sdk-probe.json`. The IOP fixture reaches its reply after242 counted
instructions, with no exception. EE checkpoints are:

| Checkpoint | EE instructions | Observation |
| --- | ---: | --- |
| RPC END delivered | 60519 | Still Blocked at `001058b8`; root waits on semaphore19 |
| Idle IRQ entry | 60519 | PC `001087e0`; one uncounted boundary; current thread0 |
| Guest `iSignalSema` | 60636 | Syscall at `00105894`; root Ready; callback still active |
| Callback returned | 60656 | Root1 Running at saved `001058b8`; full GPR/CP0 restoration |
| SDK delay begins | 60676 | PC `00108190`; counter `00100001`; server remains NULL |
| SDK delay ends | 8449292 | PC `001081b0`; counter0; all8388616 loop instructions retired |
| Real BIND retry waits | 8449484 | `WaitSema+8`; root waits on new semaphore20 |

The guest END handler clears the client packet pointer and frees its busy
flag. Its semaphore signal wakes exactly one waiter and does not increment
the semaphore count. The kernel worker remains waiting on semaphore1.
Switching is deferred until callback return. Both SIF0 completions have
been acknowledged and returned; the receiver is rearmed.

The original `fioInit` delay has eight instructions per iteration,
including five NOPs and a branch delay slot, for0x100001 iterations. The
test executes the entire loop. It does not alter the counter, replace
instructions or skip PC ranges. Both start/end registers, counted clock
delta, original ELF bytes and the last32 trace entries are checked.

The next genuine SIF1 batch has handle4, source `20123f00`, destination
`00018000`, bytes64, attributes0x44 and hash `c8aba1b7`. Its RPC ID is3;
the client still requests FileIO server0x80000001. Semaphore19 was deleted
and semaphore20 is waiting. No second response is generated. Further runs
remain quiescent until another actual eligible event arrives.

## Automation and limits

Mandatory `idle_dmac_rpc` adds34 groups: masks/Status/ownership/epoch guards,
mixed sources, callback faults, no-wake repark, terminal stops, no-timer
operation, GIF/SIF0 entry, run/step/budget equivalence and malformed packets.
Both host profiles require27 canonical execution reports: the unchanged20
prior reports plus seven idle delivery/wake/return/delay/retry reports.
The extended scenario's nine earlier checkpoints must also match the
ordinary scenario byte-for-byte. CI archives the original syscall/delay
disassembly and full response/retry provenance.

This fixes a real HLE scheduling limitation and verifies absent-server RPC
behavior. Successful FileIO binding, file operations, ROM data, native IOP
execution, graphics output and BIOS/game compatibility remain future work.
Vita candidate publication stays disabled for this increment.

## Primary references

- [Pinned EE RPC handler](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/kernel/src/sifrpc.c):
  `_request_end` sets the BIND result, signals the client semaphore, and frees
  its packet. The SDK implementation is executed unchanged by this test.
- [Pinned IOP RPC dispatcher](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/iop/system/sifcmd/src/sifrpc.c):
  `sif_cmd_handler_bind` returns NULL when no matching server is registered.
- [Pinned RPC layouts](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/common/include/sifrpc-common.h).
- [Pinned FileIO client](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/kernel/src/fileio.c):
  `fioInit` delays and retries while the BIND result has no server.

The IOP fixture and core changes are original code; no SDK source is
imported into the emulator.

# Decoded empty-rom0 FileIO endpoint — 0.83.0

The unchanged pinned PS2SDK Hello World can now bind to a selected FileIO
endpoint, execute its ROMVER open/read/close calls and return to graphics
initialization. It stops on the unmodeled GS CSR address12001000 before
drawing. This profile deliberately provides no ROM data or successful file.

## Explicit core profile

`vitasx2::iop_rpc` builds and installs an original bounded IOP program.
Its modes are Command, AbsentBind and EmptyRomFileIo. The first two preserve
the existing command-init and missing-server regression behavior. Old test
names in `tests/sif_cmd_lab_peer.hpp` delegate to the core implementation.

Installation requires a fresh lab CPU and validates the complete program
span before writing code. The program is installed once. Subsequent resumes
execute from the natural PC after BREAK; no EE code, PC, flags or registers
are patched to advance the SDK. A zero resume budget preserves the yield.
`resume` reports a diagnostic BREAK; `read_reply` additionally requires a
successful phase (`r2==0`), completed execution and matching stream length.
Rejected observation leaves the output untouched.

The profile uses explicit bounded SIF1/SIF0 transport. It is not a compiled
SDK IRX, native IOP OS/heap/queue implementation or DMA9/10 scheduler.
Ordinary Vita/raw ELF loading does not automatically install this endpoint.

## Endpoint contract

The program learns the EE command buffer from INIT_CMD, handles RPC init,
then accepts one FileIO BIND for server0x80000001. It advertises owned IOP
descriptor0001b000 and argument buffer0001c000 and retains the genuine bound
EE client address. Further CALLs run in its decoded IOP dispatch loop.
Other BIND IDs/clients, unselected functions and malformed requests yield
a diagnostic error without a fabricated response or service-state update.

| RPC operation | Selected request | Result |
| --- | --- | --- |
| OPEN0 |272-byte aligned ABI; mode1; bounded nonempty `rom0:` name | `-ENOENT` (-2), no descriptor |
| READ2 |16-byte ABI; negative descriptor; length0..15 |0 bytes;48-byte zero-sized read metadata |
| CLOSE1 |4-byte ABI; negative descriptor | `-EBADF` (-9) |

This is an empty, read-only rom0 namespace. It never accesses the host
filesystem, reads a BIOS image, manufactures ROMVER bytes or advertises
a successful file descriptor. Write/create flags and larger reads remain
outside the selected profile. Native FileIO has more operations and device
semantics; they are not implied by the selected endpoint.

The zero-byte READ result follows the pinned server's actual small-read
path: its negative `io_read` result is discarded, size1/size2 become zero,
the original destination is retained in metadata, and the byte total is0.
The original EE read callback therefore performs no data copy. The SDK's
GetRomNameWithIODriver calls read/close even after open fails; all three
exchanges must complete to reproduce the unmodified boot path.

Packets require size/extra-data agreement, rmode1, four result bytes,
positive RPC ID, busy packet, the bound client and owned IOP endpoint.
Packet pointers use the selected aligned uncached EE RAM view. Result and
read-metadata destinations are aligned physical EE RAM spans, bounded and
disjoint from each other, the command buffer and the read-data span.
The filename must terminate within its256-byte ABI field. Padding after
the actual name is ignored, including the structure's uninitialized tail.

Every validation precedes response/state stores. A malformed request leaves
the previous response, descriptor and service counters intact. Error yields
do not expose stale data through `read_reply`; a fresh session is required
after such a diagnostic rejection. Successful calls keep the same decoded
loop and increment its observed call count.

## Real wire transfers and guest callbacks

OPEN/CLOSE emit a seven-qword stream: a CNT tag plus result qword, followed
by an END tag and64-byte RPC END command. READ first adds a CNT tag and
48-byte read metadata, producing eleven qwords. Result padding and unused
metadata bytes are deterministic zeros in this empty profile.

The RPC END header carries CID80000008, embedded operation8000000a, genuine
packet/client pointers and the four-byte result destination. SIF0 commits
the IOP-produced data before raising its selected DMAC completion. The CPU
is still Blocked at that point. SDK callbacks signal its completion
semaphore and RPC waiter, free the busy packet and clear the client pointer.
Only callback return selects the saved root frame.

At each return the test verifies full GPR/CP0 restoration, root Running,
completion semaphore20 count1, I/O semaphore21 count0, the cleared packet
pointer and rearmed SIF0. Normal guest instructions then release the lock
and proceed. For READ, all14 ROM-name bytes are unchanged through both
transport and callback; no file contents are supplied.

## Pinned unchanged SDK execution

| Checkpoint | EE instructions | Observation |
| --- | ---: | --- |
| FileIO BIND wait |60519 | Previous RPC-init prefix reproduced |
| Bound callback return |60656 | FileIO descriptor/buffer accepted by SDK |
| OPEN wait |62884 | Handle4, payload336, source01ffeb70, RPC ID3 |
| OPEN callback returned |63026 | Result-2, completion signaled, root resumed |
| READ wait |63465 | Handle5, payload80, source01ffec60, RPC ID4 |
| READ callback returned |63619 | Result0, no ROM-name bytes changed |
| CLOSE wait |64009 | Handle6, payload80, source01ffec80, RPC ID5 |
| CLOSE callback returned |64151 | Result-9, descriptor still absent |
| New GS boundary |64209 | SD at00100fe0 to12001000, branch delay slot |

The three queued batch hashes are82a82d10,5cf9451a anddf6d49a9. The IOP
program reaches BIND after258 instructions and the three calls after527,
812 and1021 instructions. All results/metadata/commands are built by those
decoded instructions in IOP RAM. Host inspection does not substitute values.

All six SIF1 batches complete:608 payload bytes. Five SIF0 packets carry
nine tags and24 payload qwords. Five callbacks return and four waiters are
woken. The final SD is in the delay slot of the original JAL to GsPutIMR;
the branch target and SetGsCrt have not executed. It writes value0x200 to
the GS CSR reset address, which remains unmapped. There is no native CP0
exception event and no graphics output.

## Automated coverage

Mandatory `iop_fileio_rpc` adds25 groups for endpoint/ABI/namespace, repeated
decoded calls, long/unterminated names, invalid pointers/overlaps, mode and
descriptor guards, RAM boundaries, install/observation and budget behavior.
Both host profiles require39 canonical SDK execution reports: the prior27
plus twelve FileIO delivery/return/continuation checkpoints. All earlier
regressions remain required. CI archives input arguments, exact responses,
packet hashes, original client/ROM-query/GS-boundary disassembly and profile
provenance. Vita candidate publication remains disabled for this increment.

## Primary references

- [Pinned RPC client](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/kernel/src/sifrpc.c)
  and [FileIO client](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/kernel/src/fileio.c).
- [Pinned FileIO server](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/iop/fs/fileio/src/fileio.c):
  OPEN/CLOSE dispatch and the small READ error/metadata behavior.
- [Pinned I/O manager](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/iop/system/ioman/src/ioman.c):
  invalid-descriptor EBADF behavior.
- [Pinned ROM query](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/kernel/src/rom0_info.c)
  and [FileIO argument layouts](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/common/include/fileio-common.h).

No SDK source or ROM bytes are imported into the emulator. The core's IOP
program and its emitter are original code; the SDK executable is rebuilt
from the existing verified archive without modification.

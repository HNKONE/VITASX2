# SIF RPC initialization reply — 0.80.0

Historical0.80.0 checkpoints below. In0.81.0 the former GIF DMA boundary
executes normally; see [DMA reset](DMAC_RESET.md) for current behavior.

The unchanged pinned PS2SDK debug/helloworld executable now reaches `main`
in an explicitly selected kernel-entry HLE experiment. It calls `init_scr`
and stops on its first unmodeled GIF DMA address, before graphics output.
The raw and diagnostic bootstrap qualification baselines remain unchanged.
Normal Vita ELF loading still selects the raw profile.

## Entry contract

`GraphicsElfSession::load_file(..., true, {}, BootstrapProfile::KernelEntry)`
and host `--qualify-kernel FILE REPORT.json [BUDGET]` select this profile.
The loader first validates the entire ELF, arguments and exception mode.
Only a successful load installs these initial conditions, before execution:

| Initial state | Value | Selected meaning |
| --- | --- | --- |
| EE CP0 Status | `0x00030c01` | IE, IM2/IM3, EIE, EDI; kernel KSU; EXL/ERL clear |
| Shared D_CTRL | `1` | DMAE enabled |
| D_STAT, callbacks, root | zero/inactive | Guest startup must install services and handlers |

This is a documented HLE process-entry assumption, not a BIOS reset state
or an exact reconstruction of Sony's kernel. EDI permits guest user-mode
DI/EI to change EIE. IM2 and IM3 select the supported INTC and DMAC lines;
individual device masks start disabled. Guest startup changes KSU itself.
Subsequent guest writes remain authoritative: the profile never forces
Status or DMAE back on, including while packets are pending.

The default `Diagnostic` profile continues to start with Status/DMAE zero.
KernelEntry requires bootstrap and diagnostic exception mode. Unknown
profiles, invalid combinations and rejected ELF reloads leave the previous
session, CPU and devices intact. A successful reload creates fresh devices
and applies only the requested profile.

## Decoded laboratory IOP peer

`tests/sif_cmd_lab_peer.hpp` contains an original MIPS-I instruction fixture.
Its complete code is installed once before execution. BREAK separates its
three phases; resuming uses the naturally advanced IOP PC. No executable
patches or EE PC/register edits are made during the SDK experiment.

1. IOP stores advertise its receive buffer `0x18000` and CMDINIT on SIF.
2. The existing bounded SIF1 consumer delivers the SDK's actual INIT_CMD,
   opt=0 request. IOP instructions validate its header and learn the EE
   packet buffer from its payload, `0x20125200` in this pinned executable.
3. SIF1 delivers the SDK's actual INIT_CMD, opt=1 request. IOP validates it
   and constructs this complete 48-byte SIF0 stream in IOP RAM:

| Words | Meaning |
| --- | --- |
| `70000002 00125200 00000000 00000000` | END destination tag, two payload qwords |
| `00000018 00000000 80000001 00000000` | SIFCMD header, size24, SET_SREG |
| `00000000 00000001 00000000 00000000` | sreg index0, value1, rounded padding |

The host reads those bytes and supplies them unchanged to the existing
explicit `Sif0Dma::receive` seam. It never writes an EE readiness flag.
Delivery alone leaves all EE registers, Status, PC and instruction count
unchanged. Completion sets D_STAT bit5. The CPU's selected DMAC line then
enters the existing HLE callback capsule for the SDK's registered SIF0
handler. That guest handler rearms SIF0 and writes sreg0. Its HLE return
restores every GPR lane and CP0 field of the interrupted context.
The resumed SDK polling loop reads the new flag and sets RPCINIT itself.

The fixture accepts only selected uncached EE packet buffers in
`0x20000000..0x21ffffff`, with nonzero physical address, quadword alignment
and room for all32 payload bytes. Bad headers/addresses cannot commit a
reply or advance its protocol state. A malformed second request retains
the already learned address. Extra resumes do not generate more replies.

This fixture is a protocol integration test. It is not PS2SDK's compiled
SIFCMD/SIFRPC IRX, an IOP OS, a generic RPC service, a native DMA9/10
controller, or an automatic interprocessor scheduler. SIF1/SIF0 delivery
remains explicit and bounded. The response does not establish game,
BIOS, GS display or hardware timing compatibility.

## Pinned SDK checkpoints

All positions refer to the original ELF rebuilt from the archive and
source hashes in `ci/ps2sdk-probe.json`. Both host profiles must reproduce:

| Checkpoint | Counted EE instructions | Observation |
| --- | ---: | --- |
| Entry, budget0 | 0 | Status `00030c01`, DMAE1, no active root |
| Both requests queued | 60122 | PC `00107e50`, Status `00030c11`, sreg0/RPCINIT0 |
| Reply delivered | 60122 | D_STAT `00200020`, no guest flag write or context change |
| Interrupt entered | 60122 | PC `001087e0`, one uncounted dispatch attempt |
| Guest flag store | 60204 | `ac440000` at `00107af8`, JR delay slot in `set_sreg` |
| Callback returned | 60211 | PC `00107e50`, full context restored, sreg0=1, RPCINIT0 |
| New blocker | 60242 | `ac400000` at `00100f68`, fault address `1000a080`, RPCINIT1 |

The final32-entry trace includes the counted `main+0x10` call to
`init_scr` and its delay slot. `main` is at `0011e2f8`; `init_scr` at
`00100f38`. The new stop is an SW to offset0x80 of the GIF DMA channel
window. No semantics for that previously unmapped offset are invented in
this increment. SIF0 was rearmed, one callback returned, both SIF1 handles
completed, no native CP0 exception occurred and no pixel was drawn.

CI archives seven new JSON reports, original main/init_scr disassembly,
the wire response, exact flag-writing instruction and provenance. Existing
ten SDK reports remain required. The seventeen new host test groups also
cover profile/reload guards, guest DI/EI, address boundaries, corrupted
headers, duplicate resumes and a response buffer at the last valid qword.

## References

- [PCSX2 CP0 layout](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/R5900.h):
  Status IE, EIE and EDI definitions. The chosen entry value is this lab's policy.
- [PS2SDK SIFCMD wire definitions](https://github.com/ps2dev/ps2sdk/blob/master/common/include/sifcmd-common.h).
- [PS2SDK IOP SIFCMD](https://github.com/ps2dev/ps2sdk/blob/master/iop/system/sifcmd/src/sifcmd.c)
  and [SIFRPC](https://github.com/ps2dev/ps2sdk/blob/master/iop/system/sifcmd/src/sifrpc.c):
  INIT_CMD handling and SET_SREG index0/value1 initialization.
- The unchanged pinned SDK ELF and its disassembly are the behavioral
  reference for the EE handler and final blocker. None of those sources
  are copied into the original laboratory IOP instruction fixture.

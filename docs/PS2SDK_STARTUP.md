# Historical 0.64.0 baseline

The raw baseline below is retained in 0.65.0. The opt-in HLE progress and
current next blocker are documented in [ROOT_BOOTSTRAP.md](ROOT_BOOTSTRAP.md).

# Unchanged PS2SDK startup qualification — 0.64.0 development

The compiled original fixture from0.63.0 passed its targeted Vita check.
The next compatibility target is the standard PS2SDK debug/helloworld
sample,compiled without changing its source,Makefile,startup code or
linked SDK libraries. This development branch does not publish a VPK.

## Reproducible inputs

Use the official PS2DEV [v2.0.0 release](https://github.com/ps2dev/ps2dev/releases/tag/v2.0.0),
asset `ps2dev-ubuntu-latest.tar.gz`,SHA-256
`c8e5dedccf62084d476894e88cd0451b57f1ed288e741eb3c1263010aaffc028`.
The compiler identifies itself as GCC15.2.0. The release's archived sample
is the qualification input;it is not silently replaced with current master.
`ci/ps2sdk-probe.json` pins the archive and exact source/Makefile hashes.
`qualify_ps2sdk.py` checks those inputs,copies the sample into a build
folder,and invokes its original Makefile against the unmodified SDK.

The sample calls SIF RPC initialization,screen initialization,printing
and sleep. Its normal startup runs before main. The ELF currently loads
and clears BSS successfully,then stops at the first kernel service:

| Observation | Result |
| --- | --- |
| Entry | 00100e80 |
| Instructions through first syscall | 11349 |
| Fault PC / opcode | 00100eec /0000000c |
| Service register v1 | 60,SetupThread |
| CP0 Cause / EPC | 00000020 /00100eec |
| Exception dispatch | Diagnostic stop,no handler |
| GIF/DMA/pixels | Zero work |
| Compatibility | Not established;sample remains blocked |

The arguments observed at the stop are:

| Register | Value | Startup meaning |
| --- | --- | --- |
| a0 /gp | 0012a270 | Global pointer |
| a1 | ffffffffffffffff | SDK-selected default stack request |
| a2 | 00020000 | Requested stack size |
| a3 | 00122438 | Argument structure |
| r8 | 001098f0 | Root thread exit callback |
| sp | 00000000 | Awaiting SetupThread's returned stack |

The archived startup disassembly confirms v1=60 immediately before
SYSCALL. The report captures all32 GPRs as exact128-bit hexadecimal pairs,
CP0 state,graphics counters and the last32 execution attempts. Trace
entries distinguish a readable instruction from a failed fetch,and
record whether the core's instruction counter advanced. They do not
claim architectural retirement or cache/cycle timing.

A passing qualification baseline means the expected blocker was
reproduced. It never means Hello World rendered or kernel startup worked.
The tool emits `emulation_status:blocked` and
`baseline_check:expected_blocker_reproduced`;unknown changes fail CI so
that both regressions and genuine progress receive an explicit review.

## Tool and automated checks

```sh
build-host/vitasx2_host --qualify-elf program.elf report.json 1000000
python3 tools/qualify_ps2sdk.py --archive /path/to/ps2dev.tar.gz \
  --ps2dev /path/to/ps2dev --host build-host/vitasx2_host \
  --output build-host/sdk-qualification
```

The generic command returns0 for a diagnostic BREAK,2 for an observed
runtime stop/budget,and1 for argument,load or output errors. Every report
says `compatibility:not_established`. Budget0 is supported;CLI budgets
above one million or malformed values reject. No guest instruction,
register or syscall is replaced to advance the sample.

Debug ASan/UBSan and Release CI both run the full77 configured CTest
cases,including14 black-box qualification checks and15 ELF profile
groups. Both profiles then build and qualify the archived SDK sample.
Reports,provenance and startup disassembly are retained as artifacts.
No SDK binary or source is vendored into this repository.

## ELF contract changes

The loader now checks System V OSABI,selected ISA/ABI/machine flags,
program-table bounds,PT_LOAD permissions and a file-backed executable
entry. Dynamic/interpreter/shared-library/TLS requirements reject.
The same16 MiB limit applies to memory and file APIs;null/empty paths and
incomplete reads return errors. Rejected input preserves CPU,RAM,
scratchpad,installed ROM and attached graphics devices.

Accepted profiles include bare-metal MIPS-I/II/III O32,legacy R5900 EABI,
and the pinned SDK's R5900 ABI2 encoding `20920025` with ABI version1.
MIPS32/64,R2/R6,other machines,PIC,compressed/extended ISAs and unsupported
or contradictory ABI combinations reject. This is a conservative loader
contract,not complete instruction or ABI compatibility. MIPS ABI metadata
program headers may remain non-loadable metadata,as in the standard SDK ELF.

## Next implementation gate

Implement the required root-thread startup service with defined stack,
argument and thread state,then verify the unchanged sample's next stop.
Returning a guessed pointer or skipping SYSCALL is not an implementation.
Heap,cache/kernel initialization,SIF RPC and the full GS screen profile
remain subsequent requirements. A new physical Vita candidate is reserved
for a substantial new executable path;there is no new device test here.

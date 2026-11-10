# EE Lab 0.15.0: system subset and boundaries

This is a diagnostic CPU lab, not a bootable PS2 system. All unknown/unimplemented
instructions stop explicitly. BREAK remains a lab completion instruction in both
exception modes; it does not dispatch a PS2 breakpoint exception.
The implemented packed arithmetic subset is described in [MMI_SUBSET.md](MMI_SUBSET.md).
COP1 control, comparisons, branches, conversions and the arithmetic profile are
described in [FPU_SUBSET.md](FPU_SUBSET.md).

## Memory

| Region | Access |
|---|---|
| `0x00000000–0x01ffffff` | 32 MiB RAM, data and instructions |
| `0x80000000–0x81ffffff` | RAM KSEG0 alias, data and instructions |
| `0xa0000000–0xa1ffffff` | RAM KSEG1 alias, data and instructions |
| `0x70000000–0x70003fff` | Separate 16 KiB scratchpad, data only in this lab |
| `0x1fc00000–0x1fffffff` | Optional 4 MiB ROM, read/fetch only |
| `0x9fc00000–0x9fffffff` | Same ROM, KSEG0 alias |
| `0xbfc00000–0xbfffffff` | Same ROM, KSEG1 alias |
| Other addresses | Explicit unmapped-memory stop |

RAM and scratchpad are zeroed on reset. No range may cross a region boundary.
Scratchpad supports the implemented scalar, unaligned merge, quadword and raw
COP1 memory operations. Scratchpad instruction fetch and PT_LOAD segments are
intentionally excluded by this lab; this is not a claim about hardware fetch rules.

## Optional ROM in 0.13.0

`Cpu::load_rom(bytes, count)` copies exactly 4 MiB into a separate allocation.
Null/wrong-size inputs or allocation failure leave the old ROM, CPU and RAM
unchanged. The API accepts raw bytes; it does not identify or validate a BIOS.
Version 0.15.0 adds raw file diagnostics (see [ROM_PROBE.md](ROM_PROBE.md));
PS2 BIOS boot remains unimplemented.
CPU reset preserves ROM while clearing RAM/scratchpad and CPU state; its entry
and Status remain the lab defaults. `clear_rom()` explicitly removes the image.
A fully validated ELF unloads ROM before reset; a rejected ELF preserves it.
Self-tests and the benchmark start without a ROM.

Read/fetch aliases follow the table. No access may span a region boundary.
After 0x9fffffff comes 0xa0000000, a valid RAM alias; a separate fetch there
uses RAM. An access spanning the ROM/RAM boundary is still rejected.
Scratchpad remains data-only. All scalar, COP1, quadword and unaligned merge
stores into ROM stop as a lab address error before changing any image byte.
They do not fake a hardware CP0/TLB protection exception. Existing misalignment
exceptions occur before this protection check. Host write/bulk RAM helpers
also cannot change ROM.

Twenty new groups check mapping, copy ownership, replacement, reset/unload,
region edges, load/store forms, fetch, BEV/ERET and ELF isolation, taking the
overall total to 285. `rom_vector.elf` runs 22 instructions across RAM and a
synthetic ROM, checks 12 scratchpad bytes and the exact CP0 exception state.
The frontend/host `--rom-vector-check` installs an original test image after
loading that ELF. External ELF runs do not install this fixture automatically.
The fixture contains an original short function, a six-instruction BEV handler
and deterministic data; it contains no Sony BIOS code. Its reset-vector address
is exercised as a callable routine, not a PS2 power-on reset sequence.

## Fetch layout in 0.13.1

The RAM instruction path remains first. Only failed RAM translation calls
`rom_instruction()`, marked `gnu::noinline` so GCC keeps ROM decoding separate
from the hot loop. ROM decoding, protection, exceptions and budgets retain
0.13.0 semantics. This targets an observed 8.9% throughput drop in the user's
0.13.0 Vita series, without changing benchmark instructions or scheduling.
Disassembly confirms the separation, and native A/B results are recorded in
`builds/performance-0.13.1.json`. The subsequent 0.13.1 Vita series passed 285
groups and 13 ELFs, with median
4.191 guest MIPS (238580 us), versus 3.782 in 0.13.0. This establishes recovery
in that series without proving that code layout was the only runtime factor.

## Selected ROM start profile in 0.14.0

`reset_boot()` requires allocated RAM and an installed ROM; otherwise it returns
false without mutation. It clears RAM, scratchpad and CPU execution state using
the lab reset, retains the ROM and selects PC=0xbfc00000, next PC=0xbfc00004,
Status=0x70400004, FCR31=0x01000001 and vector exception mode. These selected
constants follow pinned PCSX2 `cpuReset()`. This does not implement a complete
PS2 power-on reset or reset any IOP/VU/device state. The ELF reset keeps its
existing zero Status/FCR31 and diagnostic stop mode.

MFC0 Config (register 16, selector 0) now reads the fixed reset value 0x440 in
both modes, with the usual signed-word transfer and preserved upper 64 bits.
MTC0 Config remains unsupported: no cache/configuration machinery is modeled.
CFC1 control index 0 still uses the pinned interpreter's existing 0x2e00 constant;
the lab does not add a separate writable FCR0.

`prepare_boot_test()` constructs an original synthetic ROM and applies this
profile. Its first instructions save Status/Config/FCR31 to scratchpad; a guest
loop copies four instruction words from ROM to initially empty RAM. It writes
ErrorEPC and executes ERET, clearing ERL and entering that RAM program. The exact
result is 46 executed instructions, BREAK at 0x0010000c, v0=0x2468,
a0/Status=0x70400000, FCR31=0x01000001, ErrorEPC=0x00100000, no exception,
20 checked scratchpad bytes and 16 checked RAM bytes. No RAM code is preloaded.

In 0.14.0 the L button ran this fixture in memory; in 0.15.0 it loads the
file-backed equivalent from the package. Host `--boot-smoke` retains the memory
fixture; `--boot-file-check` verifies the file-backed version. Thirteen groups brought
the total to 298, covering reset state/lifetime, Config read/write rejection,
single-step/zero budgets, ERL's unsupported exception path and verifier negative
controls. Version 0.15.0 adds raw ROM file diagnostics without PS2 BIOS boot.
Exception dispatch while ERL is set remains explicitly unsupported; only the
existing ERET ErrorEPC return is exercised. The thirteen ELF programs are unchanged.

## ROM file diagnostics in 0.15.0

`load_rom_file()` accepts exactly 4 MiB of raw bytes, preserving CPU/RAM/old ROM
on rejection. A successful install does not reset CPU state. Frontends explicitly
select the limited boot reset after success. The L button loads the original
`app0:boot.rom`; UP probes `ux0:data/VITASX2/boot.rom` with SELECT cancellation
and a one-million-instruction cap. Only the built-in fixture receives the boot
verifier's PASS result; external probes log the stop without a compatibility verdict.
The 298 CPU groups and thirteen ELFs are unchanged. Native I/O and CLI controls
are documented in [ROM_PROBE.md](ROM_PROBE.md).

## CP0 instruction/register subset

MFC0 sign-extends the selected 32-bit value into the lower 64 bits of the GPR
and preserves its upper 64 bits. MTC0 uses the GPR's lower 32 bits.

| Register | Number | MFC0 | MTC0 |
|---|---:|---|---|
| BadVAddr | 8 | Last alignment-fault address | Unsupported |
| Status | 12 | Value masked by R5900 mask `0xf0c79c1f` | Store value |
| Cause | 13 | Current Cause | Unsupported |
| EPC | 14 | Current EPC | Store value |
| PRId | 15 | Constant `0x00002e20` | Unsupported |
| Config | 16 | Constant reset value `0x00000440` | Unsupported |
| ErrorEPC | 30 | Current ErrorEPC | Store value |

Other registers, nonzero transfer selector/reserved bits, TLB operations, Count,
Compare, Config writes, performance counters and interrupts are unimplemented.
Status stores do not provide complete privilege, memory-mode, interrupt or
coprocessor-enable enforcement. ELF lab reset uses Status=0, not PS2 power-on state.

ERET transfers directly to ErrorEPC and clears ERL when ERL is set. Otherwise
it transfers to EPC and clears EXL. It has no delay slot. ERET inside a delay
slot is rejected without modifying CP0 return state.

## Exception modes

The default mode stops and records an exception event, as in the previous release.
The explicit vector mode dispatches implemented general level-1 exceptions:
alignment errors (Cause codes 4/5), SYSCALL (8), integer overflow (12), and traps (13).
Unsupported operations and unmapped/MMIO accesses remain lab errors and do not
masquerade as hardware Reserved Instruction/TLB exceptions.

On entry, Cause.ExcCode is updated. If EXL was clear, EPC/BD are captured and EXL
is set. If EXL was already set, the original EPC/BD are retained. Alignment errors
also update BadVAddr. Pending branch/delay state is discarded before handler fetch.
The event log independently preserves the actual most recent fault location, so
its snapshot can differ from CP0.EPC after nesting or guest MTC0 instructions.

The general vector is `0x80000180` with BEV clear, or `0xbfc00380` with BEV set.
The latter executes installed ROM, or stops on unmapped fetch if none is installed.
General entry with ERL set is
explicitly rejected: level-2 debug/performance/NMI/reset entry is not implemented.
There is no BIOS or general automatic exception handler. A vector-mode test must
supply its own RAM/ROM handler and explicitly choose a recovery EPC before ERET.

The R button selects the mode only for external ELF runs. All bundled programs
configure their own required mode; `system.elf` and `rom_vector.elf` use vectors. Host equivalent:

```sh
build-host/vitasx2_host --vectors path/to/test.elf
```

## References used for the subset

The implementation was checked against the following files at pinned PCSX2
revision `8253ca6ca3508347b09bae31112be734214127b6`:

- [COP0.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/COP0.cpp): MFC0 Status mask, PRId access and ERET return behavior.
- [R5900.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R5900.cpp): selected boot reset constants, exception state and vector addresses.
- [Memory.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Memory.cpp): RAM, scratchpad and ROM alias map.

These references guide a limited standalone implementation. They do not establish
complete hardware accuracy or game compatibility. The lab lacks IOP/VUs, devices,
DMA, graphics, audio, TLB, caches, privilege checks, interrupts, timing and JIT.

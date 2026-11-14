# EE Lab 0.20.0: system subset and boundaries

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
| `0x20000000–0x21ffffff` | SDK uncached RAM view, same backing in this flat lab |
| `0x30000000–0x31ffffff` | SDK UCAB RAM view, same backing without timing/cache effects |
| `0x80000000–0x81ffffff` | RAM KSEG0 alias, data and instructions |
| `0xa0000000–0xa1ffffff` | RAM KSEG1 alias, data and instructions |
| `0x70000000–0x70003fff` | Separate 16 KiB scratchpad, data only in this lab |
| `0x1fc00000–0x1fffffff` | Optional 4 MiB ROM, read/fetch only |
| `0x9fc00000–0x9fffffff` | Same ROM, KSEG0 alias |
| `0xbfc00000–0xbfffffff` | Same ROM, KSEG1 alias |
| `0x1000f000`, `0x1000f010` | INTC STAT/MASK, naturally aligned 8/16/32-bit data accesses |
| `0x9000f000`, `0x9000f010`, `0xb000f000`, `0xb000f010` | Same INTC registers via KSEG0/KSEG1 |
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
Since 0.79.0, after 0x1fffffff comes the selected RAM view 0x20000000.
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
PS2 power-on reset or reset any IOP/VU state or model a complete device reset. Version 0.17.0
also clears its two limited INTC registers in both reset profiles. The ELF reset keeps its
existing zero Status/FCR31 and diagnostic stop mode.

Config (register 16, selector 0) resets to 0x440 in both profiles. Version
0.16.0 adds masked writes and subsequent reads of the stored value, with the
usual signed-word transfer and preserved upper 64 bits. No cache machinery
or mode effects of the stored Config bits are modeled.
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
existing ERET ErrorEPC return is exercised. The original thirteen ELF programs
are retained; version 0.16.0 adds the separate control program below.

## ROM file diagnostics in 0.15.0

`load_rom_file()` accepts exactly 4 MiB of raw bytes, preserving CPU/RAM/old ROM
on rejection. A successful install does not reset CPU state. Frontends explicitly
select the limited boot reset after success. The L button loads the original
`app0:boot.rom`; UP probes `ux0:data/VITASX2/boot.rom` with SELECT cancellation
and a one-million-instruction cap. Only the built-in fixture receives the boot
verifier's PASS result; external probes log the stop without a compatibility verdict.
Version 0.15.0 kept 298 CPU groups and thirteen ELFs. Native I/O and CLI controls
are documented in [ROM_PROBE.md](ROM_PROBE.md).

## Config and EI/DI in 0.16.0

MTC0 Config stores `(low32(rt) & ~0xfc0) | 0x440`, preserving the fixed cache-size
fields while replacing every other bit. MFC0 reads this state. Writes from r0
therefore restore 0x440; reads to r0 discard the result. Both lab and boot resets
restore 0x440. This follows pinned `WriteCP0Config()`; it does not implement
cache operations, endianness changes or timing effects. Rare Config storage is
placed after scratchpad to retain existing hot register/RAM field offsets.

Canonical EI=0x42000038 and DI=0x42000039 update only Status.EIE (bit 16).
They are permitted when EDI (bit 17), EXL or ERL is set, or KSU (bits 3–4) is zero.
Otherwise they leave Status unchanged, including in nonzero/reserved KSU mode 3.
EI sets EIE; DI clears it. IE (bit 0), masks and all other state are preserved.
These state rules follow pinned COP0.cpp and R5900.h; encodings follow the
COP0_C0 table. Version 0.18.0 adds instruction-boundary INTC delivery below;
no cycle/event scheduler or exact interrupt latency is implemented. General CP0 privilege enforcement remains outside the lab.
Noncanonical forms stop as unsupported before writes. Valid commands may run
in delay slots; untaken likely branches annul their effects normally.

At release 0.16.0, fourteen new groups brought the total to 312. Config tests cover all 65536 low-word
patterns, random high bits, sign extension, zero/repeated transfer registers,
reset and malformed selectors. EI/DI tests cover the full KSU/EDI/EXL/ERL/EIE/IE
truth table, unrelated state, malformed encodings, branch budgets and an
exception-handler/ERET sequence. `control.elf` checks 31 instructions, all 28
scratchpad bytes, Config=0x440 and Status=0x20010. At that release there were fourteen bundled ELFs.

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
| Config | 16 | Stored value (reset `0x00000440`) | Store masked value (see above) |
| ErrorEPC | 30 | Current ErrorEPC | Store value |

Other registers, nonzero transfer selector/reserved bits, TLB operations, Count,
Compare, performance counters and interrupt sources other than INTC are unimplemented.
Status stores do not provide complete privilege, memory-mode, interrupt or
coprocessor-enable enforcement. ELF lab reset uses Status=0, not PS2 power-on state.

ERET transfers directly to ErrorEPC and clears ERL when ERL is set. Otherwise
it transfers to EPC and clears EXL. It has no delay slot. ERET inside a delay
slot is rejected without modifying CP0 return state.

## INTC register subset in 0.17.0

Physical INTC_STAT at `0x1000f000` reads a 32-bit latch; writing ones clears
those positions (`status &= ~value`). INTC_MASK at `0x1000f010` reads a 16-bit
mask zero-extended to 32 bits; writes toggle only its low 16 bits through XOR.
KSEG0 and KSEG1 aliases share the same state. Both reset profiles clear both
registers. The state follows scratchpad/Config in the object so the hot CPU/RAM
field offsets and RAM-first instruction fetch stay unchanged.

At release 0.17.0 only exact aligned 32-bit data accesses were modeled: LW/LWU/LWC1 and SW/SWC1.
Version 0.19.0 adds byte/halfword access as described in [INTC_LANES.md](INTC_LANES.md).
In the original 0.17.0 profile, byte, halfword, doubleword, quadword and all unaligned merge accesses stopped as
lab address errors before device effects. Scalar alignment exceptions still
occur first. This deliberately limited bus-width profile does not claim that
real hardware lacks other access widths. Instruction fetch, ELF entry/PT_LOAD
validation, and bulk RAM copy/zero helpers exclude these registers.

`request_intc(bit)` is an explicit synthetic test input: it coalesces raw latch
positions 0–31 and rejects larger indices. These are storage positions, not a
validated peripheral source enumeration. No running devices generate requests.
`intc_pending()` reports only `(status & mask) != 0`. In 0.17.0 it was a raw
query without CPU delivery. Version 0.18.0 adds the separate boundary profile
below; no timer or live peripheral is scheduled.

At release 0.17.0, sixteen new groups brought the total to 328, covering all 65536 low-word
MASK and STAT write patterns, high bits, aliases, reset, raw input validation,
unsupported widths, merges, r0, signs, delay slots, budgets, likely annulment,
alignment exceptions and transactional ELF rejection. Native ROM file snapshots
also preserve nondefault INTC state through rejected/successful installations.
`intc.elf` is the fifteenth bundled program: the harness seeds raw positions 2
and 9, then the guest checks seven scratchpad words over 28 instructions. Final
STAT=0, MASK=4, pending=false, v0=0 and a0=4. These seeded positions carry no
claim about actual device routing. The original boot ROM bytes and its
46-instruction file-backed test remain unchanged; CTest now runs 20 cases.

## Instruction-boundary INTC delivery in 0.18.0

Before fetching each instruction, a nonzero raw INTC line is accepted only when
Status.IE (bit 0), EIE (16) and IM2 (10) are all set, and EXL/ERL are both clear.
KSU is not an additional gate in this selected profile, following pinned
`cpuIntsEnabled(0x400)`. MTC0 Status, EI/DI and ERET are therefore effective at
the next boundary. A cached raw-line byte uses existing padding before the RAM
pointer; request/STAT/MASK/reset operations update it. Status itself is checked
live, including direct host edits. The no-line path avoids reading cold INTC
register storage; RAM and PC field offsets remain unchanged.

Entry records an event with Cause=0x400 (IP2, ExcCode=0), plus BD when the next
instruction is a pending delay slot. EPC is that instruction's PC, or PC-4 for
that slot. Cause is replaced with this selected INTC cause, Status.EXL is set,
and BadVAddr and unrelated registers remain unchanged. The interrupt vector is
`0x80000200` with BEV clear or `0xbfc00400` with BEV set, following pinned
`cpuException()`. General synchronous exception vectors remain `0x80000180` and
`0xbfc00380`. This is entry-time Cause recording, not continuous Cause.IP wiring.

Diagnostic mode stops before fetching any instruction. Vector mode discards
the pending branch, enters the vector and fetches its handler on the next step.
The entry is one bounded work step but **zero guest instructions**. `run(n)`
performs at most n such steps, so a zero budget cannot accept an IRQ and a
repeated entry/ERET loop remains bounded. BREAK/cancelled/stopped CPUs do not
accept another IRQ. Missing vector memory stops on the subsequent fetch.
A synchronous fault already being handled keeps its existing EXL behavior.

Entry does not acknowledge INTC_STAT. The guest must write ones to clear it
or change the mask; EXL blocks recursive acceptance meanwhile. ERET clears EXL
and resumes EPC; an unacknowledged line re-enters at the next boundary. If entry
interrupted a pending delay slot, returning to EPC replays its branch and slot.
Untaken likely branches annul their slots before the next boundary as usual.

This is a deterministic lab profile, **not cycle-accurate interrupt timing**.
It deliberately omits PCSX2's event scheduling and four-cycle scheduling request,
counter HOLD side effects, real peripheral routing, DMA IRQs, Count/Compare,
IOP synchronization and other external interrupt lines. Only synthetic raw INTC
requests are available. No BIOS boot or game compatibility follows from this.

Eighteen new groups bring the total to 346. They cover all gate combinations,
KSU/BEV, raw-line changes, stop/vector modes, ROM/missing vectors, W1C/ERET,
retriggering, guest Status/EI/DI/MASK changes, delays/likely annulment, unmapped
fetch ordering, budgets and reset/ELF isolation. The earlier raw-pending group
now uses disabled IE to test suppression. `interrupt.elf` is program 16: a
synthetic bit-2 request enters a bundled original handler at 0x80000200. It checks
23 guest instructions, five scratchpad words, v0=0x2468, Cause/a0=0x400,
Status=0x10401, EPC=0x00100020, one dispatched event and acknowledged STAT.
CTest now has 21 cases. The original boot.rom bytes and its 46 instructions stay
unchanged. The 0.18.0 device feedback passed all checks but showed a 7.7%
throughput loss; the following revision addresses the observed layout change.

## IRQ code placement in 0.18.1

The user's 0.18.0 Vita result passed 346 groups, all 16 ELFs and file-backed
BOOT ROM, but benchmark throughput fell from 4.187 to 3.865 guest MIPS (medians
238831 to 258759 us, about 7.7%). The precise runtime cause remains unproven.
Inspection of the pinned ARM build also showed that normal RAM-success fetch
branched over a ROM fallback block inserted before the common decode path.

Marking the already out-of-line `take_intc_interrupt()` as `gnu::cold` makes
GCC treat its call edge as unlikely (see the [GCC attribute documentation](https://gcc.gnu.org/onlinedocs/gcc/Common-Attributes.html)). In the pinned VitaSDK GCC 15.2 Release build,
this places the IRQ call block after normal decode and restores contiguous
RAM-success fetch/decode: the range-failure branch goes to the out-of-line ROM
fallback, while successful RAM translation falls directly into the instruction
load. Stack allocation stays 40 bytes; PC/RAM/raw-line offsets stay 744/780/777.

The pending-line byte is still checked before each instruction, and actual IRQ
entry still runs. No Status gate, exception, delay-slot, budget, reset or register
semantics change. There are still 346 groups, 16 ELFs and 21 CTest cases. All ELF
and original boot ROM bytes remain unchanged. Benchmark preparation, warm-up,
five timed loops and Vita controller/yield intervals also remain unchanged.

`builds/performance-0.18.1.json` records the ARM observations and an alternating
native A/B comparison (process-median medians 5609 us before, 5608 us after;
essentially unchanged on that host). Native x86 timing cannot establish Vita recovery, and a
branch-layout observation does not prove the full cause of the device slowdown.
The subsequent physical 0.18.1 test passed all checks but did not recover speed:
median 3.845 guest MIPS (260096 us), range 3.843–3.846 (260010–260223 us),
about 0.5% below 0.18.0 and 8.2% below 0.17.0. This rules out treating the
observed block-placement change alone as a demonstrated performance fix.

## Inactive-line execution loop in 0.18.2

`step()` retains the 0.18.0 boundary policy: check a pending raw line against
live Status, accept at most one IRQ entry, otherwise decode one instruction.
`execute_instruction()` is a separate noinline decoder with no raw-line check
on its common path. `run()` chooses between public steps while the line is
active and a direct decoder loop while it is clear.

In the 0.18.2 single-threaded model, an aligned word store to INTC_MASK was
the only guest operation that could activate a previously clear line. Version
0.19.0 also permits byte/halfword stores; these use the same yield contract. Scalar
stores return a decoder-yield result whenever the raw line is active after the
write. The completed store still counts exactly one instruction/work unit and
r0 is cleared normally. `run()` then checks IRQ eligibility before the next
instruction. No extra work unit or observable Stop value is introduced by the
yield. An activation in the final budget unit remains pending for the next
call; activation in a completed delay slot enters at the branch target without BD.

Once a handler acknowledges STAT, `run()` can return to direct decoding; ERET
still restores execution before any eligible next-boundary IRQ. A masked but
raw-active line continues to use live per-step Status checks. Host mutations
between public calls are observed when the next call starts. The CPU is not
thread-safe; no live device or asynchronous scheduler currently raises a line
inside the decoder. Any future device/event integration must yield/invalidate
the direct loop when it can activate INTC. The synthetic raw-source model remains unchanged. Version 0.19.0 expands scalar
access widths while retaining merge/64/128-bit rejection.

The decoder's boolean is an internal continuation/yield signal; `step()` still
returns whether the CPU is Running. Public work budgets, PC/fault records,
interrupt Cause/EPC/BD, and zero/stopped-budget behavior retain their earlier
semantics. The optimization adds no CPU fields or IRQ-disabled benchmark mode.
Benchmark code, warm-up, five runs, button polling and Vita yields are unchanged.

Eight new differential groups (354 total) compare `run()` against the earlier
bounded driver calling `step()` for each work unit. Every group uses budgets
0–24 and compares state after each chunk: all GPR/FPR/HI/LO, CP0, exception and
instruction records, INTC and RAM/scratchpad markers. Scenarios cover no-line
branches, vector/diagnostic MASK activation, zero stores, taken delay slots,
KSEG1 SWC1, likely annulment, EI/acknowledgement/ERET, and host requests between
calls. One CPU is reused so Vita never needs a second 32 MiB RAM allocation.
The 16 ELF and original boot ROM bytes remain unchanged; CTest still has 21 cases.

`builds/performance-0.18.2.json` records native A/B timing and inspected ARM loop
code. Native process-median medians were 5398 us before and 5490 us after:
no native speedup was demonstrated. These do not establish physical Vita throughput; the new VPK needs a
hardware benchmark against 0.18.1 (3.845) and 0.17.0 (4.187 guest MIPS).
The subsequent device result passed 354 groups, all 16 ELFs and BOOT ROM:
median 4.118 guest MIPS (242811 us), range 4.114–4.122 (242573–243052 us).
That is 7.1% above 0.18.1 and about 1.6% below 0.17.0; much of the loss recovered
in this series. Exact runtime causation remains unproven.

## INTC scalar lanes in 0.19.0

See [INTC_LANES.md](INTC_LANES.md) for 8/16/32-bit mapping, command semantics
and new tests. There are now 370 groups, 17 bundled ELFs and 22 CTest cases.
The inactive-line execution loop, IRQ entry policy, all 16 prior ELF bytes and
the original 46-instruction boot ROM remain unchanged.

## Independent IOP in 0.20.0

[IOP_SUBSET.md](IOP_SUBSET.md) documents a separate RAM-only IopCpu with
24 groups and an original 409-instruction smoke test. It does not participate
in EE instruction execution, interrupts, ROM probes or scheduling. EE retains
370 groups and all 17 ELF bytes; CTest now runs 24 cases in total.

## Exception modes

The default mode stops and records an exception event, as in the previous release.
The explicit vector mode dispatches INTC as described above and implemented general level-1 exceptions:
alignment errors (Cause codes 4/5), SYSCALL (8), integer overflow (12), and traps (13).
Unsupported operations and unmapped or unsupported MMIO accesses remain lab errors and do not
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
configure their own required mode; `system.elf`, `rom_vector.elf` and `interrupt.elf` use vectors. Host equivalent:

```sh
build-host/vitasx2_host --vectors path/to/test.elf
```

## References used for the subset

The implementation was checked against the following files at pinned PCSX2
revision `8253ca6ca3508347b09bae31112be734214127b6`:

- [COP0.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/COP0.cpp): MFC0 Status mask, Config writes, EI/DI gates, PRId access and ERET return behavior.
- [R5900.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R5900.cpp): selected boot reset constants, exception state/vector addresses, cpuIntsEnabled gates and the event-scheduling rules omitted by this lab.
- [R5900.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R5900.h): Status EIE/EDI/KSU bit positions.
- [R5900OpcodeTables.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R5900OpcodeTables.cpp): EI/DI opcode slots.
- [HwWrite.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwWrite.cpp): INTC STAT write-one-to-clear and MASK low-16 XOR rules.
- [HwRead.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/HwRead.cpp): word and little-endian byte/halfword register reads.
- [Hw.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.cpp) and [Hw.h](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.h): raw latch setting and register addresses; the lab omits the IRQ scheduler.
- [Memory.cpp](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Memory.cpp): RAM, scratchpad and ROM alias map.

These references guide a limited standalone implementation. They do not establish
complete hardware accuracy or game compatibility. The EE lab lacks an integrated IOP/VU system and running devices,
DMA, graphics, audio, TLB, caches, privilege checks, other CPU interrupt sources, timing and JIT.


## Data-cache hit maintenance in 0.77.0

CACHE major opcode 0x2f selects DHWBIN (rt=18), DHIN (1a) and DHWOIN (1c)
with no data/MMIO transaction in this coherent lab. Other modes remain
unsupported. No cache lines, TLB, privilege or hardware timing model is added.
See [the selected contract and SDK checkpoints](EE_CACHE_HIT.md).


## SDK RAM views in 0.79.0

The flat lab preconfigures two bounded32-MiB views at 20000000/30000000.
CPU access, ELF metadata/overlap checks and HLE stack/callback guards share
canonical RAM addresses. Native TLB/cache/acceleration behavior is not added.
See [EE_RAM_ALIASES](EE_RAM_ALIASES.md) for exact boundaries, real RPC
request/reply-wait evidence and regression coverage.


## Explicit TLB descriptor and probe bank

The optional [descriptor bank](TLB_DESCRIPTORS.md) supports TLBR/TLBWI;
[0.95.0 adds canonical TLBP](TLB_PROBE.md) with stored page masks and
ASID/Global lookup. This remains independent of the flat memory bus; address
translation, Random/TLBWR, refill, privilege and pipeline hazards are omitted.


## Read-only TLB address resolution in 0.96.0

[EeTlb::translate](TLB_TRANSLATE.md) returns an ordinary page mapping or a
specific failure classification. It does not change CPU bus dispatch or enter
exceptions; CPU/DMA/HLE keep their prior memory and fetch contracts.

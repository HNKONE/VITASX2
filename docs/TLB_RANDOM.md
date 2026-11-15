# Native Random/Wired and TLBWR — 0.100.0 development

Native EE execution now supports a guest refill handler that installs a
mapping with TLBWR and uses ERET to retry the original load or instruction
fetch. This extends the 0.99 native TLBR/SPR work without switching the
existing SDK HLE example into native execution.

## Selected control and clock contract

| Operation/state | Native CPU behavior |
| --- | --- |
| Fresh bank | Random=47, Wired=0 |
| MFC0 Random (1) | Read-only six-bit index; sample before this instruction's clock |
| MTC0 Random | Explicit Unsupported; no guessed read-only write effect |
| MTC0 Wired (6) | Mask to six bits; accept 0..47, reset Random=47 |
| Wired 48..63 | Undefined hardware range; reject before modifying control state |
| Each counted instruction | Decrement Random, wrapping from Wired to 47 |
| Wired write cycle | Reset has priority; its own cycle does not decrement 47 |
| TLBWR 42000006 | Write to the pre-cycle Random slot; preserve Index and staging words |
| TLBWI | Still uses Index and can explicitly replace a wired entry |
| Data fault / BREAK / counted Unsupported | Counted instruction advances the native clock |
| Unfetched fault / IRQ-only entry / observation / zero budget | No native clock cycle |

This is the existing interpreter convention of **one virtual cycle per
counted instruction**. It is not EE pipeline/cycle accuracy: dual issue,
stalls, hazards, caches and host wall-clock timing are not simulated. Timing
of Random relative to real hardware is not a new compatibility claim.
The selected pre-cycle sampling and Wired reset ordering are deterministic
lab boundaries, independently tested with guest code.

The native execution wrapper owns the clock boundary for both `step()` and
the native `run()` inner loop. It checks the instruction-count delta and
Wired reset generation after executing the instruction. The flat/HLE inner
loop remains separate. Optional timers receive their normal instruction
cycle independently; they do not control Random. Budget splitting therefore
does not change replacement choices.

TLBWR shares the indexed writer's descriptor construction/cache normalization,
but has a separate `random_writes` observer counter. It never changes Index,
PageMask, EntryHi, EntryLo0/1 or explicit MTC0 counts. Indices below Wired
cannot be replaced by TLBWR. No host page-table walker, syscall interception,
PC substitution or synthetic refill result is introduced.

The descriptor bank owns Random, reset generation and random-write count.
A copy has independent clock state. CPU reset retains its established
ownership contract: detach the externally owned bank; a newly created bank
starts at 47/0. Reattaching a retained bank does not silently reset its state.

## Historical profile boundary

Raw `read`/`write` retain the old descriptor lab: Random transfers remain
Unsupported, Wired stays a raw word, and raw Wired writes do not reset a
native clock. Flat CPU execution neither ticks Random nor enables TLBWR.
The normal SDK HLE startup, its 48 indexed writes, 3024 address queries and
previous output artifacts remain the regression reference.

Native `read_native`/`write_native` supply the additional register behavior.
Native accesses reject an invalid raw Wired range, rather than silently
choosing an arbitrary replacement slot; ticking freezes for that range.
Mixing raw descriptor injection with native execution is a diagnostic API,
not an alternative hardware register-write mechanism.

## Automated proof

Mandatory `tlb_random` contains 27 groups;
[versioned results](../builds/validation-0.100.0.md) retain both local reports:

- All 48 Wired bounds, repeated full countdown periods and every eligible
  replacement slot; protected entries remain byte-identical.
- Native read-only/invalid control writes, reserved high bits, reset ordering,
  GPR upper-half preservation, unchanged Index/staging and separate counters.
- Actual guest TLBWR data and SPR accesses, delay/annul slots, privilege and
  canonical-encoding rejection.
- Original guest refill handlers with TLBWR/ERET for data, code and branch
  delay-slot faults. Data retry ends after ten instructions, one fault and
  one random insertion (slot 41); fetch retry uses slot 42 because its
  unfetched fault consumes no instruction cycle.
- Identical state across `step`, budgets 1/2/7/64 and optional timers; IRQ-only
  entry, observation, zero budgets, bank copy/reset and flat-profile isolation.

The required checker and future publisher require the new successful CTest
record, alongside at least 119 tests and all earlier native/SDK/package gates.
The accepted 0.97 device diagnostic and canonical 113-instruction proof stay
unchanged. This is an intermediate automated version: VPK publication is
disabled and no repeat Vita test is requested. CI still builds/verifies the
Vita package with SFO 10.00.

## Primary reference and remaining limits

[SCEI EE Core User's Manual v6.0](https://docs.alexrp.com/mips/ee.pdf), section
3.2, Random on page 64 and Wired on page 68, defines the initial upper bound,
executed-cycle countdown, wired lower bound and reset on Wired writes.
Section 5.3.2 defines random rather than indexed TLB insertion. The undefined
Wired range and read-only Random write are bounded with Unsupported here.

Cycle accuracy, SPR instruction fetch, full cache behavior, level-2 exception
delivery, BIOS boot and game compatibility remain outside this increment.

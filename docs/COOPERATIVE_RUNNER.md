# Cooperative EE/IOP lab execution in 0.27.0

CooperativeRunner takes references to an existing EE and IOP; it does not own,
reset or attach them. The caller owns CPU/bus lifetimes and selects the first
core (EE by default). Runs are single-threaded. This is a bounded work runner,
not a hardware PS2 clock/event scheduler or CPU frequency ratio.

Each run(budget) returns per-call EE/IOP step-attempt counts and a result:

| Result | Meaning |
|---|---|
| Budget | Work ceiling reached; at least one CPU remains runnable |
| Complete | Both CPUs reached the lab BREAK |
| EeFault | EE has another diagnostic stop |
| IopFault | IOP has another diagnostic stop |
| Cancelled | Either CPU is cancelled |

Running and Budget are runnable CPU states. Each selected core receives run(1),
then the other core gets the next turn. The turn survives API calls so splitting
a work budget does not change ordering. A BREAK core is skipped without work;
its peer can finish. A pending SIF signal does not wake a BREAK core. Explicit
caller reset can make it runnable again; runner never resets a guest itself.
No callback, bus access or guest payload copying happens inside the runner.

Before and after every attempt, cancellation has priority, then EE fault, then
IOP fault, then both-complete. A preexisting fault blocks both CPUs before any
work. A terminal state reached on the last permitted attempt is reported as
that state, not Budget. Zero budget inspects status but changes neither CPU,
bus nor turn. An endlessly polling guest returns Budget within the ceiling.
The API does not throw away faults or keep advancing a healthy peer past them.

Work counts differ from retired guest instructions: an IRQ entry or fetch
failure can use one attempt without executing an instruction. Counter totals
are per call, at most budget, avoiding hidden cumulative counter overflow.
The caller can aggregate returned counts if desired. Error precedence is an
explicit lab policy for simultaneous diagnostic states, not hardware behavior.

## Joint SIF fixtures

The polling fixture reuses the original guest programs. The new IRQ fixture
reuses their command/response handler but keeps IOP in a guest BEQ/NOP wait loop
until v0 is produced by that handler. Then it sets a marker and reaches BREAK.
It therefore supports either starting core without a host setup/exchange phase.

Default EE-first, with a 1024-attempt total smoke ceiling:

| Exchange | EE instructions / work | IOP instructions / work | Result |
|---|---|---|---|
| Polling | 22 / 22 | 17 / 17 | Both v0=12345679 |
| IRQ | 24 / 24 | 24 / 25 | Same reply, one acknowledged SBUS IRQ |

Both finish with MSCOM=12345678, SMCOM=12345679, flags/raw CTRL/queue zero.
The IRQ fixture retains MASK=2, I_CTRL=1, Status=401, EPC=00010020 and live
IP2 cleared. IOP-first delivery can occur before a delay slot, so Cause.BD
remains valid event history after acknowledgement. Counts depend on work
ordering; they are not a CPU timing reference or a guest MIPS measurement.
The old 13/11 polled and 15/22 phased IRQ tests are retained unchanged.

The smoke reports SIF RUNNER POLL PASS, SIF RUNNER IRQ PASS and
SIF RUNNER SMOKE PASS. Host: --sif-runner-smoke; Vita: end of DOWN suite.
The 16 runner groups keep SIF at 64; after the local-page additions in 0.28.0,
CTest has 44 cases after the GIF/GS/DMA additions through 0.34.0. Tests cover both starting cores,
budgets 1..32 with identical final state/counts, public step ordering, zero/
stopped work, faults at the budget edge, cancellation, delay diagnostics,
nonterminating guest bounds, queue retention and verifier negative controls.

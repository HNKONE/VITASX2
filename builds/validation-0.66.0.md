# 0.66.0 development validation record — 2026-11-12

This source branch is not a physical Vita candidate. Candidate publication
is disabled; the last accepted device milestone remains 0.63.0.

Before the local execution environment became unavailable, the timer bank
and CPU integration passed43 timer groups. The unchanged official SDK
executable reached the SetSyscall116 stop at0010788c after11395 instructions.
The full post-change Debug/Release suite was not completed locally.

The published branch is accepted only through GitHub Actions, which must:

- Reproduce the original compiled guest and verify all configured79 CTest
  cases in Debug ASan/UBSan and Release, with no skipped/missing cases.
- Run the independent scalar timer oracle, CPU IRQ/ERET and boundary tests,
  plus22 black-box qualification checks and the existing core/graphics tests.
- Build unmodified official PS2DEV v2.0.0 Hello World and verify both raw
  SetupThread and later bootstrap SetSyscall stops, including CP0, GPR,
  timer clock/state, INTC, unchanged source and archive provenance.
- Cross-compile Vita application version06.60 and check ZIP/SFO/bundled
  guest metadata. This is a package check, not execution on a Vita.
- Skip publication because ci/candidate.json keeps publish=false.

The branch's PR and Actions artifacts retain actual acceptance results,
machine-readable checks, full CTest output, raw/bootstrap reports, SDK
provenance and startup/alarm disassembly. See
[EE_TIMERS](../docs/EE_TIMERS.md) for the supported clock/register contract.

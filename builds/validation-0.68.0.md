# 0.68.0 development validation — 2026-11-12

No physical Vita candidate is selected. Publication remains false; the last
accepted device milestone remains0.63.0. No new hardware test is requested.

Local Debug ASan/UBSan and Release each passed all81 configured CTest cases,
with no failures, skipped or missing checks. Local LeakSanitizer was disabled
for this workspace; GitHub CI keeps its normal sanitizer settings. The final
SDK ExitHandler sync/EI/JR variant also passed the36-group interrupt test in
both profiles. Qualification black-box checks now total30.

The unchanged official SDK executable completes special INTC12 registration
and the remaining ordinary alarm-table registration, reaching19276 counted
instructions and21 handled HLE calls. Seven ordinary table updates and eight
completed guest calls are reported. The separate interrupt registry contains
80076478 with one update; its entry/return counters are zero. The next stop is
AddIntcHandler2 (16), INTC11/callback001094c0 in InitTimer at00109774, before main.
The raw SetupThread baseline stays11349 instructions. Both local profiles
passed the exact source/archive provenance and independent work-RAM check
(b962f3d4), without guest or PC/opcode patches.

New coverage verifies live instruction-clock timer3 delivery, complete saved
register state including128-bit lanes, exact delay-slot resumption, selective
I_STAT acknowledgement, masks/status/Vector guards, nested syscall ownership,
fault preservation, immutable return gates, budgets/cancellation and reset/
reload lifecycle. This is a selected HLE dispatch ABI, not native BIOS IRQ
entry or proof that the SDK alarm system works. The SDK sample itself has
not yet enabled interrupts or written timer registers.

The existing GitHub Actions workflow verifies this branch in both host
profiles and cross-compiles a Vita package (application version06.80), with
ZIP/SFO/bundled-guest checks. Actual CI status and its full logs/reports are
available from the branch's Actions run. Intermediate packages remain CI
artifacts; the milestone publisher does not commit a VPK for this version.

See [INTC12_DISPATCH](../docs/INTC12_DISPATCH.md) for the calling convention,
source evidence and remaining INTC11 handler-list/startup work.

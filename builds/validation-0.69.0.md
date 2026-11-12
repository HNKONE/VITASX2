# 0.69.0 development validation — 2026-11-13

Candidate publication remains false. This intermediate source stage does not
request a physical Vita test; the last accepted device milestone remains0.63.0.

Local Release and Debug ASan/UBSan each passed all82 configured CTest cases,
with no failures, skipped or missing checks. The new INTC suite passed44 groups;
the unchanged special INTC12 suite retained36/36. Black-box qualification now
passes34 checks. Both builds completed without compiler warnings. Local
LeakSanitizer was disabled for this workspace; CI retains its normal settings.

Both local profiles rebuilt and qualified the unchanged official PS2SDK
Hello World from the SHA256-pinned PS2DEV v2.0.0 archive. Startup completes
InitTimer and reaches CreateSema (64) at00105874 in InitThread after19429
counted instructions and23 intercepted calls, before main. The expected
registry is ID1/cause11/entry001094c0/arg0/GP0012a270; I_MASK is00000800 and
timer2 mode00000382. Timer reads/writes, complete counters, CP0 and handler
registry are required exactly. No IRQ has been delivered by the SDK probe.
The raw SetupThread stop remains11349 instructions. Independent reconstruction
of the guest-copied original SDK work blobs still matches b962f3d4; guest,
opcode and PC patch flags remain false in provenance.

Coverage includes all32 registry slots, ordered and cross-cause insertion,
resource failures, stale IDs, sign-extended errors, idempotent/negative mask
calls, callback filtering/ABI, negative chain termination, live timer2 delivery,
per-callback and final register restoration, guest queue mutation and slot
reuse, nested syscalls, delay slots, native fallbacks, fast-loop polling with
no clock attached, faults, cancellation and reload/reset ownership.

This is a selected HLE callback ABI with a null third/native-frame argument;
it is not native BIOS IRQ dispatch or full SDK timer callback compatibility.
Only a single enabled pending source can be dispatched. See the detailed
[contract and limitations](../docs/INTC_HANDLERS.md).

The existing GitHub workflow runs both host profiles and SDK qualification,
and cross-compiles/verifies the Vita package (application version06.90).
Actual CI status, full logs, machine-readable results and intermediate package
are available in the branch Actions runs. The publisher is intentionally
skipped; no new milestone VPK is committed to builds for this version.

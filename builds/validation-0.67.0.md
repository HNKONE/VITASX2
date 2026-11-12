# 0.67.0 development validation — 2026-11-12

No physical Vita candidate is selected. Candidate publication remains false;
the last accepted device milestone remains0.63.0.

Local Debug ASan/UBSan and Release each passed all80 configured CTest cases,
with no skipped/missing checks. Local LeakSanitizer was disabled for the
workspace; GitHub CI retains its normal sanitizer settings. New coverage is
35 dispatch groups and4 black-box gate checks (26 qualification checks).

The unchanged official SDK executable reaches14797 instructions, six table
updates, seven guest calls/returns, depth zero and peak depth one. Its two
original work blocks produce RAM FNV-1a32 b962f3d4, independently reconstructed
from the ELF. It stops at SetSyscall116 with arguments300/80076478, before main.
Both raw and HLE qualification checks preserve source/archive provenance.

GitHub Actions verifies the published source in both host profiles and
cross-compiles the Vita package (application version06.70), including
ZIP/SFO/bundled-guest checks. The branch PR and Actions artifacts contain the
actual run status, machine-readable results, full logs, reports and provenance.
Package checks do not establish execution on physical Vita hardware.

See [SYSCALL_DISPATCH](../docs/SYSCALL_DISPATCH.md) for the supported contract
and the remaining INTC12 installation/interrupt-return work.

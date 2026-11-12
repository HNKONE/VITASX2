# VITASX2 0.64.0 development validation — 2026-11-12

Base: `codex/milestone-homebrew-0.63.0`,commit
`ac67931779152af9de96e3df793d9a9e5b4a6917`.
Development branch: `codex/ps2sdk-startup-0.64.0`.
**No new VPK candidate;ci/candidate.json has publish:false.**

Incoming targeted physical0.63.0 result passes:9844 instructions,
26 DMA transfers/610 qwords,26 GIF packets,193 primitives,12289 writes,
color951421c6/deptha267a7a2,COMPILED HOMEBREW PASS. The photo agrees with
the8x8 colored tile grid and cyan point. The incoming log does not rerun
the full regression suites. Its12162 us /0.809 guest MIPS measures the
graphics fixture and is not directly comparable with the integer benchmark
or game FPS. The physical receipt is appended to validation-0.63.0.md.

This development step adds bounded external-ELF qualification and loader
ISA/ABI/file validation. Local GCC14 Debug ASan/UBSan and Release both
pass **77/77 CTest**. Qualification reports pass14 black-box checks;
EE ELF profiles pass15 groups. Prior compiled-guest and subsystem checks
continue to pass. Local LeakSanitizer is disabled because of sandbox
process-tracing limits;ASan/UBSan remain active. No compiler warnings or
sanitizer findings are reported in the passing builds.

The unchanged standard SDK debug/helloworld example is built with the
pinned official PS2DEV v2.0.0 archive (SHA-256 checked) and its original
source,Makefile,startup and libraries. Both local host profiles reproduce
its first missing kernel service:SetupThread60 at PC00100eec,opcode0c,
after11349 instructions. Cause20/EPC00100eec,one undispatched exception;
zero DMA,GIF or pixel work. BSS clearing reaches the syscall normally.
The JSON report retains exact GPRs,CP0 and the last32 execution attempts.
The expected blocker check passes;**SDK emulation remains blocked**.
Local machine-readable observations: [Debug](ps2sdk-startup-Debug-0.64.0.json),
[Release](ps2sdk-startup-Release-0.64.0.json),
[verified input provenance](ps2sdk-provenance-0.64.0.json).
See [full scope and inputs](../docs/PS2SDK_STARTUP.md).

Every push/PR now runs both host profiles plus the same pinned SDK probe.
A changed stop or missing coverage fails the probe for review. Artifacts
retain qualification.json,provenance.json and startup-disassembly.txt,
in addition to JSON/JUnit/full regression logs and the prior native image.
The SDK ELF is built in CI and is not republished as a working demo.

The publication gate is deliberately disabled for this development step.
Vita cross-compilation/package verification may run as CI checks,but no
0.64.0 VPK is committed to builds or requested for manual testing. The
next implementation target is functional root-thread/kernel startup,
followed by the unchanged sample's next compatibility requirement.

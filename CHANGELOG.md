# Changelog

## 0.2.0 — 2026-11-09

- Add 27 mechanically extracted PCSX2 MMI operations with alias/zero-register checks.
- Implement LQ/SQ and eight little-endian unaligned scalar merge operations.
- Implement six checked integer arithmetic operations, 12 traps, and SYSCALL
  diagnostic exception snapshots with EPC/BD/BadVAddr. No CP0 vector dispatch yet.
- Add raw COP1 register/memory transfers; FPU arithmetic remains unsupported.
- Expand the self-test from 27 to 49 groups, including all 108 MMI destination cases.
- Add a 22-instruction bundled integration ELF with exact result checking.
- Make host ELF checks require correct stop, PC, instruction count and registers.
- Log reported device/firmware and write `test-0.2.0.log`, preserving the older log.
- Keep title ID `HNKVITA02`, bump package version to `00.20`.

Device feedback for 0.1.0: all 27 checks passed; the bundled smoke ELF returned
5050 after 403 instructions. The loop benchmark reported 3.760 guest MIPS.
User's firmware photo shows `3.65 変革-2`; the exact PCH model is unconfirmed.
Version 0.2.0 still requires device testing.

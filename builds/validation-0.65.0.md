# 0.65.0 development validation — 2026-11-12

This branch is not a physical Vita candidate. `ci/candidate.json` keeps
`publish: false`; the last accepted physical milestone remains 0.63.0.
No new VPK is committed to builds and no device retest is requested.

## Implementation and validation

The explicit root bootstrap HLE implementation was checked in source commit
`ca3844dc44d5e07d0f228602260382fdc1861d30`. Subsequent corrections identify
the next register as timer 3 T3_MODE, without changing emulation behavior.

- Local Debug (ASan/UBSan, LeakSanitizer disabled for the workspace): 78/78
  CTest cases passed, zero skipped or missing. Local Release: 78/78 passed.
- New coverage includes 35 bootstrap groups and 18 black-box qualification
  checks. Existing compiled graphics still matches all reference surfaces,
  9844 instructions, 26 DMA transfers, color hash 951421c6 and depth a267a7a2.
- Official unmodified PS2DEV v2.0.0 Hello World is built using its original
  source and Makefile. Raw execution retains the 11349-instruction syscall
  60 stop. Explicit HLE handles calls 60, 61, 100 and reaches InitAlarm's
  T3_MODE read at PC 00101174 / address 10001810 after 11382 instructions.
  Root SP/GP, heap, zero CP0 exceptions and zero graphics activity match
  the pinned specification in ci/ps2sdk-probe.json. It has not reached main.
- [GitHub Actions 43283922601](https://github.com/HNKONE/VITASX2/actions/runs/43283922601)
  completed successfully on that implementation: both 78-case host profiles,
  both raw/HLE SDK probes, reproducible compiled guest, and Vita package
  metadata/bundled-guest verification (application version 06.50).
  The CI Debug job uses its normal sanitizer configuration.
- CI artifacts retain checks.json/XML, full CTest logs, raw and bootstrap
  qualification JSON, SDK provenance/disassembly and the checked package.
  Package generation is a cross-compilation check, not execution on Vita.

[PR #48](https://github.com/HNKONE/VITASX2/pull/48) contains the current source,
CI status and the supported profile. See [ROOT_BOOTSTRAP](../docs/ROOT_BOOTSTRAP.md)
for contracts, primary references and the remaining timer/alarm startup work.

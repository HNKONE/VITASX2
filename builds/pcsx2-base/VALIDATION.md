# PCSX2 source base — validation

Branch: `codex/prebild-pcsx2-base`, based on prebild 0.53.0.

## Verified

- The complete official PCSX2 source is referenced as a Git submodule at `upstream/pcsx2`, commit `c8081bf5d63b1b83b77112632e1113a25b81058c`.
- The dependency is unmodified. HEAD, clean tracked/untracked state and 17 SHA256 source hashes passed the source-lock check. This check covers source integrity, not emulator correctness.
- Root CMake defaults to `VITASX2_BACKEND=PCSX2` and creates an ExternalProject for the actual upstream source. The actual build command enters that upstream CMake tree and fails on missing PNG, rather than building the legacy emulator.
- Backend/source selection integration: **9/9** command-level checks passed, including default PCSX2 selection, correct build targets, explicit LAB selection, missing/wrong source rejection, invalid backend rejection and explicit Vita-port rejection.
- Selected unchanged legacy regression checks: **3/3 CTest** (`prebild_settings`, `prebild_iso`, `smoke_elf`) passed under the existing ASan/UBSan build with the local LeakSanitizer tracing workaround. The unchanged baseline had 64/64 checks in the preceding prebild release; this change does not claim another full local run.
- Existing VPKs and their sources remain available. No new VPK is produced by this source-integration change.

## Actual build blockers — failures, not successful port tests

| Attempt | Result |
|---|---|
| Unchanged PCSX2 native configure | Failed: missing PNG development package, required version 1.6.40+ |
| `pcsx2_backend` actual build entry | Failed at the same upstream dependency check |
| Unchanged PCSX2 with VitaSDK | Failed: unsupported `Generic` platform |
| Unchanged upstream architecture check with VitaSDK | Failed: unsupported `armv7-a`; actual target pointers are 4 bytes |

The full PCSX2 engine has **not** been compiled or executed in this environment. No actual BIOS or game boot was tested. The existing prebild VPK still contains LAB and is not a PCSX2 port.

CMake 4.4.4, native GCC 14.2, ARM VitaSDK GCC 15.2 were used for these probes. GCC is accepted with a warning by upstream but is not its supported desktop compiler; the documented desktop build uses Clang.

`report.json` records the failed commands and their nonzero return codes. Paths in saved logs were shortened to `<repository>`, `<VITASDK>` and `cmake`; error results were preserved. The source/dispatch CI job validates the dependency and dispatch only. A green source/dispatch check must not be presented as a successful PCSX2 or Vita build.

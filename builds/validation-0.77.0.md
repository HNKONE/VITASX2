# VITASX2 0.77.0 validation — 2026-11-13

Branch: `codex/cache-hit-0.77.0`, based on 0.76.0 commit
`7fac4381c702c0723cd77f650d92af00e67dcf17`.
Application version: `07.70`. Candidate publication: disabled.

## Local checks

| Check | Result |
| --- | --- |
| Unmodified 0.76.0 Release baseline | 89/89 CTest; exact old SDK blocker reproduced |
| New CACHE suite linked to old core | 3/13 groups pass; 10 expose missing support |
| 0.77.0 Release | 90/90 CTest, no skips; 13/13 CACHE groups |
| 0.77.0 Debug ASan/UBSan | 90/90 CTest, no skips; 13/13 CACHE groups |
| Pinned SDK qualification, both profiles | Raw, absent-peer, completed CACHE and later SIF DMA syscall checkpoints pass |
| SDK execution reports across profiles | All four JSON execution reports identical |
| Upstream code, SoftFloat and generated reference vectors | Build-time checks pass |
| Build diagnostics and whitespace | No compiler warnings; git diff --check passes |

Local GCC: 14.2.0; CMake: 4.4.4; guest compiler: pinned Zig 0.13.0.
Release CTest: 8.81 s; Debug CTest: 80.25 s in this workspace.
Local LeakSanitizer cannot run under the workspace's ptrace supervision;
the first default run reports that limitation. The successful local Debug
run uses `ASAN_OPTIONS=detect_leaks=0` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. Address and undefined
behavior instrumentation remain enabled. CI's sanitizer settings are unchanged
and retain the normal leak check.

## Independent guest inputs

- Original compiled freestanding homebrew ELF SHA256:
  `6791aa24adefe05fe84174e93719410fbf07dfc0c882e0e9ee21abe3c6716ffa`.
- PS2DEV archive: pinned 2.0.0, verified SHA256
  `c8e5dedccf62084d476894e88cd0451b57f1ed288e741eb3c1263010aaffc028`.
- SDK sample source hashes are checked before rebuilding; no source, guest
  opcode or EE PC patch is applied. SDK ELF file hashes differ between local
  output directories because the unchanged build embeds debug paths; runtime
  qualification reports are identical. Each provenance records its exact ELF.

## Exact SDK boundaries

1. Raw ELF: genuine SetupThread(60), PC `00100eec`, 11349 instructions.
2. Bootstrap without IOP peer: bounded CMDINIT wait, 50000 instructions,
   1416 register reads, zero readiness/mailbox/software values and exceptions.
3. Seven decoded IOP fixture instructions post real bridge SMCOM/CMDINIT.
   A 104-attempt EE phase executes the original `bd180000` CACHE at `00107a18`.
   Budget PC `00107a1c`, 50104 cumulative instructions, zero exceptions.
4. An additional 18 attempts reach `sceSifSetDma`(119), PC `00108e64`,
   opcode `0000000c`, 50122 cumulative instructions. CP0 Cause `20`,
   EPC `00108e64`, Status `12`, one native exception. SIF0 packets, DMAC
   callbacks and graphics transfers/writes remain zero.

The last boundary is an expected unsupported service, not successful emulation
of the sample. `main`, SIF DMA submission, RPC and a native IOP runtime remain
future work. The register peer is original test code rather than an IOP OS.

The existing GitHub workflow rebuilds Debug/Release and Vita independently;
the new CACHE test is mandatory in its coverage guard. Both peer reports,
their original instruction traces and provenance are uploaded as CI artifacts.
The VPK is cross-built and checked by CI as an intermediate package. No VPK is
selected for publication in `builds`, and no physical Vita retest is requested.

Contract: [EE_CACHE_HIT](../docs/EE_CACHE_HIT.md).

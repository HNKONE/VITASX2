# 0.83.0 validation

Branch: `codex/empty-rom-fileio-0.83.0`, based on published0.82.0 commit
`e3ce5b235f8fca98764e381cef95f3732d227996`.
Manual Vita candidate publication remains disabled.

## Local evidence

- Release: all96 configured CTests executed and passed; none skipped.
- Debug ASan/UBSan: all96 configured CTests executed and passed; none skipped.
  This workspace uses ASAN_OPTIONS=detect_leaks=0 locally; CI keeps its normal
  sanitizer/leak configuration.
- New mandatory iop_fileio_rpc:25 endpoint/ABI/namespace/pointer/overlap/
  mode/budget/observation/negative groups passed.
- All39 canonical SDK execution reports match byte-for-byte between both
  profiles. All27 previous reports remain unchanged from0.82.0.
- Pinned archive/source/ELF verification and every qualification assertion
  passed. No compiler warnings or git diff --check failures.

The selected original IOP program advertises an owned empty-rom0 FileIO
endpoint, reads the SDK's genuine CALL arguments, and builds result data,
read metadata and RPC END commands with decoded instructions. The SDK binds
and completes OPEN(-ENOENT), small invalid-fd READ(0 bytes, pinned behavior)
and CLOSE(-EBADF). No file descriptor or ROM contents are fabricated.

Host transport commits the actual IOP-produced streams before a selected
SIF0 IRQ. Guest callbacks signal completion semaphore20 and the RPC waiter;
root selection waits until callback return. Full GPR/CP0 restoration,
cleared packet pointers, rearmed receiver and unchanged14-byte ROM-name
buffer are checked at the return boundaries.

The SDK stops at its original SD to GS CSR12001000, PC00100fe0, after64209
instructions. The SD is in the JAL GsPutIMR delay slot; neither that branch
target nor SetGsCrt has executed. Five SIF0 callbacks returned and four
waiters woke. All six SIF1 batches/608 payload bytes completed. There is no
native CP0 exception event, graphics output or manual device test needed.

The new core API retains the earlier Command/AbsentBind modes. The selected
FileIO program is single-client, read-only and empty; malformed/unselected
requests produce a diagnostic rejection without committing reply/state.
It does not import SDK source, access host files, provide a BIOS/ROM image,
execute native IRX/IOP OS services or implement native DMA9/10 scheduling.
See [the contract](../docs/EMPTY_ROM_FILEIO.md).

## Remote checks

The branch workflow rebuilds the original guest reproducibly, runs all host
and SDK checks in both profiles, and builds/validates the real ARMv7 VPK.
Exact-head CI results and package metadata are recorded in the PR after
workflow completion. Publication into builds remains disabled for this
intermediate milestone.

# Selected GS control initialization profile (0.84.0)

The explicit untimed lab bank is selected with `Cpu::attach_gs_control`.
Ordinary raw ELF loading on host and Vita does not enable it. CPU reset
detaches it without changing an externally held device; `GsControl::reset`
restores bank state and counters.

| Register | Address | Selected access | Read | Write |
| --- | --- | --- | --- | --- |
| CSR | `12001000` | aligned 32/64-bit at base | `551b4000` | RESET bit 9; commands are non-retained |
| IMR | `12001010` | aligned 32/64-bit at base | mirrors CSR | `(value & 1f00) \| 6000` |

KSEG0/KSEG1 aliases use existing CPU canonicalization. Byte/halfword,
upper-lane, quadword and merge accesses reject before any command effects.
Other privileged addresses remain unmapped. Reads are side-effect-free;
`imr()` is a host observer, distinct from native MMIO readback.

CSR ID 55, revision 1b and empty FIFO bit 14 follow the selected PCSX2 reset
profile. No GS event producer exists: SIGNAL/FINISH/HSINT/VSINT/EDWINT remain
zero. Acknowledgements are idempotent, FIELD/NFIELD do not advance, and FLUSH
has no queued work in the synchronous lab model. No GS IRQ is fabricated.

CSR RESET restores IMR to 7f00. Attached `GifGs` soft reset discards partial
GIF parsing, vertices and IMAGE upload state, and restores existing lab
render defaults. Every word of the separate 64x64 color/depth/texture targets
and all cumulative observations are preserved. DMA, RAM, CP0, kernel and SIF
are unaffected. This does not claim hardware GS reset defaults, shared VRAM,
display timing or DRAM refresh behavior. Full `GifGs::reset` continues to
initialize targets and clear counters; both paths share render/parser setup
without an extra runtime framebuffer or copying target arrays.

## SDK evidence

`vitasx2_fileio_tests --sdk-gs-control ELF REPORT` selects the bank before
execution. It uses the unchanged pinned Hello World ELF, original decoded
empty-rom0 IOP peer and existing bounded SIF transports. No EE code,
registers, PC or syscall results are patched during execution.

Every pre-CSR checkpoint equals its FileIO counterpart after removing only
the added device observer. The old FileIO profile still stops at SD
`fe021000`, PC 00100fe0 after 64209 instructions. In the new selection, the
same SD executes in a JAL delay slot and naturally enters the SDK GsPutIMR
stub. LI v1,113 and SYSCALL execute; the native syscall exception remains at
001058d4 after 64211 instructions (Cause 20, EPC 001058d4, one event).

IMR remains 7f00 with one write and one reset. Argument a0 is ff00 and RA is
00100fe4; GPR data other than v1 matches the previous final boundary. Five
SIF0 callbacks returned, four waiters woke, and six SIF1 batches / 608 bytes
completed. There is no SDK graphics output. GsPutIMR/GetIMR ABI and SetGsCrt
remain future work requiring independent semantic evidence.

## Verification and scope

Mandatory `gs_control` has 22 groups: complete 16-bit IMR inputs, CSR
non-reset inputs, widths/aliases, rejected addresses and lanes, scalar
execution, merge/quadword rejection, JAL and annulled slots, precise EPC/BD,
render/parser reset, target/counter preservation, DMA isolation, IMAGE24
partial-byte cancellation, device lifetime and step/fast/timed/split budgets.
Existing host and pinned SDK checks remain mandatory in Release and Debug
ASan/UBSan. CI compiles and validates a real ARMv7 VPK. Candidate publication
remains false; no manual Vita test is requested for this intermediate step.

Primary reference: PCSX2 commit
[c83f7bd88f27f10f865942d2fc38cc7695f250c5](https://github.com/PCSX2/pcsx2/tree/c83f7bd88f27f10f865942d2fc38cc7695f250c5),
[GS.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS.cpp)
(gsCSRwrite, IMRwrite, gsRead32/64),
[GS.h](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS.h)
(tGS_CSR::Reset, tGS_IMR::reset),
[GSState.cpp](https://github.com/PCSX2/pcsx2/blob/c83f7bd88f27f10f865942d2fc38cc7695f250c5/pcsx2/GS/GSState.cpp)
(GSState::Reset preserves local-memory contents). This bounded device is
original code; vendored source hashes are unchanged. SDK archive, source
and ELF provenance remain enforced by the existing qualification tool.

The additional 0.85.0 KernelImr selection is documented in
[GS_IMR_SYSCALLS.md](GS_IMR_SYSCALLS.md). Registers remains the default;
all checkpoints in this 0.84.0 contract remain mandatory.

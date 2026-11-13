# Retained IMR kernel ABI (0.85.0)

`GsControl::Profile::KernelImr` explicitly adds four kernel services to the
existing untimed CSR/IMR bank. Registers remains the default profile, so
old raw, FileIO and CSR-only execution reports retain their earlier stops.
Selection happens before guest execution; no EE code, PC or syscall result
is patched during a qualification run.

| Service | ID in low 32 bits of v1 | Argument | Low 64-bit v0 result |
| --- | --- | --- | --- |
| GsGetIMR | 112 | none | retained mask |
| GsPutIMR | 113 | low 64 bits of a0 | mask before the write |
| iGsGetIMR | -112 | none | retained mask |
| iGsPutIMR | -113 | low 64 bits of a0 | mask before the write |

All other CPU data, including the upper 64-bit v0 lane, is preserved by the
native HLE operation. Results zero-extend the bank's 32-bit mask. Put uses
the existing hardware normalization `(value & 1f00) | 6000`, ignores other
bits and increments the ordinary bank write count. Get does not issue an
MMIO read: native IMR MMIO reads continue to mirror CSR. There is one shared
normalized bank, not an independent software shadow retaining reserved bits.
This is the selected lab contract, not complete native BIOS equivalence.

The bootstrap must have an established root, normal stop-mode exception
handling and no EXL/ERL or syscall delay slot. Positive services reject
inside an interrupt callback before effects. Negative services are allowed
there; the original guest callback writes its result and returns through
the existing dispatcher with complete interrupted CPU restoration. A guest
SetSyscall override still takes precedence over the native positive service.
Invalid contexts retain normal CPU syscall exceptions; no fabricated error
or success value is returned. No GS IRQ/event, video mode or drawing is
created by mask operations.

CSR RESET restores the shared hardware mask while preserving cumulative
get/put counters. Explicit device reset clears bank/counters and retains its
immutable selection. CPU reset or accepted reload detaches the process
bank; rejected reload preserves it. Externally held bank instances survive.

## ABI evidence

The primary PS2SDK source at commit
[631461f08e9586d31972b9a88a4b1b11a93e1026](https://github.com/ps2dev/ps2sdk/tree/631461f08e9586d31972b9a88a4b1b11a93e1026)
provides complementary evidence:

- [kernel.h](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/include/kernel.h)
  declares 64-bit arguments/returns for the four functions.
- [screenshot.c](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/debug/src/screenshot.c)
  saves the result of GsPutIMR and later passes it back to restore the old
  mask. This is the return-value evidence; a void setter would not suffice.
- [kernel.S](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/src/kernel.S)
  and [syscallnr.h](https://github.com/ps2dev/ps2sdk/blob/631461f08e9586d31972b9a88a4b1b11a93e1026/ee/kernel/include/syscallnr.h)
  define the positive/negative IDs and normal syscall/JR wrappers.

`tools/qualify_ps2sdk.py` also extracts all four actual wrapper objects from
libkernel.a in the project's hash-pinned v2.0.0 SDK archive. Each full object
SHA256 and its exact four .text instructions must match the specification.
Those wrappers load v1, execute SYSCALL, then JR ra and its NOP delay slot.
The host test executes all four identical encodings from a normal JAL.
Reference source is not imported into the emulator or substituted into the
unchanged SDK executable. Existing vendored PCSX2/SoftFloat hashes stay intact.
The hardware mask normalization remains the PCSX2-based 0.84.0 contract.

## Unmodified Hello World checkpoints

| Boundary | Instructions | PC | Effect |
| --- | ---: | --- | --- |
| Before GsPutIMR SYSCALL | 64210 | 001058d4 | one CSR reset, zero IMR calls |
| After handled SYSCALL | 64211 | 001058d8 | previous mask 7f00 in v0, one put |
| After original JR/NOP | 64213 | 00100fe4 | natural return to init_scr |
| Next native syscall stop | 64219 | 00105834 | SetGsCrt, ID 2 |

The put argument is ff00, and the normalized mask remains 7f00. Return-value
unit tests use differing old/new masks across the entire 16-bit input space,
so they do not rely on this sample's coincidentally unchanged effective mask.
Every pre-call RPC/FileIO checkpoint equals the CSR-only selection after
removing the new get/put observer. At syscall completion and return, no CP0
exception event occurred; all GPR data except low v0 matches the pre-call
state. The next genuine native exception belongs to SetGsCrt (Cause 20,
EPC 00105834, one event). Five SIF0 callbacks returned, four waiters woke,
and all six SIF1 batches / 608 bytes completed. Graphics remain unchanged.

SetGsCrt arguments are interlace 1, mode 2 and field 0. This version does not
fake SetGsCrt success, program display registers or advance scanout timing.
It therefore remains an intermediate host qualification step and does not
require manual Vita testing. CI builds/verifies a real ARMv7 VPK while
`ci/candidate.json` keeps publication into builds disabled.

Mandatory tests cover the full mask input space, old-mask exchange semantics,
all four SDK wrapper encodings, normal/nested/IRQ contexts, native faults,
GPR/FPU/control preservation, MMIO sharing, resets/reloads, untouched buffers,
DMA/IRQ isolation and step/fast/timed/split-budget equivalence. Both Release
and Debug ASan/UBSan also run every pre-existing host and SDK check.

The 0.86.0 KernelCrt extension is described in [GS_CRT.md](GS_CRT.md).
KernelImr retains the native SetGsCrt stop and all checkpoints above.

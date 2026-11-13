# 0.72.0 development validation — 2026-11-13

Candidate publication is false. This intermediate change adds process-local
OSD configuration to the opt-in HLE bootstrap; ordinary Vita ELF launch remains
raw. No new physical device test or manual-test VPK is selected here.

Release and Debug ASan/UBSan each passed all 85 configured CTest cases without
failed, skipped or missing cases. New OSD coverage passed 28 groups; black-box
qualification passed 48 checks. Existing thread/semaphore, EE/IOP/SIF/GIF and
compiled graphics tests stayed enabled. Local LeakSanitizer was disabled for
the workspace; CI retains its normal settings. Both builds were warning-free.

Both profiles rebuilt the unchanged official PS2SDK Hello World from the
SHA256-pinned PS2DEV 2.0.0 archive and reproduced both baselines. Raw mode still
stops at SetupThread after 11349 instructions. The explicit HLE profile now
completes `_InitSys` and reaches unsupported BGEZAL/BAL in `_init`, before main:
PC 0011e370, opcode 04110001,36528 counted instructions,125 handled services,
zero CPU exceptions, zero graphics writes. The qualifier independently matches
the blocker to `_init+8` and the original opcode in the sample ELF.

Observed OSD word 00012018 has four reads/two writes, preserving the SDK's
original version-probe restoration. The128-byte extended bank is all zero,
with one read/no writes. The service getter result is selected system-config
zero, not a transfer byte count. Exact counters, full bank contents, CP0,
timers, INTC, handlers, semaphores and thread records are checked automatically.

The root remains current 1, with two switches/one blocking wait and child 2
waiting in KernelTopThread on semaphore 1. The SDK has created 18 semaphores,
including libc locks. Its original tlbsrc is now guest-copied to75000; the
qualifier reconstructs the work window from that and the two earlier SDK blobs
and requires hash fb32452b. Registered TLB helper addresses do not establish TLB
instruction or mapping compatibility. No guest source/PC/opcode patch is used.

OSD tests cover all 32 basic bits, every extended-bank byte, byte offsets,
KSEG aliases, clipped transfers ending at the final RAM byte, valid empty
transfers, invalid transactional ranges, negative bounds, native exception
guards, void/all 128-bit return preservation, ordinary capsules, IRQ rejection,
handler override priority and process ownership across reset/reload.

Branch Actions independently rebuild the guest, run both host/SDK profiles and
cross-build/check an intermediate VPK (application version 07.20). CI logs,
reports and artifacts carry its actual results. The milestone publisher is
skipped; no new VPK is committed to builds for a physical device test.

Contract, source references and limitations: [OSD_CONFIG](../docs/OSD_CONFIG.md).

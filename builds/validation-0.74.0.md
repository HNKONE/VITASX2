# 0.74.0 development validation — 2026-11-13

Candidate publication remains false. Ordinary Vita ELF launch stays raw;
this intermediate SIF0 device stage requests no physical device test.

Local Release and Debug ASan/UBSan each passed all 87 configured CTest cases
without failed, skipped or missing cases. The new mandatory SIF0 receive test
passed 42 groups; black-box qualification passed 62 checks. Existing EE branch,
OSD, scheduler/semaphore, IOP/SIF and compiled graphics coverage stays enabled.
Both builds were warning-free. Local LeakSanitizer was disabled for this
workspace; GitHub CI retains its normal settings.

Both profiles rebuilt the unchanged official PS2DEV 2.0.0 Hello World from the
checksum-pinned archive. Raw mode still stops at SetupThread after 11349
instructions. HLE now reads SIF0 CHCR, executes the original SetDChain stub and
arms the real device. Its next native blocker is AddDmacHandler 18 for channel 5:
PC 00108654, opcode 0000000c, 37235 instructions, 127 handled services, six cache
syncs and one syscall exception. Main and graphics have not executed.

The exact receiver baseline is CHCR 184, MADR/QWC 0, one read/write/start,
zero stops/packets/tags/payload, D_CTRL 0/D_STAT 0 and no native IRQ routing.
Thus the SDK is genuinely waiting for input; no DMA data/completion is invented.
The qualifier checks the original SIF0 address/load sequence, syscall stubs,
handler symbol/argument and full state. The existing original BAL/NOP checkpoint,
thread/semaphore/OSD/timer/INTC records and work hash fb32452b remain required.

Automated device tests transfer normal and CNT/END/IRQ-tagged packets into EE
RAM, including full 128-bit payloads, zero-QWC END, exact RAM tail and maximum
64 tags/1024 payload quadwords. A malformed late range, mode, tag, size or
terminator leaves earlier destination bytes and all device counters unchanged.
Tests verify shared GIF/SIF0 W1C/XOR flags through an actual GIF transfer,
legacy GIF-only behavior, abort/ownership/reset/reload guards, merge access
rejection and actual positive/negative syscall behavior in interrupt callbacks.

This selected API consumes complete explicitly supplied packets. It does not
execute IOP DMA9, stream a FIFO, route native DMAC interrupts, initialize an IOP
runtime or implement RPC. The device/packet boundary is ready for that work.
No BIOS, guest PC/opcode or successful IOP-ready response is fabricated.

Branch Actions independently rebuild the guest, execute both host/SDK profiles
and cross-build/check an intermediate VPK (application 07.40). Reports/logs and
package artifacts carry its actual result; the milestone publisher is skipped.

Contract and references: [SIF0_DMA](../docs/SIF0_DMA.md).

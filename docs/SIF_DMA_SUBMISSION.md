# 0.78.0: bounded SIF DMA submission and explicit IOP delivery

The historical RAM-alias stop below advances in [0.79.0](EE_RAM_ALIASES.md),
which sends the actual RPC initialization request and observes its reply wait.

The bootstrap implements `sceSifSetDma`(119), `sceSifDmaStat`(118), and the
exact interrupt forms -119/-118. Successful submission returns a positive
process-local transfer handle backed by owned payload bytes. A pending handle
reports 1; completed or unknown handles report -1 with the signed integer ABI.
The upper 64-bit return lane is preserved. A full queue or payload allocation
failure returns zero, so callers can observe real backpressure.

This is an explicit whole-batch laboratory transport. It does not implement
native EE DMA6/IOP DMA10 registers, FIFO tags, D_CTRL gating, DMA timing,
completion IRQ routing, a SIFCMD server, RPC replies or an IOP operating system.
Submission alone never marks data delivered or pretends that IOP replied.

## Selected descriptors and queue

`SifDmaTransfer_t` is four little-endian words: source, destination, size,
attributes. The descriptor table must be a complete word-aligned EE main RAM
span. There are at most 16 descriptors per batch, eight queued batches, and
16384 aggregate payload bytes per batch. Positive logical sizes round up to
16-byte units; **all rounded source bytes, including padding, are copied**.
Padding is not zero-filled or synthesized. Source buffers must be 16-byte
aligned and completely backed by EE RAM, including its existing KSEG aliases.
Destination addresses are word-aligned physical IOP RAM spans below 2 MiB;
IOP mirrors, KSEG aliases, scratch, ROM, MMIO and wraparound are not selected.

Accepted attribute values are 0, INT_O(4), ERT(40), and ERT|INT_O(44), in hex.
ERT may appear only on the final descriptor. INT_O is preserved as delivery
receipt metadata; it does not raise a fake native IOP DMA IRQ. INT_I(2), unknown
bits and early ERT remain unsupported. Invalid descriptors/counts/ownership
retain the native syscall failure, before queue state changes. Validation
includes the whole table and every rounded source/destination range, even
when the queue is full. Zero-count/zero-size BIOS quirks are not implemented.

An accepted batch owns immutable snapshots of all bytes and descriptor fields.
Later guest buffer/table reuse cannot alter it. Handles increase without reuse;
exhausting the positive integer range applies backpressure instead of wrapping.
The ring releases each batch only after actual delivery, preserving FIFO order.
There is no separate command decoder or command-specific success shortcut.

`Sif1Dma::receive(ee,iop,receipt)` is an explicit consumer seam. The current
sender and receiver must attach the exact transport and its exact mailbox
bridge. Every destination is preflighted before the first write; commit then
copies direct RAM spans in descriptor order, including overlapping spans.
Only this completed copy removes the batch, updates delivered byte counters
and marks its handle complete. The receipt records actual handle, byte and
descriptor counts and requested INT_O flags. It never advances either CPU,
changes an EE PC/opcode, touches INTC/CP0, or manufactures an interrupt.

Bootstrap reload creates fresh send state alongside its fresh SIF bridge.
Rejected reload preserves prior state. EE CPU reset detaches the process
transport; a retained old object cannot deliver through a replaced attachment.
Session exit restores the caller's explicit prior transport. Raw ELF launch
does not enable the process sender or HLE calls. IOP attachment follows its
existing shared-mailbox convention and must be explicitly rebound after an
accepted process reload. The transport keeps no raw CPU lifetime pointers.
Normal service forms reject protected interrupt callback ownership; the exact
negative forms operate inside the existing DMAC callback capsule. Root,
EXL/ERL and delay guards and positive guest override precedence are retained.

## Unmodified PS2SDK evidence

All earlier raw SetupThread, real BAL, absent-IOP CMDINIT polling and completed
CACHE checkpoints remain checked. After seven decoded IOP fixture instructions
post their real mailbox response, qualification observes the following phases:

| Phase | Counted EE instructions | Observation |
| --- | ---: | --- |
| Before submit | 50121 | PC 00108e64, original sceSifSetDma syscall is next; queue empty |
| After submit | 50122 | PC 00108e68, original syscall fetched/counted; v0=1, one pending batch |
| Next genuine boundary | 50155 | sceSifInitRpc+b0 at 00105fd0 reads unsupported RAM alias 20123f10 |
| Explicit consumer | unchanged | Copies queued32 bytes into IOP RAM at 18000; handle1 completes |

The actual SDK descriptor has source `00124f80`, destination `00018000`,
logical size20, rounded size32 and attributes44. Its wire hash is `b3c480ba`.
The five logical SIFCMD words are `00000014 00000000 80000002 00000000 20125200`:
an INIT_CMD header and the SDK's own uncached receive-buffer address. The three
padding words `00000000 00000001 00000000` also reach IOP unchanged. Fixture
setup never constructs or replaces SDK packet bytes or patches SDK sources,
EE registers or instructions; the transport copies the actual source snapshot.

The bounded consumer is deliberately invoked only after observing the pending
batch and the later real boundary. Twelve further original IOP fixture
instructions then load all eight delivered words (19 cumulative IOP
instructions, zero exceptions). Independent Python checks match the SIFCMD
header, the original `pktbuf` symbol, every word, source payload hash, handle,
pending/completed counters, and unchanged EE/graphics/IRQ state after delivery.
The IOP reader is original test code, not a native DMA10 engine or runtime.

The new stop is an unsupported `0x20000000` RAM alias, not an RPC response or
a successfully reached `main`. CP0 has zero native exceptions and the exact
faulting opcode is `8c430010`. EE bootstrap has1550 handled calls; SIF0 packet,
native DMAC callback and graphics counters remain zero. Both pending and
delivered reports plus the earlier phases are uploaded by CI and preserved
in provenance. Candidate publication stays disabled; no Vita retest is selected.

## Regression coverage and references

The mandatory `sif1_dma` host test has29 groups covering rounded real bytes,
immutable buffers, decoded IOP loads/stores, descriptor ordering/overlap,
exact boundaries/limits, aliases, atomic rejection, attribute patterns,
full-queue backpressure, ring/handle reuse, ownership/reset/reload, raw mode,
actual normal/interrupt syscalls, override and exception guards, protected
DMAC callbacks, and step/run/budget equivalence.

- Installed checksum-pinned PS2DEV2.0.0 headers, static library stubs and the
  unchanged rebuilt Hello World. Archive/source hashes remain in
  `ci/ps2sdk-probe.json`.
- [PS2SDK SIF DMA descriptor and attribute API](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/include/sifdma.h)
- [PS2SDK original SIFCMD construction](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/src/sifcmd.c)
- [Play! PS2OS.cpp at 1aba038](https://github.com/jpd002/Play-/blob/1aba03844b08324ba99224f69cb8de5eb66357bc/Source/ee/PS2OS.cpp):
  integer return/status convention, source/destination alignment and rounded
  transfer size. No timer-based completion approximation is imported.
- [PCSX2 Sif1.cpp at d983b2b](https://github.com/PCSX2/pcsx2/blob/d983b2b0665c40acb0455433eb656eebcb9efaf2/pcsx2/Sif1.cpp):
  native FIFO/DMA6/DMA10/interrupt behavior that remains outside this seam.
  No additional upstream implementation is copied.

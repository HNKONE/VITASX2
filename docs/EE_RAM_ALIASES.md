# 0.79.0: coherent SDK RAM aliases and a genuine RPC reply wait

The flat EE lab adds the two SDK virtual RAM views to the existing physical
and KSEG views. Each range resolves to the same 32 MiB allocation, for data,
instruction fetch, host copy/zero helpers and main-RAM span checks.

| Virtual range | Selected backing |
| --- | --- |
| 00000000–01ffffff | Physical RAM |
| 20000000–21ffffff | SDK UNCACHED_SEG RAM view |
| 30000000–31ffffff | SDK UCAB_SEG RAM view |
| 80000000–81ffffff | Existing KSEG0 RAM view |
| a0000000–a1ffffff | Existing KSEG1 RAM view |

These are explicitly preconfigured lab mappings. They do not implement TLB
entries, page permissions, native exception/refill behavior, caches, bus
acceleration or hardware timing. PCSX2's native mapping model starts these
virtual regions unmapped and depends on guest/kernel TLB setup; this change
does not pretend to execute that setup. Both SDK views are coherent here,
as are the lab's existing RAM views.

## Boundaries and shared validation

Only the two new 32 MiB ranges are translated. Addresses at 22000000 or
32000000 and other virtual regions cannot wrap into RAM. Complete spans are
checked against the remaining backing bytes before a load, store, PT_LOAD or
bulk operation. Guest alignment faults still report the original virtual
BadVAddr and precise EPC/BD; LQ/SQ and merge operations retain their existing
align-down/byte-lane behavior. Reset still clears the single RAM allocation.

MMIO decoders retain their own strict register/KSEG mapping. For example,
3000f000 is ordinary RAM at physical f000 in this profile; it must not
acknowledge INTC at 1000f000. Likewise 30006000 cannot push the GIF FIFO,
and 3000a000 cannot start GIF DMA. Scratch, ROM and HLE gates do not gain
new aliases outside the selected ranges. Physical ROM ending at 1fffffff
is now followed by RAM view 20000000; a span crossing that boundary still
rejects. The boot ROM alias ending at bfffffff is followed by unmapped c0000000.

ELF overlap checks and image metadata use the same canonical physical RAM
addresses as the CPU. Entry and PT_LOAD may use different valid views of the
same instruction, but overlapping segments cannot hide behind different
aliases. Root argument BSS, executable callback checks and thread stack
validation share this normalization. In particular, a new stack cannot alias
code, a descriptor, the root argument buffer, the root stack or a dormant
child's reserved stack. Saved guest pointers and PCs retain their virtual
values. Root stack/heap address restrictions otherwise remain as before.

CPU pointer arguments to the SIF submission seam can use the new RAM views.
Hardware DMA MADR/TADR and SIF0 destination fields remain physical addresses;
the change does not broaden those fields. A real GIF transfer still sees
the same bytes when a CPU stored its packet through an SDK view. IOP memory
translation is separate and does not gain EE SDK aliases.

## Unchanged SDK progression

Earlier raw SetupThread, absent-peer CMDINIT, BAL, copied-kernel-work, CACHE,
before-submit and first-enqueue checks remain. After the same decoded IOP
register fixture responds, the unchanged PS2DEV 2.0.0 Hello World now executes
the original LW at sceSifInitRpc+b0 (00105fd0, opcode 8c430010), reading through
20123f10. A required checkpoint ends immediately after that instruction at
PC 00105fd4, 50155 counted EE instructions and zero native exceptions.

Guest SDK code then clears the busy flag and semaphore field in all 32
64-byte RPC table entries through its uncached table pointer 20123f00. It
submits a second real SIFCMD packet with logical size 16, source 00123f40,
IOP destination 18000, attributes 44 and payload hash c613dac6. Its four words
are `00000010 00000000 80000002 00000001`: INIT_CMD with opt=1, the RPC
initialization request. The earlier opt=0 command remains first in the queue.

At 60122 instructions the qualifier observes a bounded real reply wait in
sceSifGetSreg, reached by the original branch at sceSifInitRpc+170. Sreg0 and
software RPCINIT remain zero; two actual requests are pending, no transfer
has been marked complete, and there are zero native exceptions/graphics
transfers. Budget PC 00107e48 is the next instruction; opcode 00042080 records
the last executed SLL. This is not an unsupported instruction or a success.

Only after recording that state does the explicit SIF1 consumer deliver the
two requests in FIFO order. Decoded original IOP fixture instructions read
all eight words of the first packet and all four of the second before the
destination is reused. The IOP has executed 27 cumulative instructions with
zero exceptions. These fixtures do not implement a SIFCMD server or an IOP OS.
Both receipts contain real copied bytes; no response or readiness flag is
synthesized. Delivery changes only send-transport state in the EE reports.

After both requests have been delivered, another 1000 EE instructions still
wait on sreg0 with RPCINIT zero. Counts reach 61122 without an exception,
new syscall, graphics transfer or invented reply. Thus receiving an EE request
does not silently satisfy the required IOP response. `main` is still unreached.
Native DMA6/DMA10, IOP command handling and a real return reply remain future
integration work.

CI validates each checkpoint against original ELF symbols/opcodes and pinned
source/archive hashes, checks table initialization and both complete packet
payloads with independent hashes, and uploads the alias/delivery/wait reports.
No source, instruction, EE PC or guest packet byte is patched by fixture setup.
Ten execution JSON reports are checked locally across Debug and Release.

## Regression coverage and references

The new mandatory `ee_ram_aliases` test has 24 groups covering exact ranges,
all five views, scalar/COP1/LQ/SQ/merge accesses, fetch and guest code reuse,
alignment and branch-slot diagnostics, MMIO isolation, ROM/gate/IOP boundaries,
ELF metadata and all 25 cross-alias overlap pairs, actual root/callback/child
execution, root argument and stack guards, SIF pointer arguments, physical DMA
fields, real GIF DMA visibility and step/clock/budget equivalence. Existing
ROM, INTC, GIF and DMA negative cases now explicitly verify ordinary RAM
behavior inside these new views and preserve their strict device checks.

- Checksum-pinned installed PS2DEV 2.0.0 `ee/include/kernel.h` defines
  UNCACHED_SEG as OR 20000000 and UCAB_SEG as OR 30000000. The unchanged
  SDK runtime and its original disassembly supply execution evidence.
- [PS2SDK kernel.h](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/include/kernel.h)
- [PCSX2 Memory.cpp at 8253ca6](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Memory.cpp):
  documented RAM views and distinction from the native virtual/TLB setup.
  No additional upstream implementation is copied.
- [Existing SIF submission contract](SIF_DMA_SUBMISSION.md).

This intermediate step does not select a manual Vita test. Candidate
publication remains disabled; CI independently cross-builds and validates
the intermediate VPK. Normal Vita ELF launch remains the explicit raw lab.

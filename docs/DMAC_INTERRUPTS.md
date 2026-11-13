# 0.75.0: selected DMAC interrupts and guest handlers

Historical SDK blocker:0.76.0 implements SIF register services and validates
the real wait plus a decoded IOP register peer. See [SIF_REGISTERS](SIF_REGISTERS.md).

The extended GIF/SIF0 controller now supplies a separate EE DMAC interrupt
line. Its actual completion flags can reach native CP0 interrupt entry or
the explicit bootstrap's bounded guest handler queue. INTC retains its own
line and dispatcher; SIF0 is not connected to a synthetic INTC latch.

## Hardware boundary

Pending channels are `D_STAT & (D_STAT >> 16) & 0x24`, gated by D_CTRL.DMAE.
Only implemented GIF (channel 2) and SIF0 (channel 5) are selected. DMAC delivery
uses CP0 IM1/IP1(bit11, cause 0x800), with live IE/EIE enabled and EXL/ERL clear.
INTC still uses IM0/IP0(bit10, cause 0x400). No native D_ENABLE suspend, other DMA
channels, bus-error line or cycle/event scheduler is added by this version.

The extended controller is polled at instruction boundaries. This observes
external packet completion and control/mask changes without a stale cached
completion bit. Selecting it through the graphics attachment enables the
boundary wrapper; the legacy GIF-only raw loop keeps its original profile.
Normal raw ELF sessions still choose that legacy controller.

A native IRQ entry fetches/counts no guest instruction or timer tick. It records
the current PC or interrupted branch EPC/BD, retains BadVAddr, sets EXL and
selects the common interrupt vector 0x80000200 (BEV:bfc00400). Stop and Vector
modes remain explicit. Native entry never acknowledges the device. Guest
vector code can acknowledge D_STAT and execute ERET to resume. If both raw
INTC/DMAC lines are pending and at least one CPU mask permits delivery, native
cause retains both IP bits. Changing DMAE or a mask never invents completion.

## Bootstrap calls

| Service | v1 ID | Selected result |
| --- | ---: | --- |
| AddDmacHandler / AddDmacHandler2 | 18 | Positive process handle; capture channel/address/arg/GP |
| RemoveDmacHandler | 19 | Remaining handler count on the selected channel |
| _EnableDmac | 22 | 1 if mask changed, otherwise 0 |
| _DisableDmac | 23 | 1 if mask changed, otherwise 0 |
| _iEnableDmac | -28 | Exact selected negative enable variant |
| _iDisableDmac | -29 | Exact selected negative disable variant |

A root and extended controller are required. Only channel 2/5 are accepted;
unsupported channels, code pointers, insertion anchors, handles or capacity
return sign-extended -1 without partial queue/mask updates. Upper 64 v0 lanes
are preserved. There are 32 slots, with positive increasing IDs that do not
recycle on removal. DMAC and INTC have separate handle namespaces.

Registration takes channel(a0), executable/work-window address(a1), insertion
anchor(a2) and opaque arg(a3), with current GP captured. Anchor 0 inserts at the
front, -1 at the back, and a live ID before that element in the global queue.
The classic SDK three-argument call shares this syscall and may leave a3 stale;
it is captured opaquely rather than dereferenced or silently normalized.
Mask calls toggle only a mismatched upper D_STAT bit; they preserve low flags.
Common HLE delay-slot/EXL/ERL/Vector guards and custom syscall precedence remain.

## Guest callback ownership

A single pending implemented channel with valid registered callbacks may enter
the bootstrap dispatcher. Multiple channels, mixed controller lines, unknown
sources, missing callbacks and Vector mode retain native traps and pending
state. The dispatcher snapshots matching IDs in queue order and acknowledges
only that channel's low flag before invoking guest code. Other flags/masks
are preserved. No CPU exception event is fabricated for this explicit HLE entry.

The callback receives channel(a0), signed 32 arg(a1), null native-frame address
(a2) and captured signed 32 GP. It executes ordinary EE instructions and returns
through the existing immutable IRQ gate. A negative signed 32 v0 stops the chain;
otherwise it continues to still-live snapshot IDs. New handlers wait for the
next event; removed handles cannot reappear through slot reuse.

The protected capsule restores every 128-bit GPR, HI/LO, COP1/accumulator/control,
SA, selected CP0/Config and exact PC/next-PC/delay-slot triple. RAM, DMA progress,
global masks/flags, instruction count and timer progress are never rolled back.
Nested ordinary syscall capsules retain return ownership. A new guest exception
prevents the protected gate from hiding the fault. There is no nested HLE IRQ
capsule or invented native BIOS register frame.

Interrupt-safe semaphore signal can wake a thread during a DMAC callback.
Scheduling waits for callback return and then for the interrupted delay slot,
if present. That slot executes once before switching, even without an attached
timer. Timer3, general INTC and DMAC activity/counters are reported separately.

## Original SDK evidence and limits

The unchanged checksum-pinned PS2DEV 2.0.0 Hello World now registers its real
`_SifCmdIntHandler` at 001087e0, captures GP 0012a270 and opaque arg 00125020
(`sys_cmd_handlers`), and enables channel 5's mask. The next stop is
`sceSifGetReg`(122), PC 001079b4, after 37265 instructions and 129 handled calls.
Its argument is SIF_SYSREG_SUBADDR(80000000), before main or graphics.

Exact state includes one handler/update/mask change, D_STAT 00200000, pending 0,
zero IRQ/callback events, and armed SIF0 CHCR 184 with no packets. D_CTRL is still
zero. No IOP-ready response, register value or packet is invented. The qualifier
checks the original Add/Enable/GetReg stubs, handler/arg/GP symbols, complete
controller/queue state and earlier original BAL/NOP checkpoint. Raw SetupThread
still stops after 11349 instructions; work-window hash fb32452b is unchanged.

Qualification adds `dmac_dispatch` (null in raw sessions) and reports actual
SIF0 native IRQ routing capability. The original sample has no DMA source
packets, so its zero callback count is required, not treated as a successful
communication result. IOP packet production and SIF register services remain
the next integration work. Normal Vita ELF launch remains raw; no physical
device test is requested for this intermediate stage.

## References and automated checks

- [Pinned PCSX2 pending/gating/cause behavior](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/Hw.cpp)
- [Pinned PCSX2 CP0 interrupt enables](https://github.com/PCSX2/pcsx2/blob/8253ca6ca3508347b09bae31112be734214127b6/pcsx2/R5900.cpp)
- [Play! selected queue/callback conventions](https://github.com/jpd002/Play-/blob/master/Source/ee/PS2OS.cpp)
- Pinned installed PS2SDK `kernel.h`/`syscallnr.h` and unmodified sample ELF.

The new mandatory test covers 36 groups: queue bounds/order/stale IDs, separate
namespaces, mask commands, full context restoration, actual SIF0/GIF completion
callbacks, native gates/vectors/ERET/EPC/BD, mixed-source fallback, exception
ownership, process reload, nested syscall return, deferred thread wake and
run/step/budget equivalence. Black-box tests also execute a guest GIF transfer
and observe its real callback/report, including an active IRQ budget checkpoint.

# Selected untimed TV CRT initialization (0.86.0)

`GsControl::Profile::KernelCrt` inherits the IMR ABI and explicitly adds
SetGsCrt, service 2. Registers and KernelImr remain separate selections with
their old checkpoints. Normal raw ELF loading on host/Vita does not select
this HLE profile. No EE code, PC, GPR or syscall return is patched during
qualification.

## Native operation

The lower 32 bits of a0/a1/a2 must be interlace 0/1, mode 2/3 (NTSC/PAL) and
field 0/1 (FIELD/FRAME), respectively. All other tuples reject before effects;
there is no silent truncation to a supported mode. Upper register data is
preserved. The SDK declares a void return: both V0 lanes and all other
CPU data remain unchanged by the native operation.

A bootstrap root and selected device are required. Delay slots, EXL/ERL,
vector exception mode and interrupt callbacks retain normal CPU exceptions.
Guest SetSyscall override precedence is unchanged. Negative service aliases
and unselected display modes are not handled.

The operation commits the settled values of six registers together:

| Register | Address | NTSC interlaced FIELD, component output |
| --- | --- | --- |
| SMODE1 | 12000010 | 0000000742804504 |
| SMODE2 | 12000020 | 0000000000000001 |
| SRFSH | 12000030 | 0000000000000008 |
| SYNCH1 | 12000040 | 0007f5b61f06f040 |
| SYNCH2 | 12000050 | 000000000033a4d8 |
| SYNCV | 12000060 | 00c7800601a01801 |

GCONT samples bit 3 (`videoOutput`) of the established OSD word on each
call. It selects RGB 0/component 1. It does not change existing OSD data.
SMODE2 retains INT and FFMD; DPMS is zero. SMODE1's settled PRST/SINT are
clear. Both PAL and NTSC have progressive/noninterlaced and interlaced
parameter rows; FIELD/FRAME is independently retained. The 16 combinations
including both color routes are verified from independent field packing.

This is an untimed state operation. It does not emulate PLL settling,
transient bus writes, IOP DVE programming, analog output or scanout events.
No GS IRQ is fabricated. PMODE, DISPFB and DISPLAY remain unmapped; no
read circuit or new rendering target is introduced. Existing separate
64x64 color/depth/texture arrays, partial GIF stream, DMA and RAM are intact.

## Timing-register MMIO and lifetime

Only KernelCrt exposes the six base addresses above, at aligned 32/64-bit
widths and existing KSEG aliases. Reads mirror CSR, following the selected
PCSX2 bus behavior; `crt().registers` is a host observer of the actual bank.
A 64-bit write replaces a word; a 32-bit write preserves its upper 32 bits.
Direct writes invalidate `configured` while retaining the last requested
parameters and increment a separate CRT MMIO counter. Other lanes, subwords,
quadwords, merges, register gaps and display addresses reject atomically.

The existing `writes` observer remains the CSR/IMR count. `crt_sets` counts
native configurations; `crt_writes` counts direct timing-register writes.
CSR RESET clears all timing values and mode validity while retaining
cumulative observations. Explicit device reset also clears counters and
retains the immutable profile. CPU reset/accepted reload detaches the
bank; rejected reload preserves it, and externally held instances survive.

## Primary evidence

TV parameters and settled PRST/SINT behavior are independently derived from
Sony's published GPLv2 PS2 Linux driver,
[drivers/video/ps2gs.c at c192f83a4890cf522237f1300913531d2f53e55a](https://github.com/azagramac/linux-kernel-playstation2/blob/c192f83a4890cf522237f1300913531d2f53e55a/drivers/video/ps2gs.c),
blob 8055307e769f829c923193c14283dea4b6622423. The NTSC/PAL rows agree between
syncdata0 and syncdata1; setcrtc_old provides field-mode, color-route and
settled sync-start behavior. This implementation uses the parameter facts
in original bounded code, without importing the driver or SBIOS.

PS2SDK at
[631461f08e9586d31972b9a88a4b1b11a93e1026](https://github.com/ps2dev/ps2sdk/tree/631461f08e9586d31972b9a88a4b1b11a93e1026)
supplies the void prototype (`ee/kernel/include/kernel.h`), service ID and
wrapper, `ee/kernel/include/osd_config.h` videoOutput bit, and public GS field
packing (`common/include/gs_privileged.h`). Its `ee/graph/include/graph.h`
defines FIELD 0 and FRAME 1. Existing PCSX2 GS.cpp/GSRegs.h references from
[GS_CONTROL.md](GS_CONTROL.md) establish the read mirrors and register fields.

The hash-pinned SDK's actual SetGsCrt.o and its four .text instructions are
verified independently, then compared with the linked Hello World stub.
No different executable is linked or substituted.

## Unchanged SDK boundaries

| Boundary | Instructions | PC | Observed state |
| --- | ---: | --- | --- |
| Before SetGsCrt SYSCALL | 64218 | 00105834 | no CRT configuration |
| After handled SYSCALL | 64219 | 00105838 | six timing values, void return preserved |
| After original JR/NOP | 64221 | 00100ff4 | returned to init_scr |
| Next device-access stop | 64226 | 00101004 | SD ff62 to PMODE 12000000 |

The original request is interlace 1/mode 2/field 0 with component output from
OSD. Every earlier FileIO/IMR checkpoint equals the old selection after
removing only the added CRT observer. The operation and natural return
preserve all GPR/FPU/control data. No CP0 exception event occurs through the
next device-access stop. The SDK's original instructions construct ff62 and
execute the PMODE store; the missing device access remains visible.
Five SIF0 callbacks returned, four waiters woke, and six SIF1 batches /
608 bytes completed. Graphics remain unchanged.

Mandatory CRT tests cover all 16 valid combinations, all 16-bit invalid input
values, OSD bit isolation, context/override/void ABI, actual wrapper encodings,
MMIO widths/aliases/merge rejection, resets/reloads, untouched rendering/DMA,
and step/fast/timed/split-budget equivalence. Release and Debug ASan/UBSan
also run every existing host and SDK check. CI builds/validates a real ARMv7
VPK; publication remains disabled and no manual Vita test is requested.

The later [0.87.0 KernelDisplay selection](GS_DISPLAY.md) adds a separate
display bank; KernelCrt alone retains the contract and PMODE stop above.

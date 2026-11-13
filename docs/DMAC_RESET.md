# Selected DMA reset — 0.81.0

Historical0.81.0 boundary below. In0.82.0 the selected idle DMAC path can
process an absent-server reply and resume the waiter; see
[idle RPC binding](IDLE_RPC_BIND.md). FileIO itself remains unavailable.

The unchanged pinned PS2SDK debug/helloworld now passes `DmaReset` inside
`init_scr` in the existing kernel-entry HLE experiment. It preserves SIF0,
enters `GetRomName`, queues a real FileIO RPC BIND, and blocks waiting for
the absent IOP FileIO service. No graphics have been drawn yet.

## Register contract

The bootstrap/shared `DmacRegisters(true)` profile adds these five exact
32-bit addresses. The legacy GIF-only profile keeps them unmapped.

| Address | Selected initialization operation |
| --- | --- |
| `1000a080` | Accept the SDK's zero store to the unused GIF channel slot |
| `1000e020` | Zero D_PCR priority/arbitration configuration |
| `1000e030` | Zero D_SQWC interleave configuration |
| `1000e040` | Zero D_RBSR MFIFO ring-size configuration |
| `1000e050` | Zero D_RBOR MFIFO ring-base configuration |

Each slot accepts zero and reads back zero in this bounded profile. A
successful write increments `initialization_writes`; reset clears that
observation. Nonzero writes fail before any counter/device/memory change.
Interleave, MFIFO, priority arbitration and GIF scratchpad DMA remain
unsupported. This is selected reset compatibility, not a claim that these
features work or that all unused hardware slots physically read zero.
The SDK itself documents D2_SADR as nonexistent but still writes zero to
offset0x80. PCSX2 accepts that location through its generic hardware backing;
this implementation accepts only the zero initialization subset.

Physical, KSEG0 and KSEG1 word accesses select the same controller. Other
lanes, widths and neighboring holes remain unmapped. The two SDK coherent
RAM views retain their RAM behavior. CPU merge loads/stores are rejected
before attempting a RAM read/modify/write on any new register.

For the shared profile, D_STAT's entire low16 command bits now acknowledge
flags with W1C semantics. Only GIF and SIF0 can generate completion flags
here. Acknowledging an inactive/reserved bit does not create a source or
change a mask. Only upper mask bits18 and21 are supported and toggle on1;
all other upper mask commands still reject the complete store, including
any valid lower acknowledgement bits in it. The legacy GIF-only profile
continues to accept just its original channel2 W1C commands.

Writing a reset slot does not clear D_STAT, SIF0 CHCR or ownership, execute
a transfer, fabricate an interrupt or draw pixels. Explicit guest D_CTRL
writes still control DMAE. The HLE entry profile is unchanged from0.80.0.
Raw mode and ordinary Vita ELF loading retain the legacy contract.

## Unchanged SDK execution

All positions refer to the original ELF rebuilt from the verified archive
and unmodified sources in `ci/ps2sdk-probe.json`. No EE code, PC, register,
flag or wait is patched during execution. The original IOP protocol fixture
still supplies only the previously tested RPC-initialization response.

| Checkpoint | Counted EE instructions | Result |
| --- | ---: | --- |
| Former failing SW | 60242 | Store at `00100f68` executes; next PC `00100f6c`; reset writes1 |
| DMA reset complete | 60259 | PC `00100fb0`; reset writes5; DMAE1; D_STAT `00200000` |
| ROM query entered | 60261 | Original JAL and delay slot enter `GetRomName` at `00107028` |
| FileIO wait | 60519 | `WaitSema+8` at `001058b8`; root waiting on semaphore19 |

The complete17-instruction reset trace matches the original ELF bytes.
It acknowledges D_STAT with0xff1f, applies the original high-half mask
command, disables DMAE, clears all four global slots and reenables DMAE.
SIF0 retains its armed receiver and interrupt mask; its one completed
callback is not repeated. All earlier raw/bootstrap/peer/reply prefixes
still reproduce their observed state. The former failing SW is retained
as a counted instruction trace rather than an address-error baseline.

The subsequent pending SIF1 batch has handle3, size64, source `20123f00`,
destination IOP `00018000`, attributes0x44, hash `cccb0c76`. Its actual wire
words are:

```text
00000040 00000000 80000009 00000000
00000005 20123f00 00000002 00125b40
80000001 00000000 00000000 00000000
00000000 00000000 00000000 00000000
```

CID0x80000009 is RPC BIND. The client address is the ELF's `_fio_cd`;
the requested server0x80000001 is FileIO, as used by pinned `fioInit`.
Two preceding SIF1 batches completed; this third batch remains pending.
The root and the SDK kernel worker are both legitimately waiting, with
current thread0. Calling run again cannot manufacture a response or wake.
The final state has no native CP0 exception and no GS/GIF work.

## Automated coverage and limits

Mandatory `dmac_reset` adds20 groups covering decoded reset instructions,
bulk W1C, mask atomicity, both KSEG aliases, RAM views, unsupported values,
access widths/holes, merge operations, ownership and session reload/reset.
Both CI host profiles require20 SDK execution JSON reports, including the
new reset, ROM-query and FileIO-wait checkpoints. CI also archives original
FileIO/GetRomName/BindRpc/WaitSema disassembly and packet provenance.

Next work requires a real selected IOP FileIO RPC response. This increment
does not fabricate a successful bind, emulate a native IOP OS or DMA9/10
scheduler, provide ROM contents or establish BIOS/game compatibility.
Manual Vita candidate publication stays disabled until visible device
behavior makes a hardware test useful.

## Primary references

- [Pinned PS2SDK screen initialization](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/debug/src/scr_printf.c):
  `DmaReset`, including its explicit unused-D2_SADR comment.
- [Pinned EE register addresses](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/common/include/ee_regs.h).
- [PCSX2 DMAC writes](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/Dmac.cpp):
  low-half W1C and high-half toggle commands; generic writeback fallback.
- [PCSX2 hardware writes](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/HwWrite.cpp).
- [Pinned FileIO client](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/ee/kernel/src/fileio.c)
  and [RPC wire layouts](https://github.com/ps2dev/ps2sdk/blob/v2.0.0/common/include/sifrpc-common.h).

No PS2SDK source is imported into the emulator. The instruction fixture in
the host test is original; the integration executable remains unmodified.

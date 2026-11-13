# 0.77.0: EE cache hit maintenance in coherent lab memory

The historical sceSifSetDma stop below advances in [0.78.0](SIF_DMA_SUBMISSION.md).

The EE decoder accepts three data-cache hit operations (major opcode `0x2f`):

| Mode (rt) | EE operation | Selected coherent-memory behavior |
| --- | --- | --- |
| `18` | DHWBIN: hit writeback and invalidate | Complete without a memory transaction |
| `1a` | DHIN: hit invalidate | Complete without a memory transaction |
| `1c` | DHWOIN: hit writeback without invalidate | Complete without a memory transaction |

VITASX2 has no resident or dirty cache lines. CPU data stores, instruction
fetches and the implemented DMA readers already use the same RAM bytes.
There is no delayed writeback, stale instruction copy or dirty data to discard.
Each accepted CACHE therefore consumes an ordinary instruction and lab clock
tick while preserving all data registers, CP0 and memory. This also applies
in a branch delay slot; an annulled likely slot does not execute.

The base register and signed immediate are not passed to a load/store helper.
An MMIO-shaped operand must not acknowledge an interrupt, consume a bus
notification, read a timer or start DMA. Unmapped, ROM and scratch operands do
not create mappings or access those devices. These are explicit limits of the
coherent lab profile, not a hardware TLB, privilege, exception or cache model.
All other 29 modes remain visibly unsupported, including tag/data transfers,
index operations and instruction-cache/BTAC operations. Existing SYNC/PREF
behavior is unchanged. A future cache implementation must revisit this policy.

## Unchanged SDK progression

The original PS2DEV 2.0.0 Hello World is rebuilt from pinned sources. The raw
SetupThread baseline and the absent-IOP CMDINIT wait are unchanged. A separate
run executes seven original fixture instructions on the IOP decoder to post
SMCOM/CMDINIT, then resumes the same EE process. The host does not replace an
EE PC, instruction or SDK source file.

A required 104-attempt checkpoint ends after the original `bd180000` CACHE at
`sceSifWriteBackDCache+38` (`00107a18`). The instruction is fetched and counted
in the trace. The next PC is `00107a1c`, with 50104 cumulative instructions,
zero native exceptions and the same SIF state recorded in 0.76.0. In this
budget report `opcode` is the last executed CACHE, while `pc` is the next PC.

Execution then continues for another 18 attempts to the native syscall at
`sceSifSetDma+4` (`00108e64`, opcode `0000000c`, service 119). The cumulative
instruction count is 50122; CP0 records Cause `20`, EPC `00108e64`, Status `12`
and one exception. SIF DMA and graphics counters remain zero. The syscall is
named in qualification but is not implemented or given a successful response.
`main`, IOP runtime, SIF DMA production, SIFCMD replies and RPC remain future
work. The IOP fixture is a register peer, not a running PS2 IOP system.

CI checks both the completed CACHE checkpoint and the later exact syscall
boundary against original SDK bytes and symbols. It uploads both reports and
includes their evidence in provenance. This prevents a future skipped CACHE,
patched instruction or fabricated DMA result from satisfying the old stop.

## Regression coverage

The mandatory `cache_hit` CTest has 13 groups: all base registers and signed
offset edges with both 128-bit register lanes, all 29 rejected modes, RAM
aliases and unchanged bytes, scratch/ROM/unmapped operands, no MMIO effects,
taken/untaken/annulled slots, precise unsupported stops, guest self-modifying
code followed by SYNC and CACHE, GIF DMA consuming guest-stored bytes, and
step/run/budget equivalence with and without the lab clock. The old core passes
only 3/13 groups; the changed core passes all 13.

No manual Vita test is selected for this intermediate step. Candidate
publication stays disabled; the existing CI still cross-builds and validates
the intermediate VPK. The normal Vita external ELF launcher remains raw.

## References

- [PCSX2 Cache.cpp, pinned revision d983b2b](https://github.com/PCSX2/pcsx2/blob/d983b2b0665c40acb0455433eb656eebcb9efaf2/pcsx2/Cache.cpp):
  operation IDs and the distinction between hit writeback/invalidate and
  tag/data/index operations. No additional upstream code is copied.
- [PS2SDK sifcmd.c](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/src/sifcmd.c):
  SIF initialization, cache maintenance and DMA submission. Exact execution
  evidence comes from the pinned installed release and its unchanged ELF,
  whose source and archive hashes remain in `ci/ps2sdk-probe.json`.
- [Earlier SIF register contract](SIF_REGISTERS.md).

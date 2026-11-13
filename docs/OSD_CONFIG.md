# 0.72.0: selected process-local OSD configuration

Historical SDK blocker:0.73.0 subsequently implements the conditional link
branches and reaches SIF0 CHCR in sceSifInitCmd. See [BRANCH_LINK](BRANCH_LINK.md).

The opt-in root-bootstrap HLE profile implements the four OSD configuration
services used by PS2SDK. State belongs to the loaded process and is shared by
its threads and ordinary syscall capsules. There is no EEPROM, console ROM
identity, host locale/timezone lookup or persistence across ELF loads.

| Service | v1 ID | Selected contract |
| --- | ---: | --- |
| SetOsdConfigParam | 74 | Copy one complete 32-bit word from direct guest RAM; void |
| GetOsdConfigParam | 75 | Copy that word to direct guest RAM; void |
| SetOsdConfigParam2 | 110 | Copy bytes into a 128-byte bank at a byte offset; void |
| GetOsdConfigParam2 | 111 | Copy bytes from that bank; selected system-configuration return is zero |

The initial word is `00012018`: SPDIF enabled, 4:3, component output,
non-Japanese/English, OSD2 version 1, PS1 driver bits zero, timezone UTC.
This is an explicit deterministic laboratory default. Set copies all 32 bits,
including version and signed 11-bit timezone representation, without a host
C++ bitfield layout or language-value coercion. Get writes exactly four
little-endian bytes. Both basic services preserve all return-register lanes.

The extended bank initially contains 128 zero bytes. Size and offset are
nonnegative signed 32 values. The effective transfer is clipped to the bytes
remaining before bank offset 128. A zero size or offset at/above128 is a valid
empty transfer that never dereferences its pointer. Byte buffers may be
unaligned. The extended getter's zero result describes this selected system
configuration, not the number of bytes copied; its independent upper 64 v0
lane is retained. The setter retains both lanes, like the basic void calls.

Nonempty transfers require a non-null complete direct main-RAM range; KSEG0
and KSEG1 aliases refer to the same physical memory. Basic pointers must also
be word-aligned. Scratchpad, MMIO, ROM, unmapped/wrapping ranges, negative
sizes/offsets and requests without a bootstrap root are rejected before any
configuration byte, guest-memory byte, service counter or return lane changes.
These void-service errors retain a real CPU syscall exception instead of a
fabricated successful return or an undocumented -1 convention. Range checking
uses the effective clipped length; bytes outside the transfer are untouched.

The usual HLE guards remain: no delay-slot interception, EXL/ERL or native
Vector profile. There are no selected negative/interrupt service variants.
Native OSD calls in an active interrupt callback retain an exception. Registered
positive syscall handlers keep their existing precedence, including before
native pointer validation. Ordinary custom syscall capsules can call the native
services and access the shared process state. Reset detaches the process;
accepted reload creates fresh defaults; rejected reload preserves prior state.

Qualification JSON adds `osd_config` (null in raw mode), containing the word,
basic/extended read/write counts and the entire 128-byte bank as 256 hex digits.
Counters include valid empty transfers and same-value writes. They exclude
failed native calls and calls handled entirely by a registered guest override.

## Unmodified SDK observation

The checksum-pinned PS2DEV 2.0.0 Hello World now executes the original
`PatchIsNeeded` get/set/get/restore sequence. Its version bit is retained, so
the original SDK decides the early-Japanese-kernel patch is unnecessary.
No host PC/branch/opcode rewrite or hardcoded PatchIsNeeded return is involved.
The SDK then copies its own `tlbsrc` blob to75000 and registers its TLB helper
addresses through the existing guest syscall-dispatch path. This does not add
an emulated TLB or prove those registered helpers can all execute.

The actual root continues through `_InitSys`, libc initialization and into
`_init`. The next stop is unsupported `04110001` (`BAL`, the BGEZAL alias)
at`0011e370`, independently matched to original ELF symbol `_init+8`.
It occurs after 36528 instructions and 125 handled calls, with no CPU exception
events. Main and graphics have not executed. The helper thread remains waiting
on semaphore 1; there are still two context switches and one blocking wait.
There are 18 semaphore records, including actual initialized libc locks.

The basic OSD state is restored to`00012018` (four reads, two writes). The
extended bank is zero (one read, no writes). Independent reconstruction from
the three original SDK blobs (`tlbsrc`, `srcfile`, `eenull`) gives work-window
hash`fb32452b`. Raw mode still stops at SetupThread after 11349 instructions.
These are reproducible blockers, not a claim of SDK/game compatibility.

## Sources and validation

ABI/layout references are the installed pinned SDK headers `kernel.h`,
`syscallnr.h` and `osd_config.h`, with execution evidence from that archive's
unchanged sample. Related upstream source:

- [OSD field layout](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/include/osd_config.h)
- [Original version probe](https://github.com/ps2dev/ps2sdk/blob/master/ee/kernel/src/libosd_common.c)
- [SDK replacement's four-byte and 128-byte contracts](https://github.com/ps2dev/ps2sdk/blob/1cfdc5827b827d0fe61cb5d6138dc80f12805eab/ee/kernel/src/osdsrc/src/osd.c)

The native implementation is original code. Tests exercise all bank bytes,
aliases, clipping/guards, void returns, capsule ownership, native rejection,
reset/reload and real guest instruction sequences across run budgets/step.
Black-box checks independently read values back through guest loads and
validate report state. Both host profiles rebuild the original SDK and match
its blocker, state, worker symbols and guest-copied work blocks exactly.
There is no new physical Vita test: ordinary ELF launch there still uses raw
mode. The candidate publisher stays disabled for this intermediate version.

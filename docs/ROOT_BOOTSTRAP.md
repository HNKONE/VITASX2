# Historical 0.65.0 bootstrap baseline

Version 0.66.0 retains these root services and adds the timer path described
in [EE_TIMERS.md](EE_TIMERS.md). The 0.65.0 runtime stop below is historical.

# 0.65.0 development: selected root bootstrap HLE

This intermediate source branch does not publish a VPK candidate. No physical
Vita retest is requested. The default Vita and host ELF paths remain raw;
enable this profile explicitly with:

```sh
vitasx2_host --qualify-bootstrap helloworld.elf bootstrap.json
vitasx2_host --qualify-elf helloworld.elf raw.json
```

Both commands are instruction-bounded and report actual stops. A diagnostic
BREAK is not proof of SDK or game compatibility. There is no guest patch,
PC skip, fake return for an unknown service, or blanket MMIO zero response.

## Implemented process bootstrap

- SetupThread (60) creates one running root record, ID 1, priority 0, GP and
  validated exit callback. It returns a usable stack pointer; guest startup
  installs SP/GP itself. There is no scheduler or thread switching.
- Automatic stack top is 32 MiB minus 4096 bytes; explicit stack base/size
  are also accepted. The profile reserves and clears 0x2a0 bytes for context.
  Stack size/base/top must be 16-byte aligned and the stack must lie wholly
  above the loaded ELF, in direct main RAM. A second SetupThread rejects.
- The 324-byte SDK argument object must fit inside aligned writable ELF BSS.
  argc, absolute argv pointers, UTF-8 bytes and a null argv sentinel are
  written transactionally. Limits are 15 arguments and 256 payload bytes
  including string terminators. Arguments are fixed once the root exists.
- SetupHeap (61) records a finite or default heap below the root stack and
  returns its computed end. EndOfHeap (62), GetThreadId (47) and GetMemorySize
  (127) return the corresponding profile state. The heap is a boundary record,
  not an allocator. GetMemorySize can be called before root creation.
- FlushCache (100) selects modes 0 (write back D-cache) and 2 (invalidate
  I-cache). Interpreter RAM is already coherent with instruction fetch and
  synchronous GIF DMA, so no deferred copies exist. This service preserves
  the void return register and records the event; cache timing is not modeled.

Errors and unsupported services retain the ordinary CPU SYSCALL exception.
Delay-slot calls, EXL/ERL and Vector exception mode are not intercepted.
All writable ranges are checked before any bootstrap memory effect. Only
the low 64-bit return lane changes, preserving the EE's independent upper
64 bits. CPU reset and successful new ELF loading detach old process state;
rejected loads preserve the current process and graphics devices.

The context reservation, stack placement and heap convention were checked
against [Play! PS2OS.cpp at 1f272327](https://github.com/jpd002/Play-/blob/1f27232772e484bfb79364b751b84f41f4c87481/Source/ee/PS2OS.cpp)
and its [thread context declaration](https://github.com/jpd002/Play-/blob/1f27232772e484bfb79364b751b84f41f4c87481/Source/ee/PS2OS.h).
The argument ABI comes from the unmodified PS2SDK startup.h shipped in the
SHA256-pinned official PS2DEV v2.0.0 archive (see ci/ps2sdk-probe.json).
The implementation here is original code for a deliberately narrower profile;
these choices are not claimed to reproduce every BIOS kernel behavior.

## Unmodified SDK probe

`tools/qualify_ps2sdk.py` builds the original samples/debug/helloworld source
and Makefile from that archive and runs the same executable in both profiles.

| Profile | Instructions | Actual stop | State reached |
|---|---:|---|---|
| Raw | 11349 | SetupThread syscall at 00100eec | Ordinary CP0 SYSCALL exception |
| Root bootstrap HLE | 11382 | LW at 00101174, address 10001810 | Root stack, heap and one cache sync |

The latter address is timer 3's T3_MODE (PS2SDK ee/include/timer.h); the
faulting instruction belongs to InitAlarm. Exactly three calls (60, 61, 100) were
handled; no CP0 exception, GIF DMA or pixel write occurred. GP is 0012a270,
initial returned SP 01ffed60, current guest SP 01ffed30, stack base/heap
limit 01fdf000, and heap begin 00128820. The program has not reached main
or printed Hello World. Both reports deliberately retain `not_established`
compatibility and return runtime-stop exit code 2.

CI now requires 35 bootstrap test groups and 18 black-box qualification
checks within the complete CTest suite, plus the two exact SDK baselines in
both host profiles. Tests cover memory guards, arguments, bad ranges, real
exceptions, profile isolation and run/step/budget equivalence. The existing
compiled graphics fixture must still match all reference pixels and depths
with zero intercepted calls.

Next work is an evidence-based EE timer/alarm device path and the remaining
SDK startup facilities. This is not a BIOS boot implementation; VU programs,
SIF RPC, IOP modules, multiple threads, games and real PS2 graphics remain
outside this milestone. A new hardware candidate will be selected after a
substantial executable path is ready and host/Vita CI checks pass.

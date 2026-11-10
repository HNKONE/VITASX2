# ROM file diagnostics in 0.20.0

The loader accepts **exactly 4194304 raw bytes**. It does not identify a Sony
BIOS, unpack an archive, or establish PS2 boot compatibility. No Sony firmware
is bundled. INTC 8/16/32-bit register accesses and instruction-boundary CPU delivery are available; live
devices, TLB, caches and exact IRQ timing remain unimplemented. Unsupported accesses stop
execution explicitly.

## Built-in file test

Press **L** on Vita. The app reads `app0:boot.rom` from its installed package,
applies the selected reset profile and verifies the original 46-instruction
ROM-to-RAM/ERET fixture. Expect `ROM FILE loaded` and `BOOT ROM PASS`.
No separate BIOS file is required. There are now 370 CPU groups and seventeen
ELF tests; this file test adds
filesystem coverage on the physical Vita. The new independent IOP tests do
not participate in ROM probing or share this ROM; IOP ROM boot is unsupported.

`tools/make_boot_rom.py` generates the 4 MiB image and checks its exact bytes at
every build. The same expected execution state is used by the independent C++
in-memory fixture. SHA-256: `655f6847d02b1b6043117c6570684548311c2d2489845cd49125c0fe173fe602`.

## External diagnostic execution

Place a raw image at `ux0:data/VITASX2/boot.rom` and press **UP**. This resets the
lab CPU, RAM and scratchpad after successful installation, then starts at
`0xbfc00000` with the limited boot profile. The R-button ELF mode does not affect
this mode. SELECT cancels; the cap is 1,000,000 guest instructions.

For a controlled check, copy the original `boot.rom` from the VPK (a ZIP archive)
or from `ux0:app/HNKVITA02/boot.rom` into the data path. It should finish at
BREAK with 46 instructions and v0=0x2468. External execution prints
`ROM PROBE STOP`; it does not issue `BOOT ROM PASS` or a BIOS compatibility verdict.
An unsupported instruction, unsupported MMIO access or instruction limit is an explicit
diagnostic stop. Actual PS2 BIOS startup is not implemented.

Host equivalents:

```sh
build-host/vitasx2_host --boot-file-check build-host/boot.rom
build-host/vitasx2_host --rom-probe path/to/boot.rom
```

The probe exits 0 only for the lab BREAK stop; other stops return 1. File rejection
also returns 1. That exit status is not a PS2 compatibility result.

## Transactional loading

`load_rom_file()` checks RAM availability, the path, seek results and exact size
before allocating the input buffer. It requires a complete read, EOF and no
stream/close error before calling the copying ROM installation API. Rejection
keeps CPU registers, RAM, scratchpad and the previous installed ROM intact.
Success installs a copy without resetting; frontends call `reset_boot()` explicitly.
Allocation failure uses the same rejection contract. No ROM data is written to disk.

Native tests use isolated temporary fixtures: null/empty/missing paths, empty,
short, oversized and sparse >2 GiB files, a directory, state preservation, source
ownership, a raw zero image and verified file-backed execution (12 checks).
Three CLI controls verify successful completion, the exact instruction cap and
file rejection without false compatibility PASS results. These run with the same
sanitizers as the core. Temporary test files are removed after the test.

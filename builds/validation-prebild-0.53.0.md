# VITASX2 0.53.0-prebild.1 — validation

## Scope and status

Experimental BIOS/ISO execution frontend based on EE Lab 0.52.0, **not a complete PS2 emulator**. Commercial games, a working real BIOS menu, sound, guest disc reads and guest controller support are not established. The package does not claim compatibility with any commercial title.

- Branch: `codex/prebild-0.53.0`
- Parent: `d63e1de122ca4c74958fa4738108e2b86862f9e3` (EE Lab 0.52.0)
- Package: `VITASX2-prebild-0.53.0.vpk`
- Application: `VITASX2 prebild`
- Title ID: `HNKVITAPB`; previous lab app: `HNKVITA02`
- SFO application version: `00.01`
- SHA256: `560eb4b821ecb9e7a249c72a5fc644743fcb5542023c47d0f28b490e27377378`

## Host checks

64/64 CTest passed with GCC 14.2, Debug, AddressSanitizer and UndefinedBehaviorSanitizer. Local LeakSanitizer is unavailable under the execution sandbox's tracing; the successful local run sets `ASAN_OPTIONS=detect_leaks=0`. Address/undefined checks remain enabled. GitHub CI uses the normal sanitizer configuration without this local workaround.

The initial attempt with LeakSanitizer enabled failed because LeakSanitizer cannot inspect traced processes. This was an environment failure, not a successful leak check.

New settings tests: **38/38** — persistence/replacement, malformed configuration rejection without partial changes, size/overflow/duplicate/path validation, mapping/chords, unbinding, analog deadzone, terminal-control filtering.

New ISO/ROM scenarios: **32/32** — real on-disc ELF extraction and execution, nested paths, quoted/lowercase BOOT2, missing final newline, existing smoke ELF, sparse image with ELF data located **above 4 GiB**, invalid descriptors/extents/records/formats/paths, duplicate BOOT2, invalid ELF, unsupported instruction, infinite-loop instruction budget, missing/truncated files, original 4 MiB synthetic ROM execution in EE and IOP.

Bundled homebrew ISO actually executes two EE instructions:

```text
ISO volume=VITASX2 PREBILD HOMEBREW bytes=65536
BOOT2=DEMO.ELF;1 ELF bytes=264
BREAK PC=00100004 OP=0000000d ADDR=00000000
Instructions=2 v0=0000000000001234 a0=0000000000000000
```

This is a loader/CPU check, not a game or BIOS compatibility test.

## Vita package checks

Built with the pinned VitaSDK snapshot `sdk-snapshot-20261015.850.1`; SDK archive SHA256 matches `801f483928523fe63547faf58a7dfdaca7482b26c33af0064acea96a906f7662`.

Final incremental build has no compiler warnings. VPK ZIP CRCs, Vita SELF header, SFO identity/version, separate 128×128 icon, homebrew ISO, user instructions and bundled license files passed `tools/verify_prebild_vpk.py`.

The original root and nested demo ISOs were also parsed by independent pycdlib 1.22.0, which extracted byte-identical ELF payloads. The ARM ISO object links `sceIoLseek` for 64-bit offsets, rather than `sceIoLseek32`.

All twenty original EE/IOP test ELF/ROM payloads are preserved. No BIOS or commercial game is bundled. Prebild paths are confined to `ux0:data/VITASX2-prebild/`; its source does not write the previous app's data directory.

## Limitations and unperformed checks

- No physical Vita installation/runtime/menu/input test has been performed for this build.
- No user BIOS or commercial ISO was available. Loading an arbitrary 4 MiB ROM does not validate it as a PS2 BIOS.
- BIOS attempt maps the same ROM in EE/IOP and uses existing selected CPU reset profiles and cooperative scheduling; this is not a complete PS2 reset.
- ISO direct boot bypasses BIOS and lacks BIOS/kernel services and guest CDVD reads.
- No VU0/VU1, VIF, full GS VRAM/scanout, SPU2, SIO2/controller device, TLB, complete DMA/SIF or full hardware timing.
- Control remaps are saved and applied to the input preview; they cannot control games without a guest controller device.
- ISO support is raw ISO9660 with 2048-byte sectors and SYSTEM.CNF BOOT2, not CHD/BIN/CUE/CSO/UDF-only/multi-extent.
- The bundled ISO ends via the lab's BREAK convention, rather than a PS2 operating-system exit.

# Compiled external graphics ELF milestone — 0.63.0

The same execution path now runs a graphics ELF from disk on host and Vita:
file loader -> EE code -> RAM packet -> guest DMA MMIO -> GIF/GS -> image.
`GraphicsElfSession` uses the caller's existing EE RAM allocation, attaches
fresh GS/DMA devices only after a successful load, and restores the caller's
previous attachments when its scope ends. Failed loads retain CPU state,
mailbox, device ownership and any previously completed frame.

`homebrew/tiles.c`, `start.S` and `link.ld` form an original freestanding
program. Pinned Zig0.13.0/Clang compiles MIPS-II little-endian O32 integer
code supported by the EE subset. ELF headers and program segments are
validated, not constructed or patched by the build helper. No PS2SDK,
libc, BIOS service or host packet initialization is used. The startup
establishes its stack and calls C; BREAK marks diagnostic completion.

This is a compiled graphics integration fixture for the existing64x64
GS profile. It does not initialize a real console's video output, exercise
PS2SDK kernel startup, or establish compatibility with ordinary homebrew.
No new hardware subsystem or BIOS/game compatibility is claimed.

The guest builds packets through an uncached RAM alias and uses normal
GIF DMA registers. It renders three checkerboard/gradient tile frames,
recording24 completed rows and three frames in a BSS mailbox. A cyan
point ends the final image. The host supplies neither packets nor register
state beyond the existing reset profile. Registers follow the selected
[PS2SDK register map](https://github.com/ps2dev/ps2sdk/blob/master/common/include/ee_regs.h).
No upstream source is copied.

| Result | Expected |
| --- | --- |
| EE instructions, diagnostic BREAK | 9844,PC0010000c |
| DMA transfers / qwords | 26 /610 |
| GIF packets / A+D values | 26 /584 |
| Primitives / vertices | 193 /385 |
| Color and depth writes | 12289 each |
| Color FNV-1a | 951421c6 |
| Depth FNV-1a | a267a7a2 |
| Completion mailbox | HB63,3 frames,24 rows,0 |

Reference validation checks every color/depth/texture word and register,
all24 intermediate row checkpoints,split execution budgets and public
step. Tests cover file errors,zero work,cancellation,reload/reset,image
export,scope restoration,damaged results,unsupported COP2 and syscalls,
and an infinite loop. Unsupported services produce the original fault;
they are never treated as a successful kernel call. Generic external
ELFs report their stop reason without a compatibility verdict.

Host commands:

```sh
python3 tools/build_homebrew.py --zig /path/to/zig --output guest/homebrew.elf
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug -DVITASX2_SANITIZERS=ON \
  -DVITASX2_HOMEBREW_ELF="$PWD/guest/homebrew.elf"
cmake --build build-host --parallel 2
python3 tools/ci_checks.py --build build-host --profile Debug
build-host/vitasx2_host --graphics-elf path/to/program.elf output.ppm
build-host/vitasx2_host --homebrew-check guest/homebrew.elf output.ppm
```

Vita: startup automatically runs `app0:homebrew.elf`;LEFT reruns it.
SQUARE loads `ux0:data/VITASX2/test.elf` with GS/DMA attached. SELECT
cancels;the work limit is one million instructions. The display shows
the final completed or partial framebuffer after stopping. Full regression
suites remain available through CROSS,with other legacy probes retained.

## Automatic checks and delivery policy

Every push and PR compiles the guest twice and checks equal bytes,then
runs all configured CTest cases in Debug ASan/UBSan and optimized Release.
`ci_checks.py` requires the guest integration cases and verifies that
all configured tests actually ran without failures or skips. JSON,JUnit,
full CTest logs and a native PPM are retained as Actions artifacts.

Vita cross-compilation and package checks also run automatically. A VPK
is published to builds only when `ci/candidate.json` names its version
and branch with `publish:true`,the event is a push to that exact branch,
and both host profiles plus Vita pass. Other development branches only
produce CI artifacts. Publication rechecks checksums,SFO,compiled guest
identity and identical Debug/Release images;normal Git commits the
binary and reports. No VPK is transported as Base64 through the API.

Physical testing is reserved for a new milestone or a Vita-specific
issue. For0.63.0,check startup/LEFT and return the log/photo;there is no
request to repeat the previous manual benchmark/ELF/IOP sequence.

## Next compatibility gates

1. Select a small unchanged public PS2SDK example and record its first
   unsupported startup requirement using the new external execution path.
2. Implement the required kernel/privileged GS behavior and EE/IOP device
   interactions with integration coverage. Do not skip unsupported calls.
3. Expand timing,DMA,VIF/VU and shared GS memory toward BIOS and game boot.

These are implementation gates,not a fixed number of test releases or a
performance promise. Vita-specific confirmation is still needed for each
substantial new execution path. This policy does not start unattended
coding or scheduled background jobs between conversations.

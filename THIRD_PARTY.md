# Third-party code and attribution

## PCSX2

- Project: https://github.com/PCSX2/pcsx2
- Revision: `8253ca6ca3508347b09bae31112be734214127b6`
- Files: `pcsx2/R5900OpcodeImpl.cpp`, `pcsx2/MMI.cpp`, `pcsx2/FPU.cpp`
- Copyright: 2002–2026 PCSX2 Dev Team.
- License: GPL-3.0-or-later, as stated in the upstream SPDX header.
- Original sources are retained under `third_party/pcsx2/`.
- `ee_integer_ops.inc` is mechanically generated from 49 selected functions;
  `ee_mmi_ops.inc` contains 94 selected functions from `MMI.cpp`, plus
  their required internal helpers. Explicit `Cpu& cpuRegs` parameters and
  helper-call arguments bind the standalone CPU state.
  MADD/MADD1 have one documented arithmetic adaptation: their accumulator is
  `u64` and their signed 32x32 product is converted to `u64` before addition,
  preserving modulo-2^64 result bits without C++ signed-overflow undefined
  behavior. The extractor checks the exact expressions before replacement.
  Other imported operation logic is retained.
  A portable leading-sign-bit adapter supplies PLZCW's bit utility.
  `ee_fpu_ops.inc` contains eight selected control/bit-operation functions
  from `FPU.cpp` and their fp_min/fp_max helpers. The extractor binds FCR31
  references to `Cpu::fcr31`; macros bind raw FPR/control bits. No host-float
  arithmetic functions are imported. COP1 comparisons and branches are a
  separate limited implementation informed by the same source/opcode tables;
  comparisons use integer normalization instead of PCSX2's host-float helper.
  CVT.S.W/CVT.W.S are separately written integer implementations informed by
  pinned FPU.cpp, Pcsx2Config.cpp and x86/iFPU.cpp conversion/default-rounding
  behavior. No extra functions are mechanically extracted for conversions.
  Selection, original-file hash and revision are in
  `tools/extract_pcsx2_ops.py`. Other PCSX2 subsystems are not bundled here.
- VITASX2's remaining core and frontend code is GPL-3.0-or-later. The full
  GPLv3 license text is in `LICENSE`.

## VitaSDK samples

- Project: https://github.com/vitasdk/samples
- Revision: `fe8fbef570f3280586c0c20157146e3faefb2181`
- Files: `common/debugScreen.c`, `debugScreen.h`, `debugScreen_custom.h`,
  `debugScreenFont.c`, retained unchanged under `third_party/vitasdk/`.
- Repository README declares sample code and build scripts CC0 1.0 Universal:
  https://github.com/vitasdk/samples/blob/fe8fbef570f3280586c0c20157146e3faefb2181/README.md#license
- The font file additionally retains its original PSP SDK BSD-license notice.

## Assets and test programs

LiveArea images are simple original text/shape assets, without Sony logos.
`tools/make_smoke_elf.py` builds seven original bare-metal tests, including
exception-handler, packed-arithmetic, accumulator, COP1 and conversion programs; no Sony SDK, proprietary
BIOS, game images, keys or game assets are included.

The source and changes in this prototype were prepared with AI assistance.
No contribution or automated issue/PR has been submitted to the PCSX2 project.

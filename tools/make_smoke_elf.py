#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Create a tiny bare-metal MIPS ELF, without Sony SDK, BIOS or game data.

Program: sum 1..100 into $v0, then BREAK (the EE Lab debug stop).
Expected: v0 = 5050 (0x13ba), 403 instructions, BREAK at 0x00100018.
"""
import struct
import sys
from pathlib import Path

BASE = 0x00100000
WORDS = [
    0x24080064,  # addiu t0, zero, 100
    0x24020000,  # addiu v0, zero, 0
    0x00481021,  # addu v0, v0, t0
    0x2508FFFF,  # addiu t0, t0, -1
    0x1500FFFD,  # bne t0, zero, loop
    0x00000000,  # nop (delay slot)
    0x0000000D,  # break
]

if __name__ == "__main__":
    target = Path(sys.argv[1])
    ident = b"\x7fELF" + bytes([1, 1, 1]) + bytes(9)
    code = struct.pack("<" + "I" * len(WORDS), *WORDS)
    header = struct.pack("<16sHHIIIIIHHHHHH", ident, 2, 8, 1, BASE, 52, 0,
                         0x20924001, 52, 32, 1, 0, 0, 0)
    phdr = struct.pack("<IIIIIIII", 1, 0x1000, BASE, BASE, len(code), len(code) + 16, 5, 0x1000)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes((header + phdr).ljust(0x1000, b"\0") + code)
    print(f"Created {target}: sum 1..100, expected v0=5050")

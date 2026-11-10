#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original static MIPS-I/O32 IOP program; no Sony SDK, IRX or BIOS bytes."""
import argparse
import hashlib
from pathlib import Path
import struct


def imm(op, rs, rt, value):
    return op << 26 | rs << 21 | rt << 16 | value & 0xffff


def image():
    entry = 0x10000
    # Read independent initialized data and zero BSS; exercise the local stack
    # and a signed halfword load, then publish the computed result into BSS.
    words = [imm(15, 0, 29, 0x1f80), imm(13, 29, 29, 0xff0),
             imm(9, 0, 8, 0x200), imm(0x23, 8, 2, 0),
             imm(0x23, 8, 4, 4), imm(9, 2, 2, 1),
             imm(0x2b, 29, 2, -4), imm(0x21, 29, 3, -2),
             imm(0x2b, 8, 2, 4), 13]
    code = struct.pack('<' + 'I' * len(words), *words)
    ident = b'\x7fELF' + bytes([1, 1, 1]) + bytes(9)
    header = ident + struct.pack('<HHIIIIIHHHHHH', 2, 8, 1, entry, 52, 0,
                                 0x1001, 52, 32, 2, 0, 0, 0)
    ph_code = struct.pack('<8I', 1, 0x100, entry, entry, len(code), len(code), 5, 4)
    ph_data = struct.pack('<8I', 1, 0x200, 0x200, 0x200, 4, 16, 6, 4)
    out = bytearray(0x204)
    out[:116] = header + ph_code + ph_data
    out[0x100:0x100 + len(code)] = code
    struct.pack_into('<I', out, 0x200, 0x12345678)
    return bytes(out)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--check', action='store_true')
    parser.add_argument('path', type=Path)
    args = parser.parse_args()
    data = image()
    if args.check:
        if args.path.read_bytes() != data:
            raise SystemExit('IOP ELF does not match original generator')
    else:
        args.path.write_bytes(data)
    print(f'Original IOP ELF: {len(data)} bytes SHA256={hashlib.sha256(data).hexdigest()}')


if __name__ == '__main__':
    main()

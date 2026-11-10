#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original IOP ROM: reset -> copy four RAM words -> SYSCALL -> ROM JR/RFE.

Contains no Sony firmware, BIOS or game data. Expected execution: 44 instructions.
"""
import argparse
import hashlib
from pathlib import Path
import struct


def imm(op, rs, rt, value):
    return (op << 26) | (rs << 21) | (rt << 16) | (value & 0xffff)


def mfc(rt, rd):
    return 0x40000000 | (rt << 16) | (rd << 11)


def generate():
    image = bytearray(4 * 1024 * 1024)
    code = [imm(15, 0, 8, 0xbfc0), imm(13, 8, 8, 0x100),
            imm(15, 0, 9, 1), imm(9, 0, 10, 4),
            imm(0x23, 8, 11, 0), imm(0x2b, 9, 11, 0),
            imm(9, 8, 8, 4), imm(9, 9, 9, 4), imm(9, 10, 10, -1),
            imm(5, 10, 0, -6), 0, imm(15, 0, 9, 1), (9 << 21) | 8, 0]
    ram = [imm(9, 0, 2, 0x2468), 12, imm(9, 2, 2, 1), 13]
    handler = [mfc(4, 13), mfc(26, 14), imm(9, 26, 26, 4), (26 << 21) | 8, 0x42000010]
    for offset, words in [(0, code), (0x100, ram), (0x180, handler),
                          (0x300, [0x80ff7f01]), (len(image)-4, [0x89abcdef])]:
        struct.pack_into('<'+'I'*len(words), image, offset, *words)
    return bytes(image)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('output', type=Path)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    content = generate()
    if args.check:
        if not args.output.is_file() or args.output.read_bytes() != content:
            raise SystemExit('Original IOP boot ROM does not match its generator')
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(content)
    print(f'Original IOP boot ROM: {len(content)} bytes SHA256={hashlib.sha256(content).hexdigest()}')

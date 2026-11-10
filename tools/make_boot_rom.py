#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build an original 4 MiB ROM: reset probe, ROM-to-RAM copy and ERET.

Contains no Sony firmware or game data. Expected result matches --boot-smoke.
"""
import argparse
import hashlib
from pathlib import Path
import struct


def imm(op, rs, rt, value):
    return (op << 26) | (rs << 21) | (rt << 16) | (value & 0xffff)


def cp0(write, rt, rd):
    return (0x10 << 26) | ((4 if write else 0) << 21) | (rt << 16) | (rd << 11)


def generate():
    image = bytearray(4 * 1024 * 1024)
    code = [imm(15, 0, 17, 0x7000), cp0(False, 8, 12), imm(0x2b, 17, 8, 0),
            cp0(False, 9, 16), imm(0x2b, 17, 9, 4),
            (0x11 << 26) | (2 << 21) | (10 << 16) | (31 << 11), imm(0x2b, 17, 10, 8),
            imm(15, 0, 11, 0xbfc0), imm(13, 11, 11, 0x100),
            imm(15, 0, 12, 0x10), imm(9, 0, 13, 4),
            imm(0x23, 11, 14, 0), imm(0x2b, 12, 14, 0), imm(9, 11, 11, 4),
            imm(9, 12, 12, 4), imm(9, 13, 13, -1), imm(5, 13, 0, -6), 0,
            imm(15, 0, 15, 0x10), cp0(True, 15, 30), 0x42000018, 13]
    ram = [imm(9, 0, 2, 0x2468), cp0(False, 4, 12), imm(0x2b, 17, 2, 16), 13]
    struct.pack_into('<' + 'I' * len(code), image, 0, *code)
    struct.pack_into('<4I', image, 0x100, *ram)
    return bytes(image)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('output', type=Path)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    content = generate()
    if args.check:
        if not args.output.is_file() or args.output.read_bytes() != content:
            raise SystemExit('Synthetic boot ROM does not match its generator')
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(content)
    print(f'Verified original boot ROM: {len(content)} bytes SHA256={hashlib.sha256(content).hexdigest()}')

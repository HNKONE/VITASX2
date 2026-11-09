#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Independent exact-rational vectors for the lab's normalized chop profile."""
import argparse
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EDGES = [0,0x80000000,1,0x80000001,0x007fffff,0x807fffff,0x00800000,0x80800000,
         0x3f800000,0xbf800000,0x3f800001,0x3f7fffff,0x3f000000,0x33800000,
         0x7f7fffff,0xff7fffff,0x7f800000,0xff800000,0x7fc12345,0xffc12345]


def decode(bits):
    exponent, fraction = (bits >> 23) & 255, bits & 0x7fffff
    if exponent == 0:
        return Fraction(0)
    if exponent == 255:
        exponent, fraction = 254, 0x7fffff
    power = exponent - 150
    magnitude = Fraction(0x800000 + fraction) * (Fraction(2) ** power)
    return -magnitude if bits >> 31 else magnitude


def evaluate(operation, a, b):
    left, right = decode(a), decode(b)
    value = left + right if operation == 'add' else left - right if operation == 'sub' else left * right
    if not value:
        sign = ((a ^ b) >> 31) if operation == 'mul' else int(not left and not right
            and a >> 31 and ((b >> 31) ^ (operation == 'sub')))
        return sign << 31, 0
    sign = 0x80000000 if value < 0 else 0
    magnitude = abs(value)
    n, d = magnitude.numerator, magnitude.denominator
    exponent = n.bit_length() - d.bit_length()
    if magnitude < Fraction(2) ** exponent:
        exponent -= 1
    if exponent >= 128:
        return sign | 0x7f7fffff, 0x8010
    if exponent < -126:
        return sign, 0x4008
    significand = int(magnitude * (Fraction(2) ** (23 - exponent)))
    return sign | ((exponent + 127) << 23) | (significand - 0x800000), 0


def pairs():
    result = [(a,b) for a in EDGES for b in EDGES]
    seed = 0x800f32ab
    def next_word():
        nonlocal seed
        seed ^= (seed << 13) & 0xffffffff
        seed ^= seed >> 17
        seed ^= (seed << 5) & 0xffffffff
        return seed
    result += [(next_word(), next_word()) for _ in range(256)]
    return result


def generate(operation):
    lines = ['// SPDX-License-Identifier: GPL-3.0-or-later',
             '// Generated with exact Fractions by tools/make_fpu_vectors.py; do not edit.']
    for a,b in pairs():
        bits,flags = evaluate(operation,a,b)
        lines.append('    {' + ','.join(f'0x{x:08x}u' for x in (a,b,bits,flags)) + '},')
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--check',action='store_true')
    args = parser.parse_args()
    assert evaluate('sub',0x3f800000,0x00800000) == (0x3f7fffff,0)
    assert evaluate('mul',0x00800000,0x3f000000) == (0,0x4008)
    assert evaluate('add',0x7f7fffff,0x7f7fffff) == (0x7f7fffff,0x8010)
    for operation in ('add','sub','mul'):
        path = ROOT / 'src' / f'fpu_vectors_{operation}.inc'
        content = generate(operation)
        if args.check:
            if not path.exists() or path.read_text() != content:
                raise SystemExit('Stale arithmetic vectors: ' + str(path))
        else:
            path.write_text(content)
    print(f'Verified {len(pairs())} exact-rational vectors for each of ADD/SUB/MUL')

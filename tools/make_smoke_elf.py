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

def i(op, rs, rt, value):
    return (op << 26) | (rs << 21) | (rt << 16) | (value & 0xffff)


def mmi(group, sub, rs, rt, rd):
    return (0x1c << 26) | (rs << 21) | (rt << 16) | (rd << 11) | (sub << 6) | group


def cop0(write, rt, rd):
    return (0x10 << 26) | ((4 if write else 0) << 21) | (rt << 16) | (rd << 11)


EXTENDED_WORDS = [
    i(9, 0, 8, 0x2000),           # t0 = RAM buffer
    i(15, 0, 9, 0x1122), i(13, 9, 9, 0x3344),
    i(15, 0, 10, 0xaabb), i(13, 10, 10, 0xccdd),
    mmi(9, 14, 10, 9, 11),        # PCPYLD: pack t2:t1 into t3
    i(0x1f, 8, 11, 3),            # SQ with silent align-down
    i(0x1e, 8, 12, 15),           # LQ with silent align-down
    mmi(9, 30, 0, 12, 13),        # PEXEW: exchange word lanes
    i(0x2b, 8, 13, 32), i(0x24, 8, 2, 32),
    i(8, 2, 2, -0x13),            # checked ADDI => v0 = 0xca
    (0x11 << 26) | (4 << 21) | (2 << 16) | (3 << 11), # MTC1 v0,f3
    i(0x39, 8, 3, 36), i(0x31, 8, 4, 36),
    (0x11 << 26) | (4 << 16) | (4 << 11),            # MFC1 a0,f4
    i(0x2c, 8, 9, 48), i(0x2d, 8, 9, 41),          # unaligned SDL/SDR
    i(0x1a, 8, 14, 48), i(0x1b, 8, 14, 41),        # unaligned LDL/LDR
    (14 << 21) | (4 << 16) | (2 << 11) | 0x21,      # ADDU v0,t6,a0
    0x0000000d,
]

SYSTEM_WORDS = [
    i(15, 0, 8, 0x7000),          # t0 = scratchpad
    i(9, 0, 9, 0x1234), i(0x2b, 8, 9, 0), i(0x23, 8, 2, 0),
    cop0(True, 0, 12),            # Status = kernel / BEV=0 / EXL=0
    0x0000000c,                   # SYSCALL -> 0x80000180
    i(9, 2, 2, 1),                # runs after handler advances EPC and ERET
    cop0(False, 4, 13), cop0(False, 5, 14),
    0x0000000d,                   # expected v0=0x1235, 16 executed instructions
]
SYSTEM_HANDLER = [
    cop0(False, 26, 13), i(0x2b, 8, 26, 4), # record Cause in scratchpad
    cop0(False, 27, 14), i(9, 27, 27, 4), cop0(True, 27, 14),
    0x42000018,                   # ERET has no delay slot
]

# Packed arithmetic integration test. Constants follow BREAK at +0x100 and
# are part of the load segment, not executed instructions.
PACKED_PROGRAM = [
    i(15, 0, 8, 0x0010), i(13, 8, 8, 0x0100),
    i(0x1e, 8, 9, 0), i(0x1e, 8, 10, 16),
    mmi(8, 16, 9, 10, 11),       # PADDSW -> signed saturation
    mmi(0x28, 17, 9, 10, 12),    # PSUBUW -> unsigned saturation
    mmi(0x28, 2, 11, 9, 13),     # PCEQW -> lane masks
    mmi(8, 0, 9, 10, 14),        # PADDW -> wraparound
    mmi(0x3e, 1, 0, 14, 15),     # PSRLW by 1
    mmi(0x28, 7, 12, 9, 16),     # PMINH signed halfword minima
    i(15, 0, 17, 0x7000),        # scratchpad output
    i(0x1f, 17, 11, 0), i(0x1f, 17, 12, 16),
    i(0x1f, 17, 15, 32), i(0x1f, 17, 16, 48),
    i(0x23, 17, 2, 0), i(0x23, 17, 4, 16),
    0x0000000d,
]
assert len(PACKED_PROGRAM) == 18
PACKED_WORDS = PACKED_PROGRAM + [0] * (64 - len(PACKED_PROGRAM)) + [
    0x7fffffff, 0x80000000, 0xffffffff, 0,
    1, 0xffffffff, 1, 0x80000000,
]

# Full products -> packed accumulation -> signed division -> bank-1 scalar
# accumulation -> partial HI/LO write. Six 128-bit results go to scratchpad.
ACCUMULATOR_PROGRAM = [
    i(15,0,8,0x0010), i(13,8,8,0x0100),
    i(0x1e,8,9,0), i(0x1e,8,10,16), i(15,0,17,0x7000),
    mmi(9,12,9,10,11),          # PMULTW: -7*3 and INT_MIN*-1
    mmi(0x30,0,0,0,12),        # PMFHL.LW: reconstructed products
    i(0x1f,17,11,0), i(0x1f,17,12,16),
    mmi(0x29,0,9,10,13),       # PMADDUW: unsigned products + existing HI/LO
    i(0x1f,17,13,32),
    mmi(9,13,9,10,0),          # PDIVW: -7/3 and INT_MIN/-1
    mmi(9,9,0,0,14), mmi(9,8,0,0,15),
    i(0x1f,17,14,48), i(0x1f,17,15,64),
    i(9,0,18,6), i(9,0,19,-7),
    mmi(0x18,0,18,19,20),      # MULT1: -42
    mmi(0x20,0,18,18,21),      # MADD1: -42 + 36 = -6
    mmi(0x12,0,0,0,2), mmi(0x10,0,0,0,4),
    mmi(0x31,0,12,0,0),        # PMTHL.LW preserves odd HI/LO words
    mmi(0x30,0,0,0,22), i(0x1f,17,22,80),
    0x0000000d,
]
assert len(ACCUMULATOR_PROGRAM) == 26
ACCUMULATOR_WORDS = ACCUMULATOR_PROGRAM + [0]*(64-len(ACCUMULATOR_PROGRAM)) + [
    0xfffffff9,0x13579bdf,0x80000000,0x2468ace0,
    3,0x11223344,0xffffffff,0x55667788,
]


def cop1(format, rt, fs, fd=0, fn=0):
    return (0x11 << 26) | (format << 21) | (rt << 16) | (fs << 11) | (fd << 6) | fn


def single(fn, fs, ft=0, fd=0):
    return cop1(16, ft, fs, fd, fn)


def bc1(kind, offset):
    return cop1(8, kind, 0) | (offset & 0xffff)


# Exercise all four branch kinds, four comparisons, raw payload preservation,
# MIN/MAX raw-bit ordering and FCR31 flag preservation. Invalid words must
# either be jumped over or annulled; executing one is always a failure.
COP1_PROGRAM = [
    i(15,0,8,0x0010), i(13,8,8,0x0100),
    i(0x31,8,1,0), i(0x31,8,2,4), i(0x31,8,3,8), i(0x31,8,4,12),
    i(15,0,9,3), i(13,9,9,0xc078), cop1(6,9,31),
    single(5,1,fd=5), single(7,2,fd=6), single(6,3,fd=7),
    single(0x32,1,2), bc1(1,2), i(9,2,2,1), 0xffffffff,
    single(0x32,3,4), bc1(2,2), 0xffffffff,
    single(0x29,1,2,8), single(0x28,3,4,9),
    single(0x34,6,1), bc1(0,2), i(9,2,2,2), 0xffffffff,
    single(0x36,8,5), bc1(3,2), i(9,2,2,4), 0xffffffff,
    cop1(2,4,31), i(15,0,17,0x7000),
    i(0x39,17,5,0), i(0x39,17,6,4), i(0x39,17,7,8),
    i(0x39,17,8,12), i(0x39,17,9,16), i(0x2b,17,4,20),
    0x0000000d,
]
assert len(COP1_PROGRAM) == 38
COP1_WORDS = COP1_PROGRAM + [0]*(64-len(COP1_PROGRAM)) + [
    0x80000000,0x00000001,0x7fc12345,0x7f7fffff,
]

# Integer -> single -> integer with nonrepresentable low bits, INT_MAX,
# exponent-255 saturation and negative fractional truncation. FCR31 must
# survive untouched; eight output words are checked in scratchpad.
CONVERT_PROGRAM = [
    i(15,0,8,0x0010), i(13,8,8,0x0100), i(15,0,17,0x7000),
    i(15,0,9,0xa583), i(13,9,9,0xc07b), cop1(6,9,31),
    i(0x31,8,1,0), cop1(20,0,1,2,0x20), single(0x24,2,fd=3),
    i(0x39,17,2,0), i(0x39,17,3,4),
    i(0x31,8,4,4), cop1(20,0,4,5,0x20), single(0x24,5,fd=6),
    i(0x39,17,5,8), i(0x39,17,6,12),
    i(0x31,8,7,8), single(0x24,7,fd=8),
    i(0x31,8,9,12), single(0x24,9,fd=10),
    i(0x39,17,8,16), i(0x39,17,10,20),
    i(0x31,8,11,16), single(0x24,11,fd=12), i(0x39,17,12,24),
    cop1(0,2,3), cop1(2,4,31), i(0x2b,17,4,28),
    0x0000000d,
]
assert len(CONVERT_PROGRAM) == 29
CONVERT_WORDS = CONVERT_PROGRAM + [0]*(64-len(CONVERT_PROGRAM)) + [
    0x01000003,0x7fffffff,0x7fc12345,0xffc12345,0xbfe00000,
]

# Arithmetic, ACC writes, overflow then underflow then a normal result.
# Current O/U must clear while sticky SO/SU survive; store every stage.
ARITHMETIC_PROGRAM = [
    i(15,0,8,0x0010), i(13,8,8,0x0100), i(15,0,17,0x7000),
    i(0x31,8,1,0), i(0x31,8,2,4),
    single(0,1,2,3), single(1,2,1,4), single(2,3,4,5),
    i(0x39,17,3,0), i(0x39,17,4,4), i(0x39,17,5,8),
    single(0x18,1,2), single(0x19,2,1), single(0x1a,3,4),
    i(0x31,8,6,8), i(0x31,8,7,12), single(2,6,7,8), cop1(2,9,31),
    i(0x39,17,8,12), i(0x2b,17,9,16),
    i(0x31,8,9,16), i(0x31,8,10,20), single(2,9,10,11), cop1(2,10,31),
    i(0x39,17,11,20), i(0x2b,17,10,24),
    single(0,1,2,12), cop1(2,4,31), i(0x39,17,12,28), i(0x2b,17,4,32),
    single(0x24,5,fd=13), cop1(0,2,13), 0x0000000d,
]
assert len(ARITHMETIC_PROGRAM) == 33
ARITHMETIC_WORDS = ARITHMETIC_PROGRAM + [0]*(64-len(ARITHMETIC_PROGRAM)) + [
    0x3fc00000,0x40100000,0x7f7fffff,0x40000000,0x00800000,0x3f000000,
]

# DIV/SQRT nearest rounding, negative root, x/0, 0/0 and quiet negative zero.
# Record results and I/D/SI/SD at each stage; SQRT's EE source is ft.
DIVIDE_UNIT_PROGRAM = [
    i(15,0,8,0x0010), i(13,8,8,0x0100), i(15,0,17,0x7000),
    i(0x31,8,1,0), i(0x31,8,2,4), single(3,1,2,3),
    i(0x31,8,5,8), single(4,0,5,4), i(0x39,17,3,0), i(0x39,17,4,4),
    i(0x31,8,6,12), single(4,0,6,7), cop1(2,9,31),
    i(0x39,17,7,8), i(0x2b,17,9,12),
    single(3,1,0,8), cop1(2,10,31), i(0x39,17,8,16), i(0x2b,17,10,20),
    single(3,0,0,9), cop1(2,11,31), i(0x39,17,9,24), i(0x2b,17,11,28),
    i(0x31,8,10,16), single(4,0,10,11), cop1(2,12,31),
    i(0x39,17,11,32), i(0x2b,17,12,36),
    single(3,1,2,12), cop1(2,4,31), i(0x39,17,12,40), i(0x2b,17,4,44),
    cop1(0,2,3), 0x0000000d,
]
assert len(DIVIDE_UNIT_PROGRAM)==34
DIVIDE_UNIT_WORDS = DIVIDE_UNIT_PROGRAM+[0]*(64-len(DIVIDE_UNIT_PROGRAM))+[
    0x3f800000,0x40400000,0x40000000,0xc0800000,0x80000000,
]

# Seed ACC, use all four MAC forms, read it back without changing it, then
# exercise RSQRT with normal, negative and negative-zero root operands.
COMPOSED_PROGRAM = [
    i(15,0,8,0x0010),i(13,8,8,0x0100),i(15,0,17,0x7000),
    i(0x31,8,1,0),i(0x31,8,2,4),i(0x31,8,3,8),
    single(0x1a,1,2),single(0x1c,1,3,4),single(0x1d,1,3,5),
    single(0x1e,1,3),single(0x1f,2,3),single(0x1c,0,0,6),
    i(0x31,8,7,12),single(0x16,2,7,8),
    i(0x39,17,4,0),i(0x39,17,5,4),i(0x39,17,6,8),i(0x39,17,8,12),
    i(0x31,8,9,16),single(0x16,2,9,10),cop1(2,9,31),
    i(0x39,17,10,16),i(0x2b,17,9,20),
    i(0x31,8,11,20),single(0x16,2,11,12),cop1(2,10,31),
    i(0x39,17,12,24),i(0x2b,17,10,28),
    single(0x16,2,7,13),cop1(2,4,31),i(0x39,17,13,32),i(0x2b,17,4,36),
    single(0x24,4,fd=14),cop1(0,2,14),0x0000000d,
]
assert len(COMPOSED_PROGRAM)==35
COMPOSED_WORDS=COMPOSED_PROGRAM+[0]*(64-len(COMPOSED_PROGRAM))+[
    0x3fc00000,0x40000000,0x3f000000,0x40800000,0xc0800000,0x80000000,
]

# Paired products, all HI/LO words, then byte-aligned 256-to-128 shifts at
# SA=8,15,2 produced by MTSA/MTSAB/MTSAH. Nine vectors go to scratchpad.
HORIZONTAL_PROGRAM = [
    i(15,0,8,0x0010),i(13,8,8,0x0100),i(15,0,17,0x7000),
    i(0x1e,8,9,0),i(0x1e,8,10,16),
    mmi(9,17,9,10,11),mmi(9,9,0,0,12),mmi(9,8,0,0,13),
    i(0x1f,17,11,0),i(0x1f,17,12,16),i(0x1f,17,13,32),
    mmi(9,21,9,10,14),mmi(9,9,0,0,15),mmi(9,8,0,0,16),
    i(0x1f,17,14,48),i(0x1f,17,15,64),i(0x1f,17,16,80),
    i(0x1e,8,19,32),i(0x1e,8,20,48),i(9,0,4,8),
    (4<<21)|0x29,mmi(0x28,27,19,20,21),i(0x1f,17,21,96),
    i(1,4,0x18,7),mmi(0x28,27,19,20,22),i(0x1f,17,22,112),
    i(1,4,0x19,1),mmi(0x28,27,19,20,23),i(0x1f,17,23,128),
    (2<<11)|0x28,i(0x23,17,4,48),0x0000000d,
]
assert len(HORIZONTAL_PROGRAM)==32
HORIZONTAL_WORDS=HORIZONTAL_PROGRAM+[0]*(64-len(HORIZONTAL_PROGRAM))+[
    0x00020001,0x00040003,0x00060005,0x00080007,
    0x00020002,0x00020002,0x00020002,0x00020002,
    0x83828180,0x87868584,0x8b8a8988,0x8f8e8d8c,
    0x03020100,0x07060504,0x0b0a0908,0x0f0e0d0c,
]


# Signed word accumulation with lower-bank correction, wrapped wide sums,
# dependent subtraction and an aliased final destination. Nine SPR vectors.
WORD_MAC_PROGRAM = [
    i(15,0,8,0x0010),i(13,8,8,0x0100),i(15,0,17,0x7000),
    i(0x1e,8,9,0),i(0x1e,8,10,16),i(0x1e,8,11,32),i(0x1e,8,12,48),
    mmi(0x29,8,11,0,0),mmi(0x29,9,12,0,0),
    mmi(9,0,9,10,13),mmi(9,9,0,0,14),mmi(9,8,0,0,15),
    i(0x1f,17,13,0),i(0x1f,17,14,16),i(0x1f,17,15,32),
    mmi(9,4,9,10,16),mmi(9,9,0,0,18),mmi(9,8,0,0,19),
    i(0x1f,17,16,48),i(0x1f,17,18,64),i(0x1f,17,19,80),
    mmi(9,0,9,10,9),mmi(9,9,0,0,20),mmi(9,8,0,0,21),
    i(0x1f,17,9,96),i(0x1f,17,20,112),i(0x1f,17,21,128),
    (2<<11)|0x12,(4<<11)|0x10,0x0000000d,
]
assert len(WORD_MAC_PROGRAM)==30
WORD_MAC_WORDS=WORD_MAC_PROGRAM+[0]*(64-len(WORD_MAC_PROGRAM))+[
    2,0x11223344,0x80000000,0x55667788,
    0x7fffffff,0xdeadbeef,0x80000000,0xcafebabe,
    0,0x12345678,0x7fffffff,0x87654321,
    0xffffffff,0x44444444,0,0x99999999,
]


ROM_VECTOR_WORDS = [
    i(15,0,8,0xbfc0),i(15,0,9,0x0040),(0x10<<26)|(4<<21)|(9<<16)|(12<<11),
    (8<<21)|(31<<11)|9,0,12,
    i(15,0,10,0x9fc0),i(0x23,10,11,0x1000),i(0x2b,17,11,8),i(9,2,2,1),13,
]
assert len(ROM_VECTOR_WORDS)==11


CONTROL_WORDS = [
    i(15,0,17,0x7000),i(9,0,8,-1),
    (0x10<<26)|(4<<21)|(8<<16)|(16<<11),(0x10<<26)|(9<<16)|(16<<11),i(0x2b,17,9,0),
    (0x10<<26)|(4<<21)|(16<<11),(0x10<<26)|(10<<16)|(16<<11),i(0x2b,17,10,4),
    0x42000038,(0x10<<26)|(11<<16)|(12<<11),i(0x2b,17,11,8),
    0x42000039,(0x10<<26)|(12<<16)|(12<<11),i(0x2b,17,12,12),
    i(9,0,13,0x10),(0x10<<26)|(4<<21)|(13<<16)|(12<<11),
    0x42000038,(0x10<<26)|(14<<16)|(12<<11),i(0x2b,17,14,16),
    i(15,0,13,2),i(13,13,13,0x10),(0x10<<26)|(4<<21)|(13<<16)|(12<<11),
    0x42000038,(0x10<<26)|(15<<16)|(12<<11),i(0x2b,17,15,20),
    0x42000039,(0x10<<26)|(16<<16)|(12<<11),i(0x2b,17,16,24),
    (0x10<<26)|(2<<16)|(16<<11),(0x10<<26)|(4<<16)|(12<<11),13,
]
assert len(CONTROL_WORDS)==31

INTC_WORDS = [
    # configure_bundled seeds raw latch bits 2 and 9; no peripheral routing.
    i(15,0,17,0x7000),i(15,0,8,0x1000),i(13,8,8,0xf000),
    i(0x23,8,9,0),i(0x2b,17,9,0),
    i(9,0,10,4),i(0x2b,8,10,16),i(0x23,8,11,16),i(0x2b,17,11,4),
    i(0x2b,8,10,0),i(0x23,8,12,0),i(0x2b,17,12,8),
    i(15,0,13,0x9000),i(13,13,13,0xf010),i(9,0,14,0x204),
    i(0x2b,13,14,0),i(0x23,13,15,0),i(0x2b,17,15,12),
    i(0x2b,13,14,0),i(0x23,13,16,0),i(0x2b,17,16,16),
    i(9,0,10,-1),i(0x2b,8,10,0),i(0x23,8,2,0),i(0x23,8,4,16),
    i(0x2b,17,2,20),i(0x2b,17,4,24),13,
]
assert len(INTC_WORDS)==28

INTERRUPT_WORDS = [
    i(15,0,17,0x7000),i(15,0,8,0x1000),i(13,8,8,0xf000),
    i(9,0,9,4),i(0x2b,8,9,16),i(15,0,10,1),i(13,10,10,0x401),cop0(True,10,12),
    i(9,0,2,0x2468),i(0x23,8,11,0),i(0x2b,17,11,12),
    i(0x23,8,12,16),i(0x2b,17,12,16),cop0(False,4,13),13,
]
INTERRUPT_HANDLER = [
    cop0(False,26,14),cop0(False,27,13),i(0x2b,17,26,0),i(0x2b,17,27,4),
    i(0x23,8,13,0),i(0x2b,17,13,8),i(0x2b,8,13,0),0x42000018,
]
assert len(INTERRUPT_WORDS)==15 and len(INTERRUPT_HANDLER)==8

INTC_LANES_WORDS = [
    # Harness seeds raw STAT=0x80808081; no peripheral source routing.
    i(15,0,17,0x7000),i(15,0,8,0x1000),i(13,8,8,0xf000),
    i(0x20,8,9,3),i(0x2b,17,9,0),i(0x24,8,10,3),i(0x2b,17,10,4),
    i(0x21,8,11,2),i(0x2b,17,11,8),i(0x25,8,12,2),i(0x2b,17,12,12),
    i(9,0,13,1),i(0x28,8,13,0),i(0x23,8,14,0),i(0x2b,17,14,16),
    i(9,0,15,0x8080),i(0x29,8,15,2),i(0x23,8,2,0),i(0x2b,17,2,20),
    i(15,0,16,0x9000),i(13,16,16,0xf010),i(9,0,13,0x201),
    i(0x29,16,13,0),i(0x25,16,4,0),i(0x2b,17,4,24),
    i(0x28,16,13,1),i(0x25,16,5,0),i(0x2b,17,5,28),
    i(0x29,16,15,2),i(0x23,16,6,0),i(0x2b,17,6,32),
    i(0x28,16,13,0),i(0x25,16,7,0),i(0x2b,17,7,36),
    i(0x29,8,15,0),i(0x23,8,2,0),i(0x2b,17,2,40),
    i(0x25,16,4,0),i(0x2b,17,4,44),13,
]
assert len(INTC_LANES_WORDS)==40


def write_elf(target, words, handler=None, handler_address=0x80000180):
    target = Path(target)
    ident = b"\x7fELF" + bytes([1, 1, 1]) + bytes(9)
    code = struct.pack("<" + "I" * len(words), *words)
    header = struct.pack("<16sHHIIIIIHHHHHH", ident, 2, 8, 1, BASE, 52, 0,
                         0x20924001, 52, 32, 2 if handler else 1, 0, 0, 0)
    phdr = struct.pack("<IIIIIIII", 1, 0x1000, BASE, BASE, len(code), len(code) + 16, 5, 0x1000)
    if handler:
        handler_code = struct.pack("<" + "I" * len(handler), *handler)
        phdr += struct.pack("<IIIIIIII", 1, 0x2000, handler_address, handler_address & 0x1fffffff, len(handler_code), len(handler_code), 5, 4)
    target.parent.mkdir(parents=True, exist_ok=True)
    content = (header + phdr).ljust(0x1000, b"\0") + code
    if handler:
        content = content.ljust(0x2000, b"\0") + handler_code
    target.write_bytes(content)
    print(f"Created {target}: {len(words)} payload words")


if __name__ == "__main__":
    write_elf(sys.argv[1], WORDS)
    if len(sys.argv) > 2:
        write_elf(sys.argv[2], EXTENDED_WORDS)
    if len(sys.argv) > 3:
        write_elf(sys.argv[3], SYSTEM_WORDS, SYSTEM_HANDLER)
    if len(sys.argv) > 4:
        write_elf(sys.argv[4], PACKED_WORDS)
    if len(sys.argv) > 5:
        write_elf(sys.argv[5], ACCUMULATOR_WORDS)
    if len(sys.argv) > 6:
        write_elf(sys.argv[6], COP1_WORDS)
    if len(sys.argv) > 7:
        write_elf(sys.argv[7], CONVERT_WORDS)
    if len(sys.argv) > 8:
        write_elf(sys.argv[8], ARITHMETIC_WORDS)
    if len(sys.argv) > 9:
        write_elf(sys.argv[9], DIVIDE_UNIT_WORDS)
    if len(sys.argv) > 10:
        write_elf(sys.argv[10], COMPOSED_WORDS)
    if len(sys.argv) > 11:
        write_elf(sys.argv[11], HORIZONTAL_WORDS)
    if len(sys.argv) > 12:
        write_elf(sys.argv[12], WORD_MAC_WORDS)
    if len(sys.argv) > 13:
        write_elf(sys.argv[13], ROM_VECTOR_WORDS)
    if len(sys.argv) > 14:
        write_elf(sys.argv[14], CONTROL_WORDS)
    if len(sys.argv) > 15:
        write_elf(sys.argv[15], INTC_WORDS)
    if len(sys.argv) > 16:
        write_elf(sys.argv[16], INTERRUPT_WORDS, INTERRUPT_HANDLER, 0x80000200)
    if len(sys.argv) > 17:
        write_elf(sys.argv[17], INTC_LANES_WORDS)

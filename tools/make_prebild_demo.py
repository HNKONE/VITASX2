#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Create an original, small ISO9660 homebrew disc; no BIOS/game data included."""
import argparse
import pathlib
import struct

SECTOR = 2048

def both16(n):
    return struct.pack('<H', n) + struct.pack('>H', n)

def both32(n):
    return struct.pack('<I', n) + struct.pack('>I', n)

def record(name, lba, size, directory=False):
    name = name if isinstance(name, bytes) else name.encode('ascii')
    length = 33 + len(name) + (not (len(name) & 1))
    return (bytes([length, 0]) + both32(lba) + both32(size) + bytes([126, 11, 11, 0, 0, 0, 0])
            + bytes([2 if directory else 0, 0, 0]) + both16(1) + bytes([len(name)]) + name + bytes(length - 33 - len(name)))

def demo_elf():
    # ADDIU v0,zero,0x1234; BREAK. Original program for loader/CPU verification.
    code = struct.pack('<II', 0x24021234, 0x0000000d)
    header = struct.pack('<16sHHIIIIIHHHHHH', b'\x7fELF\x01\x01\x01' + bytes(9), 2, 8, 1,
                         0x100000, 52, 0, 0, 52, 32, 1, 0, 0, 0)
    program = struct.pack('<8I', 1, 0x100, 0x100000, 0x100000, len(code), len(code), 5, 0x100)
    return (header + program).ljust(0x100, b'\0') + code

def write_iso(path, elf=None, *, cnf=None, nested=False, high=False):
    elf = demo_elf() if elf is None else elf
    executable = 'BOOT/DEMO.ELF;1' if nested else 'DEMO.ELF;1'
    if cnf is None:
        cnf = ('BOOT2 = cdrom0:\\' + executable.replace('/', '\\') + '\r\nVER = 1.00\r\nVMODE = NTSC\r\n').encode()
    elf_lba = (1 << 21) + 3 if high else 24
    blocks = max(32, elf_lba + (len(elf) + SECTOR - 1) // SECTOR + 1)
    root = record(b'\0', 20, SECTOR, True) + record(b'\1', 20, SECTOR, True) + record('SYSTEM.CNF;1', 21, len(cnf))
    if nested:
        root += record('BOOT', 23, SECTOR, True)
    else:
        root += record('DEMO.ELF;1', elf_lba, len(elf))
    pvd = bytearray(SECTOR)
    pvd[:7] = b'\x01CD001\x01'
    pvd[8:40] = b'VITASX2'.ljust(32, b' ')
    pvd[40:72] = b'VITASX2 PREBILD HOMEBREW'.ljust(32, b' ')
    pvd[80:88] = both32(blocks)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(SECTOR)
    little_paths = struct.pack('<BBIH', 1, 0, 20, 1) + b'\0\0'
    big_paths = struct.pack('>BBIH', 1, 0, 20, 1) + b'\0\0'
    if nested:
        little_paths += struct.pack('<BBIH', 4, 0, 23, 1) + b'BOOT'
        big_paths += struct.pack('>BBIH', 4, 0, 23, 1) + b'BOOT'
    pvd[132:140] = both32(len(little_paths))
    pvd[140:144] = struct.pack('<I', 18)
    pvd[148:152] = struct.pack('>I', 19)
    for offset in (813, 830, 847, 864):
        pvd[offset:offset+17] = b'0000000000000000\0'
    pvd[156:190] = record(b'\0', 20, SECTOR, True)
    pvd[881] = 1
    with open(path, 'wb') as f:
        f.truncate(blocks * SECTOR)
        def put(lba, value):
            f.seek(lba * SECTOR)
            f.write(value)
        put(16, pvd)
        put(17, b'\xffCD001\x01' + bytes(SECTOR - 7))
        put(18, little_paths)
        put(19, big_paths)
        put(20, root)
        put(21, cnf)
        if nested:
            put(23, record(b'\0', 23, SECTOR, True) + record(b'\1', 20, SECTOR, True) + record('DEMO.ELF;1', elf_lba, len(elf)))
        put(elf_lba, elf)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=pathlib.Path)
    args = parser.parse_args()
    write_iso(args.output)
    print(f'Original homebrew ISO: {args.output} ({args.output.stat().st_size} bytes)')

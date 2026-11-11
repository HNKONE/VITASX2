#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import os
import pathlib
import struct
import subprocess
import tempfile
from make_prebild_demo import write_iso, demo_elf, SECTOR, both32

parser = argparse.ArgumentParser()
parser.add_argument('--host', required=True)
parser.add_argument('--smoke', required=True)
args = parser.parse_args()
checks = 0

def run(path, mode='--boot-iso', expected=0, needle=None):
    global checks
    proc = subprocess.run([args.host, mode, str(path)], text=True, capture_output=True, timeout=30)
    assert proc.returncode == expected, (path.name, proc.returncode, proc.stdout, proc.stderr)
    if needle:
        assert needle in proc.stdout + proc.stderr, (needle, proc.stdout, proc.stderr)
    checks += 1
    return proc.stdout

with tempfile.TemporaryDirectory(prefix='vitasx2-iso-') as root:
    root = pathlib.Path(root)
    disc = root / 'homebrew.iso'
    write_iso(disc)
    run(disc, needle='00001234')
    run(disc, '--inspect-iso', needle='ELF has not been validated or executed')
    write_iso(disc, nested=True, cnf=b'boot2 = "cdrom0:\\boot\\demo.elf;1"\n')
    run(disc, needle='00001234')
    write_iso(disc, high=True)
    assert disc.stat().st_size > 2**32
    run(disc, needle='00001234')
    # Previously tested guest ELF travels through the ISO reader unchanged.
    write_iso(disc, pathlib.Path(args.smoke).read_bytes())
    run(disc, needle='BREAK')
    bad_cnfs = [b'BOOT = cdrom0:\\DEMO.ELF;1\n', b'BOOT2 = host:game.elf\n',
                b'BOOT2 = cdrom0:\\..\\DEMO.ELF;1\n', b'BOOT2 = cdrom0:\\DEMO.ELF;1\nBOOT2 = cdrom0:\\DEMO.ELF;1\n',
                b'BOOT2 = cdrom0:\\missing.elf;1\n', b'BOOT2 = cdrom0:\\DEMO.ELF;1\0\n',
                b'BOOT2 = cdrom0:\\DEMO.ELF;1/\n', b'BOOT2 = cdrom0:\\A//B\n']
    for cnf in bad_cnfs:
        write_iso(disc, cnf=cnf)
        run(disc, expected=1, needle='REJECTED')
    write_iso(disc, cnf=b'BOOT2=cdrom0:\\DEMO.ELF;1')
    run(disc, needle='00001234')
    # Corrupt independent filesystem fields, preserving the rest of the image.
    mutations = [
        (16*SECTOR+1, b'XXXXX'), (16*SECTOR+128, b'\x00\x04\x04\x00'),
        (16*SECTOR+84, b'\0'*4), (16*SECTOR+156+2, both32(0xffffffff)),
        (16*SECTOR+156+10, both32(9*1024*1024)), (20*SECTOR, b'\x01'),
        (20*SECTOR+25, b'\x80'), (20*SECTOR+32, b'\xff'),
        (20*SECTOR+2, both32(0xffffffff)), (20*SECTOR+26, b'\x01'),
    ]
    for offset, data in mutations:
        write_iso(disc)
        with disc.open('r+b') as f:
            f.seek(offset)
            f.write(data)
        run(disc, expected=1, needle='REJECTED')
    write_iso(disc, b'not an ELF')
    run(disc, expected=1, needle='ELF')
    unsupported = bytearray(demo_elf())
    unsupported[0x100:0x104] = struct.pack('<I', 0x48000000)
    write_iso(disc, unsupported)
    run(disc, expected=2, needle='UNSUPPORTED')
    loop = bytearray(demo_elf())
    loop[0x100:0x108] = struct.pack('<II', 0x08040000, 0)
    write_iso(disc, loop)
    run(disc, expected=2, needle='INSTRUCTION LIMIT')
    write_iso(disc)
    with disc.open('ab') as f:
        f.write(b'x')
    run(disc, expected=1, needle='2048')
    disc.write_bytes(b'bad disc')
    run(disc, expected=1)
    run(root/'missing.iso', expected=1)
    rom = root/'synthetic.rom'
    with rom.open('wb') as f:
        f.truncate(4*1024*1024)
        f.seek(0)
        f.write(struct.pack('<II', 0x24021234, 0x0000000d))
    run(rom, '--boot-bios', needle='00001234')
    rom.write_bytes(b'bad BIOS')
    run(rom, '--boot-bios', expected=1, needle='REJECTED')
print(f'PREBILD ISO/ROM {checks}/{checks} PASS (synthetic fixtures; not commercial-game compatibility)')

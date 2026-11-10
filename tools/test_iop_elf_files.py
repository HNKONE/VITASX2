#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Isolated parser/file/CLI fixtures; never use an external user's ELF."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('--runner', required=True)
p.add_argument('--host', required=True)
p.add_argument('--elf', type=Path, required=True)
a = p.parse_args()
image = a.elf.read_bytes()
with tempfile.TemporaryDirectory(prefix='iop-elf-', dir=a.elf.parent) as folder:
    root = Path(folder)
    badflags = bytearray(image)
    struct.pack_into('<I', badflags, 36, 0x20924001)
    loop = bytearray(image)
    struct.pack_into('<II', loop, 0x100, 0x1000ffff, 0)
    for name, data in [('valid.elf', image), ('empty.elf', b''), ('short.elf', image[:51]),
                       ('badflags.elf', badflags), ('truncated.elf', image[:-1]), ('loop.elf', loop)]:
        (root / name).write_bytes(data)
    (root / 'directory').mkdir()
    with (root / 'huge.elf').open('wb') as f:
        f.seek(4 * 1024 * 1024)
        f.write(b'\0')
    subprocess.run([a.runner, str(root)], check=True, timeout=30)
    cases = [('--iop-elf-check', 'valid.elf', 0, 'IOP ELF SMOKE PASS', 10),
             ('--iop-elf', 'valid.elf', 0, 'IOP ELF STOP', 10),
             ('--iop-elf', 'loop.elf', 1, 'INSTRUCTION LIMIT', 1000000),
             ('--iop-elf', 'badflags.elf', 1, 'IOP ELF REJECTED', None),
             ('--iop-elf', 'truncated.elf', 1, 'IOP ELF REJECTED', None)]
    for option, name, code, marker, instructions in cases:
        r = subprocess.run([a.host, option, str(root / name)], capture_output=True, text=True, timeout=30)
        assert r.returncode == code and marker in r.stdout + r.stderr, r.stdout + r.stderr
        if instructions is not None:
            assert f'Instructions={instructions} ' in r.stdout, r.stdout
        assert ('IOP ELF SMOKE PASS' in r.stdout) == (option == '--iop-elf-check'), r.stdout
    print('IOP ELF CLI 5/5 PASS')

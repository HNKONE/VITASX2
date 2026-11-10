#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Provide isolated file fixtures to native ROM I/O tests; never touch user ROMs."""
import argparse
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--runner', required=True)
parser.add_argument('--host', required=True)
parser.add_argument('--rom', required=True, type=Path)
parser.add_argument('--iop', action='store_true')
args = parser.parse_args()
image = args.rom.read_bytes()
assert len(image) == 4 * 1024 * 1024
with tempfile.TemporaryDirectory(prefix='rom-io-', dir=args.rom.parent) as folder:
    root = Path(folder)
    for name, content in [('valid.rom', image), ('empty.rom', b''),
                          ('short.rom', image[:-1]), ('long.rom', image + b'\0'),
                          ('zero.rom', bytes(len(image)))]:
        (root / name).write_bytes(content)
    (root / 'directory').mkdir()
    with (root / 'huge.rom').open('wb') as stream:
        stream.seek(1 << 31)
        stream.write(b'\0')
    subprocess.run([args.runner, str(root)], check=True)
    for name, status, marker, instructions in [('valid.rom', 0, 'BREAK', 44 if args.iop else 46),
                                               ('zero.rom', 1, 'INSTRUCTION LIMIT', 1000000),
                                               ('short.rom', 1, 'ROM REJECTED', None)]:
        result = subprocess.run([args.host, '--iop-boot-file-check' if args.iop else '--rom-probe', str(root / name)],
                                capture_output=True, text=True, timeout=30)
        assert result.returncode == status, result.stdout + result.stderr
        assert marker in result.stdout + result.stderr, result.stdout + result.stderr
        if args.iop:
            assert ('IOP BOOT ROM PASS' in result.stdout) == (name == 'valid.rom')
        else:
            assert 'BOOT ROM PASS' not in result.stdout
        if instructions is not None:
            assert f'Instructions={instructions} ' in result.stdout
            if not args.iop:
                assert 'ROM PROBE STOP' in result.stdout
    print('IOP ROM FILE CLI 3/3 PASS' if args.iop else 'ROM PROBE CLI 3/3 PASS')

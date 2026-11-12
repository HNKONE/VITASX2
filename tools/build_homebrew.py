#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile original freestanding MIPS-II C/assembly; never synthesize ELF bytes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import struct
import sys

p = argparse.ArgumentParser()
p.add_argument('--zig', required=True, help='Path to pinned Zig 0.13.0 executable')
p.add_argument('--output', required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
output = Path(a.output).resolve()
output.parent.mkdir(parents=True, exist_ok=True)
zig = str(Path(a.zig).resolve())
version = subprocess.check_output([zig, 'version'], text=True).strip()
if version != '0.13.0':
    raise SystemExit('Requires pinned Zig 0.13.0; got ' + version)
command = [zig, 'cc', '-target', 'mipsel-freestanding', '-mcpu=mips2-fp64-fpxx+soft_float+noabicalls', '-mabi=32',
           '-msoft-float', '-mfp32', '-mno-abicalls', '-fno-pic', '-fno-lto', '-G0', '-O2', '-g0',
           '-ffreestanding', '-fno-builtin', '-fno-stack-protector', '-nostdlib',
           '-Werror', '-Wall', '-Wextra', '-Wl,--build-id=none', '-Wl,-e,_start',
           '-Wl,-T,' + str(root/'homebrew/link.ld'),
           str(root/'homebrew/start.S'), str(root/'homebrew/tiles.c'), '-o', str(output)]
env = dict(os.environ)
for name in ('ZIG_GLOBAL_CACHE_DIR', 'ZIG_LOCAL_CACHE_DIR'):
    env.setdefault(name, str(output.parent / name.lower()))
compiled = subprocess.run(command, check=True, env=env, text=True, capture_output=True)
if compiled.stderr:
    sys.stderr.write(compiled.stderr)
    if 'warning:' in compiled.stderr:
        raise SystemExit('Guest compiler/linker emitted warnings')
binary = output.read_bytes()
assert binary[:7] == b'\x7fELF\x01\x01\x01'
assert struct.unpack_from('<HHI', binary, 16) == (2, 8, 1)
assert struct.unpack_from('<I', binary, 36)[0] == 0x10001001, 'Wrong guest ISA/ABI flags'
entry, phoff = struct.unpack_from('<II', binary, 24)
count = struct.unpack_from('<H', binary, 44)[0]
assert count and phoff+count*32 <= len(binary)
executable = False
for n in range(count):
    kind, offset, address, _, filesz, memsz, flags, _ = struct.unpack_from('<8I', binary, phoff+n*32)
    assert kind not in (2,3), 'Unexpected dynamic guest'
    if kind == 1:
        assert filesz <= memsz and offset+filesz <= len(binary)
        assert address+memsz <= 32*1024*1024
        executable |= bool(flags & 1) and address <= entry and entry+4 <= address+memsz
assert executable, 'Entry outside executable segment'
print(json.dumps({'compiler': 'Zig '+version+' / Clang', 'target': 'MIPS-II LE O32 soft-float',
                  'file': output.name, 'bytes': output.stat().st_size,
                  'sha256': hashlib.sha256(output.read_bytes()).hexdigest()}, sort_keys=True))

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the isolated application's identity and essential VPK payloads."""
import argparse
import hashlib
import pathlib
import struct
import zipfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('vpk', type=pathlib.Path)
a = p.parse_args()
with zipfile.ZipFile(a.vpk) as z:
    assert z.testzip() is None, 'ZIP CRC failed'
    names = z.namelist()
    assert len(names) == len(set(names)), 'duplicate VPK entries'
    for name in ['eboot.bin', 'sce_sys/param.sfo', 'sce_sys/icon0.png', 'prebild-demo.iso',
                 'prebild-readme.txt', 'licenses/GPL-3.0.txt', 'licenses/SoftFloat.txt', 'licenses/THIRD_PARTY.md']:
        assert name in names, f'missing {name}'
    assert z.read('eboot.bin')[:4] == b'SCE\0', 'not a Vita SELF'
    sfo = z.read('sce_sys/param.sfo')
    magic, version, keys, data, count = struct.unpack_from('<5I', sfo)
    assert magic == 0x46535000 and version == 0x101
    values = {}
    for i in range(count):
        key, fmt, length, maximum, offset = struct.unpack_from('<HHIII', sfo, 20 + i * 16)
        assert length <= maximum and data + offset + length <= len(sfo)
        name = sfo[keys + key:sfo.index(0, keys + key)].decode()
        raw = sfo[data + offset:data + offset + length]
        values[name] = raw.rstrip(b'\0').decode() if fmt == 0x204 else raw
    assert values['TITLE_ID'] == 'HNKVITAPB', values
    assert values['TITLE'] == 'VITASX2 prebild', values
    assert values['APP_VER'] == '00.01', values
    assert values['TITLE_ID'] != 'HNKVITA02'
    icon = z.read('sce_sys/icon0.png')
    assert icon[:8] == b'\x89PNG\r\n\x1a\n' and struct.unpack_from('>II', icon, 16) == (128,128)
    print('VPK CRC / SELF / Title ID / version / icon / demo / licenses PASS')
    print('Title ID:', values['TITLE_ID'], '|', values['TITLE'], '|', values['APP_VER'])
print('SHA256', hashlib.sha256(a.vpk.read_bytes()).hexdigest(), a.vpk.name)

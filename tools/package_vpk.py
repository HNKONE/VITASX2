#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import zipfile

def verify(path, app_version, guest):
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None, 'VPK ZIP CRC failure'
        assert z.read('eboot.bin'), 'Missing executable'
        assert z.read('homebrew.elf') == guest.read_bytes(), 'Wrong compiled guest'
        s = z.read('sce_sys/param.sfo')
        magic, _, keys, data, count = struct.unpack_from('<5I', s)
        assert magic == 0x46535000
        fields = {}
        for i in range(count):
            key, _, length, _, offset = struct.unpack_from('<HHIII', s, 20+i*16)
            name = s[keys+key:].split(b'\0',1)[0].decode()
            fields[name] = s[data+offset:data+offset+length].rstrip(b'\0')
        assert fields['APP_VER'] == app_version.encode()
        assert fields['TITLE_ID'] == b'HNKVITA02'
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    p = argparse.ArgumentParser()
    p.add_argument('--vpk', type=Path, required=True)
    p.add_argument('--guest', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--version', required=True)
    p.add_argument('--app-version', required=True)
    a = p.parse_args()
    digest = verify(a.vpk, a.app_version, a.guest)
    a.output.mkdir(parents=True, exist_ok=True)
    package = a.output / ('VITASX2-'+a.version+'.vpk')
    shutil.copyfile(a.vpk, package)
    shutil.copyfile(a.guest, a.output/'homebrew.elf')
    receipt = {'version':a.version,'app_version':a.app_version,'source':os.environ['GITHUB_SHA'], 'vpk_sha256':digest,'vpk_bytes':package.stat().st_size,'guest_sha256':hashlib.sha256(a.guest.read_bytes()).hexdigest(),'zip_sfo_guest_checks':'PASS'}
    (a.output/'receipt.json').write_text(json.dumps(receipt, indent=2, sort_keys=True)+'\n')
    (a.output/'SHA256SUMS').write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.name+'\n' for f in (package,a.output/'homebrew.elf',a.output/'receipt.json')))
    print(json.dumps(receipt, sort_keys=True))
if __name__ == '__main__':
    main()

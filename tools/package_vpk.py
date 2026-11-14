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
from sdk_elf import image_digest
def sdk_spec():
    import json
    return json.loads((Path(__file__).resolve().parents[1]/"ci/ps2sdk-probe.json").read_text())

def verify(path, app_version, guest, sdk=None):
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None, 'VPK ZIP CRC failure'
        assert z.read('eboot.bin'), 'Missing executable'
        assert z.read('homebrew.elf') == guest.read_bytes(), 'Wrong compiled guest'
        if sdk:
            assert z.read('sdk-hello.elf')==sdk.read_bytes(),'Wrong SDK executable'
            assert image_digest(sdk)==sdk_spec()['bundled_image_sha256']
            for name,d in sdk_spec()['sources'].items():assert hashlib.sha256(z.read('sdk-hello.c' if name=='helloworld.c' else 'sdk-hello.Makefile')).hexdigest()==d
            assert z.read('PS2SDK-LICENSE.txt')==(Path(__file__).resolve().parents[1]/'third_party/ps2sdk/LICENSE').read_bytes()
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
    p.add_argument('--sdk', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--version', required=True)
    p.add_argument('--app-version', required=True)
    a = p.parse_args()
    digest = verify(a.vpk, a.app_version, a.guest, a.sdk)
    a.output.mkdir(parents=True, exist_ok=True)
    package = a.output / ('VITASX2-'+a.version+'.vpk')
    shutil.copyfile(a.vpk, package)
    shutil.copyfile(a.guest, a.output/'homebrew.elf')
    receipt = {'version':a.version,'app_version':a.app_version,'source':os.environ['GITHUB_SHA'], 'vpk_sha256':digest,'vpk_bytes':package.stat().st_size,'guest_sha256':hashlib.sha256(a.guest.read_bytes()).hexdigest(),'zip_sfo_guest_checks':'PASS'}
    receipt.update(sdk_elf_sha256=hashlib.sha256(a.sdk.read_bytes()).hexdigest(),sdk_image_sha256=image_digest(a.sdk),sdk_checks='PASS')
    for name in ('sdk-hello.elf','sdk-hello.c','sdk-hello.Makefile'):shutil.copyfile(a.sdk.parent/name,a.output/name)
    (a.output/'receipt.json').write_text(json.dumps(receipt, indent=2, sort_keys=True)+'\n')
    (a.output/'SHA256SUMS').write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.name+'\n' for f in (package,a.output/'homebrew.elf',a.output/'receipt.json',a.output/'sdk-hello.elf',a.output/'sdk-hello.c',a.output/'sdk-hello.Makefile')))
    print(json.dumps(receipt, sort_keys=True))
if __name__ == '__main__':
    main()

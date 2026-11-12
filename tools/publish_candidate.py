#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Prepare verified publication files; caller commits them through normal Git."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import xml.etree.ElementTree as ET
import zlib
from package_vpk import verify

p = argparse.ArgumentParser()
p.add_argument('--package', type=Path, required=True)
p.add_argument('--debug', type=Path, required=True)
p.add_argument('--release', type=Path, required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
candidate = json.loads((root/'ci/candidate.json').read_text())
assert candidate['publish'] is True
assert os.environ['GITHUB_REF'] == 'refs/heads/'+candidate['branch']
receipt = json.loads((a.package/'receipt.json').read_text())
version = candidate['version']
assert receipt['version'] == version and receipt['source'] == os.environ['GITHUB_SHA']
for line in (a.package/'SHA256SUMS').read_text().splitlines():
    digest, name = line.split()
    assert Path(name).name == name
    assert hashlib.sha256((a.package/name).read_bytes()).hexdigest() == digest
package = a.package/('VITASX2-'+version+'.vpk')
assert verify(package, receipt['app_version'], a.package/'homebrew.elf') == receipt['vpk_sha256']
builds = root/'builds'
for profile, folder in [('Debug',a.debug),('Release',a.release)]:
    checks = json.loads((folder/'checks.json').read_text())
    assert checks['success'] is True and checks['compiled_guest_integration'] is True
    assert checks['configured'] == checks['executed'] and checks['executed'] >= 75
    for source,target in [('checks.json','host-checks-'+profile+'-'+version+'.json'),('ctest-results.txt','host-ctest-'+profile+'-'+version+'.txt')]:
        shutil.copyfile(folder/source, builds/target)
    cases = ET.parse(folder/'checks.xml').getroot().findall('.//testcase')
    text = '\n'.join(''.join(case.itertext()) for case in cases if case.attrib['name'] in ('compiled_homebrew','graphics_elf_file_io'))
    (builds/('host-homebrew-'+profile+'-'+version+'.txt')).write_text(text+'\n')
assert (a.debug/'homebrew.ppm').read_bytes() == (a.release/'homebrew.ppm').read_bytes()
header, dimensions, maximum, rgb = (a.debug/'homebrew.ppm').read_bytes().split(b'\n',3)
assert (header,dimensions,maximum,len(rgb)) == (b'P6',b'64 64',b'255',12288)
def chunk(kind, payload):
    return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload)&0xffffffff)
scan = b''.join(b'\0'+rgb[row*192:(row+1)*192] for row in range(64))
png = b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',64,64,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(scan,9))+chunk(b'IEND',b'')
(root/'assets'/('homebrew-'+version+'.png')).write_bytes(png)
shutil.copyfile(package, builds/package.name)
shutil.copyfile(a.package/'homebrew.elf', builds/('homebrew-'+version+'.elf'))
sums = builds/'SHA256SUMS'
new = [package.name,'homebrew-'+version+'.elf']
lines = [line for line in sums.read_text().splitlines() if not line.split() or line.split()[-1] not in new]
lines += [hashlib.sha256((builds/name).read_bytes()).hexdigest()+'  '+name for name in new]
sums.write_text('\n'.join(lines)+'\n')
report = builds/('validation-'+version+'.md')
with report.open('a') as f:
    f.write(f"\nCI publication: source `{receipt['source']}`, [run {os.environ['GITHUB_RUN_ID']}](https://github.com/{os.environ['GITHUB_REPOSITORY']}/actions/runs/{os.environ['GITHUB_RUN_ID']}). Both host profiles, compiled guest and Vita jobs passed. VPK SHA-256 `{receipt['vpk_sha256']}`, {receipt['vpk_bytes']} bytes; guest SHA-256 `{receipt['guest_sha256']}`. ZIP CRC, SFO and bundled guest equality PASS. Physical testing remains pending.\n")
print(json.dumps(receipt, sort_keys=True))

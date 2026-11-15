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
assert verify(package, receipt['app_version'], a.package/'homebrew.elf',a.package/'sdk-hello.elf') == receipt['vpk_sha256']
builds = root/'builds'
for profile, folder in [('Debug',a.debug),('Release',a.release)]:
    checks = json.loads((folder/'checks.json').read_text())
    assert checks['success'] is True and checks['compiled_guest_integration'] is True
    assert checks['configured'] == checks['executed'] and checks['executed'] >= 119
    for source,target in [('checks.json','host-checks-'+profile+'-'+version+'.json'),('ctest-results.txt','host-ctest-'+profile+'-'+version+'.txt')]:
        shutil.copyfile(folder/source, builds/target)
    cases = ET.parse(folder/'checks.xml').getroot().findall('.//testcase')
    for required in ('scratchpad_mmu', 'native_tlb', 'tlb_random'):
        selected = [case for case in cases if case.attrib['name'] == required]
        assert len(selected) == 1 and selected[0].find('failure') is None and selected[0].find('skipped') is None
    text = '\n'.join(''.join(case.itertext()) for case in cases if case.attrib['name'] in ('tlb_random','native_tlb','scratchpad_mmu','ee_mmu','compiled_homebrew','graphics_elf_file_io','sdk_present','sdk_lifecycle','sdk_exit'))
    (builds/('host-homebrew-'+profile+'-'+version+'.txt')).write_text(text+'\n')
# Require the same native guest proof from each complete CTest XML artifact.
def native_record(folder):
    cases=ET.parse(folder/'checks.xml').getroot().findall('.//testcase')
    case=[c for c in cases if c.attrib['name']=='ee_mmu']
    assert len(case)==1 and case[0].find('failure') is None
    lines=(case[0].findtext('system-out') or '').splitlines()
    rows=[json.loads(line[len('MMU_LAB_RESULT '):]) for line in lines if line.startswith('MMU_LAB_RESULT ')]
    assert len(rows)==1
    return rows[0]
native=native_record(a.release)
assert native==native_record(a.debug)=={'success':True,'profile':'native_ee_mmu_lab','instructions':113,'exceptions':4,'tlb_writes':4,'even':'12345678','odd':'2468ace0','xor':'365cfa98','context':'aa809000','last_bad_vaddr':'01200000','hle':False}
with (builds/('validation-'+version+'.md')).open('a') as f:
    f.write('\nNative EE MMU proof agrees across Debug/Release: `'+json.dumps(native,sort_keys=True)+'`. Guest TLB writes, translated fetch/data and four guest exception returns verified; no HLE in this diagnostic.\n')
assert (a.debug/'homebrew.ppm').read_bytes() == (a.release/'homebrew.ppm').read_bytes()
header, dimensions, maximum, rgb = (a.debug/'homebrew.ppm').read_bytes().split(b'\n',3)
assert (header,dimensions,maximum,len(rgb)) == (b'P6',b'64 64',b'255',12288)
def chunk(kind, payload):
    return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload)&0xffffffff)
scan = b''.join(b'\0'+rgb[row*192:(row+1)*192] for row in range(64))
png = b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',64,64,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(scan,9))+chunk(b'IEND',b'')
(root/'assets'/('homebrew-'+version+'.png')).write_bytes(png)
assert (a.debug/'sdk-display.ppm').read_bytes()==(a.release/'sdk-display.ppm').read_bytes()==(a.release/'sdk-qualification/gs-upload-frame.ppm').read_bytes()
assert (a.debug/'sdk-viewport.ppm').read_bytes()==(a.release/'sdk-viewport.ppm').read_bytes()
assert (a.debug/'sdk-session.json').read_bytes()==(a.release/'sdk-session.json').read_bytes()
sdk_report=json.loads((a.release/'sdk-session.json').read_text());assert sdk_report['success'] and sdk_report['vram_hash']=='b91cc705' and sdk_report['uploads']==94
# Publish the completed second-message view; retain the old parked evidence.
for name in ('sdk-lifecycle.json','sdk-lifecycle-display.ppm','sdk-lifecycle-viewport.ppm','sdk-lifecycle.vram.bin'):
    assert (a.debug/name).read_bytes()==(a.release/name).read_bytes()
for folder in (a.debug,a.release):
    assert (folder/'sdk-lifecycle.vram.bin').read_bytes()==(folder/'sdk-exit.json.vram.bin').read_bytes()
    assert (folder/'sdk-lifecycle.vram.bin').read_bytes()==(folder/'sdk-qualification/sdk-lifecycle.vram.bin').read_bytes()
    assert (folder/'sdk-lifecycle-display.ppm').read_bytes()==(folder/'sdk-qualification/sdk-lifecycle-display.ppm').read_bytes()
    assert (folder/'sdk-lifecycle-viewport.ppm').read_bytes()==(folder/'sdk-qualification/sdk-lifecycle-viewport.ppm').read_bytes()
lifecycle=json.loads((a.release/'sdk-lifecycle.json').read_text())
assert lifecycle['success'] and lifecycle['exit_code']==0 and lifecycle['instructions']==2614043
assert lifecycle['vram_hash']=='a0a1acbc' and lifecycle['wakes']==2 and lifecycle['tlb_writes']==48 and lifecycle['uploads']==3394
header,dimensions,maximum,rgb=(a.release/'sdk-lifecycle-viewport.ppm').read_bytes().split(b'\n',3)
assert (header,dimensions,maximum,len(rgb))==(b'P6',b'960 544',b'255',960*544*3)
scan=b''.join(b'\0'+rgb[y*960*3:(y+1)*960*3] for y in range(544))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',960,544,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(scan,9))+chunk(b'IEND',b'')
(root/'assets'/('sdk-'+version+'.png')).write_bytes(png)
for source,target in [('sdk-hello.elf','sdk-hello-'+version+'.elf'),('sdk-hello.c','sdk-source-'+version+'.c'),('sdk-hello.Makefile','sdk-Makefile-'+version)]:shutil.copyfile(a.package/source,builds/target)
shutil.copyfile(root/'third_party/ps2sdk/LICENSE',builds/('PS2SDK-LICENSE-'+version+'.txt'))
shutil.copyfile(a.release/'sdk-session.json',builds/('sdk-session-'+version+'.json'))
shutil.copyfile(a.release/'sdk-lifecycle.json',builds/('sdk-lifecycle-'+version+'.json'))
shutil.copyfile(package, builds/package.name)
shutil.copyfile(a.package/'homebrew.elf', builds/('homebrew-'+version+'.elf'))
sums = builds/'SHA256SUMS'
new = [package.name,'homebrew-'+version+'.elf','sdk-hello-'+version+'.elf']
lines = [line for line in sums.read_text().splitlines() if not line.split() or line.split()[-1] not in new]
lines += [hashlib.sha256((builds/name).read_bytes()).hexdigest()+'  '+name for name in new]
sums.write_text('\n'.join(lines)+'\n')
report = builds/('validation-'+version+'.md')
with report.open('a') as f:
    f.write(f"\nCI publication: source `{receipt['source']}`, [run {os.environ['GITHUB_RUN_ID']}](https://github.com/{os.environ['GITHUB_REPOSITORY']}/actions/runs/{os.environ['GITHUB_RUN_ID']}). Both host profiles, compiled guest and Vita jobs passed. VPK SHA-256 `{receipt['vpk_sha256']}`, {receipt['vpk_bytes']} bytes; guest SHA-256 `{receipt['guest_sha256']}`. ZIP CRC, SFO and bundled guest equality PASS. SDK image fingerprint `{receipt['sdk_image_sha256']}`, bundled SDK ELF SHA-256 `{receipt['sdk_elf_sha256']}`. Complete SDK lifecycle, independently reconstructed full VRAM and final Vita viewport agree across host profiles. Physical testing remains pending.\n")
print(json.dumps(receipt, sort_keys=True))

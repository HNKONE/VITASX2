#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Record real configure results for the pinned PCSX2 source; never claim a port build."""
import argparse
import json
import os
import pathlib
import subprocess
import sys
from verify_pcsx2_base import ROOT,verify

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--cmake',default='cmake')
p.add_argument('--output',type=pathlib.Path,required=True)
p.add_argument('--vitasdk',type=pathlib.Path)
a=p.parse_args()
try:
    integrity=verify()
except (OSError,RuntimeError,ValueError,subprocess.SubprocessError) as e:
    p.exit(1,'PCSX2 SOURCE REJECTED: '+str(e)+'\n')
out=a.output.resolve()
out.mkdir(parents=True,exist_ok=True)
source=pathlib.Path(integrity['source'])
base=['-DENABLE_QT_UI=OFF','-DENABLE_TESTS=OFF','-DUSE_OPENGL=OFF','-DUSE_VULKAN=OFF',
      '-DX11_API=OFF','-DWAYLAND_API=OFF','-DUSE_BACKTRACE=OFF','-DCMAKE_BUILD_TYPE=Release']
probes=[('native-upstream',source,base)]
if a.vitasdk:
    sdk=a.vitasdk.resolve()
    toolchain=sdk/'share/vita.toolchain.cmake'
    if not toolchain.is_file():
        p.exit(1,'VitaSDK toolchain is missing: '+str(toolchain)+'\n')
    cross=['-DCMAKE_TOOLCHAIN_FILE='+str(toolchain)]
    probes += [('vita-upstream',source,base+cross),
               ('vita-architecture',ROOT/'ports/pcsx2/probes/architecture',cross+['-DPCSX2_SOURCE_DIR='+str(source)])]
report={'source':integrity,'engine_build_complete':False,'bios_boot_tested':False,'game_boot_tested':False,
        'note':'Configure probes only. A rejected Vita target is a blocker, not a successful emulator build.','probes':[]}
for name,path,options in probes:
    command=[a.cmake,'-S',str(path),'-B',str(out/(name+'-build')),*options]
    env=os.environ.copy()
    if a.vitasdk:
        env['VITASDK']=str(a.vitasdk.resolve())
    try:
        process=subprocess.run(command,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,env=env,timeout=120)
        text=process.stdout
        code=process.returncode
    except subprocess.TimeoutExpired as e:
        text=str(e);code=124
    (out/(name+'.txt')).write_text(text)
    status='configured_only' if code==0 else 'configure_failed'
    if 'Unsupported platform.' in text:
        status='blocked_platform'
    elif 'Unsupported architecture:' in text:
        status='blocked_architecture'
    report['probes'].append({'name':name,'status':status,'returncode':code,'command':command,'log':name+'.txt'})
    print(f'{name}: {status}, exit={code}')
(out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
print('No PCSX2 executable or VPK has been built by this diagnostic command.')
# 2 is an explicit incomplete/blocked result, not a build success code.
sys.exit(2 if any(x['returncode'] for x in report['probes']) else 0)

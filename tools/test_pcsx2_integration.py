#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise backend dispatch against the real pinned upstream checkout, not a fake core."""
import argparse
import os
import pathlib
import subprocess
import tempfile
from verify_pcsx2_base import ROOT,verify

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--cmake',default='cmake')
p.add_argument('--vitasdk',type=pathlib.Path)
a=p.parse_args()
verify()
checks=0

def run(command,expected=0,needle=None,env=None):
    global checks
    result=subprocess.run(command,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=60,env=env)
    assert (result.returncode==0)==(expected==0),(command,result.returncode,result.stdout)
    if needle:
        assert needle in result.stdout,(command,needle,result.stdout)
    checks+=1
    return result.stdout

with tempfile.TemporaryDirectory(prefix='vitasx2-backend-') as tmp:
    tmp=pathlib.Path(tmp)
    native=tmp/'native'
    run([a.cmake,'-S',str(ROOT),'-B',str(native),'-DCMAKE_BUILD_TYPE=Release'],needle='Backend=PCSX2')
    cache=(native/'CMakeCache.txt').read_text()
    assert 'VITASX2_BACKEND:STRING=PCSX2' in cache
    targets=run([a.cmake,'--build',str(native),'--target','help'])
    assert 'pcsx2_backend' in targets and 'vitasx2_host' not in targets
    run([a.cmake,'--build',str(native),'--target','pcsx2_source_verify'],needle='PCSX2 SOURCE LOCK OK')
    run(['python3',str(ROOT/'tools/verify_pcsx2_base.py'),'--source',str(ROOT)],expected=1,needle='PCSX2 SOURCE REJECTED')
    run([a.cmake,'-S',str(ROOT),'-B',str(tmp/'bad-backend'),'-DVITASX2_BACKEND=other'],expected=1,needle='Unknown VITASX2_BACKEND')
    run([a.cmake,'-S',str(ROOT),'-B',str(tmp/'missing-source'),'-DVITASX2_PCSX2_SOURCE='+str(tmp/'missing')],expected=1,needle='Full PCSX2 source is missing')
    lab=tmp/'lab'
    run([a.cmake,'-S',str(ROOT),'-B',str(lab),'-DVITASX2_BACKEND=LAB'])
    targets=run([a.cmake,'--build',str(lab),'--target','help'])
    assert 'vitasx2_host' in targets and 'pcsx2_backend' not in targets
    if a.vitasdk:
        env=os.environ.copy();env['VITASDK']=str(a.vitasdk.resolve())
        run([a.cmake,'-S',str(ROOT),'-B',str(tmp/'vita'),'-DVITASX2_VITA=ON'],expected=1,
            needle='The full PCSX2 backend has no ARMv7/PS Vita host port yet.',env=env)
print(f'BACKEND DISPATCH {checks}/{checks} PASS; source/build selection checks only, not a PCSX2 runtime test')

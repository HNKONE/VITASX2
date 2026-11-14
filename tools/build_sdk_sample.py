#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build/verify the unchanged pinned PS2SDK Hello World for the Vita lab."""
import argparse,hashlib,json,os,shutil,subprocess
from pathlib import Path
from sdk_elf import image_digest
root=Path(__file__).resolve().parents[1]
spec=json.loads((root/'ci/ps2sdk-probe.json').read_text())
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
p=argparse.ArgumentParser();p.add_argument('--verify',type=Path);p.add_argument('--archive',type=Path);p.add_argument('--ps2dev',type=Path);p.add_argument('--output',type=Path);a=p.parse_args()
if a.verify:
    assert image_digest(a.verify)==spec['bundled_image_sha256'],'Wrong SDK executable'
    for name,d in spec['sources'].items():assert digest(a.verify.parent/('sdk-hello.c' if name=='helloworld.c' else 'sdk-hello.Makefile'))==d
else:
    assert a.archive and a.ps2dev and a.output
    assert digest(a.archive)==spec['archive']['sha256'],'Wrong SDK archive'
    dev=a.ps2dev.resolve();sdk=dev/'ps2sdk';out=a.output.resolve();sample=out/'sample';sample.mkdir(parents=True,exist_ok=True)
    for name,d in spec['sources'].items():
        source=sdk/spec['sample']/name;assert digest(source)==d
        shutil.copyfile(source,sample/name)
        shutil.copyfile(source,out/('sdk-hello.c' if name=='helloworld.c' else 'sdk-hello.Makefile'))
    env=dict(os.environ,PS2DEV=str(dev),PS2SDK=str(sdk));env['PATH']=str(dev/'ee/bin')+os.pathsep+env['PATH'];(out/'tmp').mkdir(exist_ok=True);env['TMPDIR']=str(out/'tmp')
    subprocess.run(['make','-C',str(sample),'clean'],check=True,env=env);subprocess.run(['make','-C',str(sample)],check=True,env=env)
    assert image_digest(sample/'helloworld.elf')==spec['bundled_image_sha256'],'SDK executable differs from qualified binary'
    shutil.copyfile(sample/'helloworld.elf',out/'sdk-hello.elf')
print(json.dumps({'sdk_image_sha256':spec['bundled_image_sha256'],'sdk_source_modified':False},sort_keys=True))

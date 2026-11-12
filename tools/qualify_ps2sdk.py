#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build an unchanged pinned SDK sample and require its observed blocker baseline.
A successful baseline check is not an emulation/compatibility success.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess

p = argparse.ArgumentParser()
p.add_argument('--archive', type=Path, required=True)
p.add_argument('--ps2dev', type=Path, required=True)
p.add_argument('--host', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
spec = json.loads((root/'ci/ps2sdk-probe.json').read_text())
digest = hashlib.sha256()
with a.archive.open('rb') as archive:
    for block in iter(lambda: archive.read(1024*1024), b''):
        digest.update(block)
assert digest.hexdigest() == spec['archive']['sha256'], 'Wrong SDK archive'
dev = a.ps2dev.resolve()
sdk = dev/'ps2sdk'
output = a.output.resolve()
sample = output/'sample'
sample.mkdir(parents=True, exist_ok=True)
source = sdk/spec['sample']
for name, digest in spec['sources'].items():
    data = (source/name).read_bytes()
    assert hashlib.sha256(data).hexdigest() == digest, 'SDK source differs from pinned release: '+name
    (sample/name).write_bytes(data)
env = dict(os.environ, PS2DEV=str(dev), PS2SDK=str(sdk))
(output/'tmp').mkdir(exist_ok=True)
env['TMPDIR'] = str(output/'tmp')
env['PATH'] = str(dev/'ee/bin')+os.pathsep+env['PATH']
# Rebuild in the output directory; installed SDK files and source remain unchanged.
subprocess.run(['make','-C',str(sample),'clean'], check=True, env=env)
subprocess.run(['make','-C',str(sample)], check=True, env=env)
elf = sample/'helloworld.elf'
report = output/'qualification.json'
result = subprocess.run([str(a.host.resolve()),'--qualify-elf',str(elf),str(report)], env=env)
observed = json.loads(report.read_text())
expected = spec['expected']
assert result.returncode == 2, 'Baseline changed: review actual emulation result'
for key in ('stop','entry','pc','instructions','opcode'):
    assert observed[key] == expected[key], (key,observed[key],expected[key])
assert observed['syscall'] == {'id': expected['syscall_id'], 'name':'SetupThread'}
assert observed['compatibility'] == 'not_established'
assert observed['execution_profile'] == 'raw' and observed['bootstrap'] is None and observed['timers'] is None
assert observed['cp0']['cause'] == '00000020' and observed['cp0']['epc'] == expected['pc']
assert observed['cp0']['events'] == 1 and observed['cp0']['dispatched'] is False
assert observed['graphics']['dma_transfers'] == observed['graphics']['pixel_writes'] == 0
assert observed['gpr'][3]['low'] == '000000000000003c'
assert len(observed['trace']) == 32 and observed['trace'][-1]['pc'] == expected['pc']
assert observed['trace'][-1]['opcode'] == expected['opcode'] and observed['trace'][-1]['counted']
# The same unmodified executable must now pass actual bootstrap services.
bootstrap_report = output/'bootstrap-qualification.json'
child = subprocess.run([str(a.host.resolve()),'--qualify-bootstrap',str(elf),str(bootstrap_report)],env=env)
bootstrap = json.loads(bootstrap_report.read_text())
expected_bootstrap = spec['expected_bootstrap']
assert child.returncode == 2, 'Review changed bootstrap execution outcome'
for key in ('stop','entry','pc','opcode','instructions','fault_address'):
    assert bootstrap[key] == expected_bootstrap[key], (key,bootstrap[key],expected_bootstrap[key])
assert bootstrap['execution_profile'] == 'root_bootstrap_hle'
assert bootstrap['compatibility'] == 'not_established'
assert bootstrap['syscall'] == {'id':expected_bootstrap['syscall_id'],'name':'SetSyscall'}
assert bootstrap['cp0'] == {'status':'00000002','cause':'00000020','epc':expected_bootstrap['pc'],'bad_vaddr':'00000000','events':1,'dispatched':False}
for key in ('handled_calls','cache_syncs','last_service','last_pc','root','heap'):
    assert bootstrap['bootstrap'][key] == expected_bootstrap[key], key
assert bootstrap['bootstrap']['argc'] == 0
assert bootstrap['gpr'][28]['low'] == '000000000012a270'
assert bootstrap['gpr'][29]['low'] == expected_bootstrap['stack_pointer']
assert bootstrap['gpr'][4]['low'] == expected_bootstrap['arg0']
assert bootstrap['gpr'][5]['low'] == expected_bootstrap['arg1']
assert bootstrap['timers'] == {'clock':'instruction_lab_1_ee_cycle','ee_cycles':expected_bootstrap['instructions'],'reads':1,'writes':0,'irq_events':0,'counters':[{'index':i,'count':0,'mode':'00000000','target':65535} for i in range(4)]}
assert bootstrap['intc'] == {'status':'00000000','mask':'00000000'}
assert any(t['pc']=='00101174' and t['opcode']=='8c421810' and t['fetched'] and t['counted'] for t in bootstrap['trace'])
assert bootstrap['graphics']['dma_transfers'] == bootstrap['graphics']['pixel_writes'] == 0
assert len(bootstrap['trace']) == 32 and bootstrap['trace'][-1]['counted']
assert bootstrap['trace'][-1]['pc'] == expected_bootstrap['pc']
objdump = dev/'ee/bin/mips64r5900el-ps2-elf-objdump'
start = int(expected['entry'],16)
disassembly = subprocess.check_output([str(objdump),'-d','--start-address='+hex(start),'--stop-address='+hex(start+128),str(elf)], text=True)
(output/'startup-disassembly.txt').write_text(disassembly.replace(str(elf),elf.name))
stop_pc = int(expected_bootstrap['pc'],16)
later_disassembly = subprocess.check_output([str(objdump),'-d','--start-address='+hex(0x101170),'--stop-address='+hex(0x1011b0),str(elf)],text=True)
later_disassembly += subprocess.check_output([str(objdump),'-d','--start-address='+hex(stop_pc-4),'--stop-address='+hex(stop_pc+12),str(elf)],text=True)
(output/'alarm-disassembly.txt').write_text(later_disassembly.replace(str(elf),elf.name))
compiler = subprocess.check_output([str(dev/'ee/bin/mips64r5900el-ps2-elf-gcc'),'--version'], text=True).splitlines()[0]
provenance = {'archive':spec['archive'],'archive_sha256_verified':True,'sources':spec['sources'],'compiler':compiler,'elf_sha256':hashlib.sha256(elf.read_bytes()).hexdigest(),'baseline_check':'expected_blocker_reproduced','emulation_status':'blocked','raw_first_missing_service':'SetupThread (60)','bootstrap_check':'expected_later_blocker_reproduced','bootstrap_first_missing_service':'SetSyscall (116) in InitAlarm','timer_profile':'instruction_lab_1_ee_cycle','bootstrap_handled_calls':3,'sdk_source_modified':False,'guest_patch_applied':False,'core_pc_or_opcode_patch_applied':False,'execution_profiles':['raw','root_bootstrap_hle']}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'baseline_check':'expected_blocker_reproduced','emulation_status':'blocked','service':'SetupThread','id':60,'pc':observed['pc'],'instructions':observed['instructions']},sort_keys=True))
print(json.dumps({'bootstrap_check':'expected_later_blocker_reproduced','emulation_status':'blocked','pc':bootstrap['pc'],'fault_address':bootstrap['fault_address'],'instructions':bootstrap['instructions'],'handled_calls':bootstrap['bootstrap']['handled_calls']},sort_keys=True))

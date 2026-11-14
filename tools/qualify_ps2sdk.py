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
import struct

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
assert observed['sif1_dma'] is None
assert observed['osd_config'] is None and observed['sif0_dma'] is None and observed['dmac_dispatch'] is None and observed['sif_registers'] is None
assert observed['syscall_dispatch'] is None and observed['intc12_dispatch'] is None and observed['intc_dispatch'] is None and observed['semaphores'] is None and observed['threads'] is None
assert observed['cp0']['cause'] == '00000020' and observed['cp0']['epc'] == expected['pc']
assert observed['cp0']['events'] == 1 and observed['cp0']['dispatched'] is False
assert observed['graphics']['dma_transfers'] == observed['graphics']['pixel_writes'] == 0
assert observed['gpr'][3]['low'] == '000000000000003c'
assert len(observed['trace']) == 32 and observed['trace'][-1]['pc'] == expected['pc']
assert observed['trace'][-1]['opcode'] == expected['opcode'] and observed['trace'][-1]['counted']
# The same unmodified executable must now pass actual bootstrap services.
bootstrap_report = output/'bootstrap-qualification.json'
child = subprocess.run([str(a.host.resolve()),'--qualify-bootstrap',str(elf),str(bootstrap_report),str(spec['expected_bootstrap']['budget'])],env=env)
bootstrap = json.loads(bootstrap_report.read_text())
expected_bootstrap = spec['expected_bootstrap']
assert child.returncode == 2, 'Review changed bootstrap execution outcome'
for key in ('stop','entry','pc','opcode','instructions','fault_address'):
    assert bootstrap[key] == expected_bootstrap[key], (key,bootstrap[key],expected_bootstrap[key])
assert bootstrap['execution_profile'] == 'root_bootstrap_hle'
assert bootstrap['compatibility'] == 'not_established'
assert bootstrap['syscall'] is None and bootstrap['stop']=='instruction_limit'
assert bootstrap['sif_registers']==expected_bootstrap['sif_registers']
assert bootstrap['sif1_dma']==expected_bootstrap['sif1_dma']
assert bootstrap['dmac_dispatch']==expected_bootstrap['dmac_dispatch']
assert bootstrap['sif0_dma']==expected_bootstrap['sif0_dma']
assert bootstrap['osd_config'] == expected_bootstrap['osd_config']
assert bootstrap['cp0'] == expected_bootstrap['cp0']
for key in ('handled_calls','cache_syncs','last_service','last_pc','root','heap'):
    assert bootstrap['bootstrap'][key] == expected_bootstrap[key], key
assert bootstrap['bootstrap']['argc'] == 0
assert bootstrap['gpr'][28]['low'] == '000000000012a270'
assert bootstrap['gpr'][29]['low'] == expected_bootstrap['stack_pointer']
assert bootstrap['gpr'][4]['low'] == expected_bootstrap['arg0']
assert bootstrap['gpr'][5]['low'] == expected_bootstrap['arg1']
assert bootstrap['timers'] == expected_bootstrap['timers']
assert bootstrap['intc'] == expected_bootstrap['intc']
assert bootstrap['graphics']['dma_transfers'] == bootstrap['graphics']['pixel_writes'] == 0
assert len(bootstrap['trace']) == 32 and bootstrap['trace'][-1]['counted']
assert bootstrap['trace'][-1]['pc'] == f"{int(expected_bootstrap['pc'],16)-4:08x}"
assert bootstrap['syscall_dispatch'] == expected_bootstrap['dispatch']
assert bootstrap['intc12_dispatch'] == expected_bootstrap['intc12_dispatch']
assert bootstrap['intc_dispatch'] == expected_bootstrap['intc_dispatch']
assert bootstrap['semaphores'] == expected_bootstrap['semaphores']
assert bootstrap['threads'] == expected_bootstrap['threads']
assert bootstrap['trace'][-1]['fetched'] and bootstrap['cp0']['events']==0
# Independently reconstruct work RAM from the original ELF's own SDK blobs.
# This observes guest kCopy output; the script never writes guest RAM or code.
elf_data = elf.read_bytes()
phoff = struct.unpack_from('<I',elf_data,28)[0]
phnum = struct.unpack_from('<H',elf_data,44)[0]
def image_bytes(address,count):
    for n in range(phnum):
        kind,offset,virtual,_,filesz,_,_,_ = struct.unpack_from('<8I',elf_data,phoff+32*n)
        if kind==1 and virtual<=address and address+count<=virtual+filesz:
            return elf_data[offset+address-virtual:offset+address-virtual+count]
    raise AssertionError('SDK symbol outside file-backed image')
assert image_bytes(int(bootstrap['semaphores']['records'][0]['option'],16),16) == b'KernelTopThread\0'
nm = subprocess.check_output([str(dev/'ee/bin/mips64r5900el-ps2-elf-nm'),'-n',str(elf)],text=True)
symbols = {parts[2]:int(parts[0],16) for line in nm.splitlines() if len(parts:=line.split())==3}
assert int(bootstrap['pc'],16) == symbols['sceSifGetReg']+8
assert struct.unpack('<2I',image_bytes(symbols['sceSifGetReg'],8)) == (0x2403007a,12)
assert struct.unpack('<2I',image_bytes(symbols['AddDmacHandler'],8)) == (0x24030012,12)
assert int(bootstrap['bootstrap']['last_pc'],16)==symbols['sceSifGetReg']+4
assert struct.unpack('<2I',image_bytes(symbols['_EnableDmac'],8)) == (0x24030016,12)
assert struct.unpack('<2I',image_bytes(symbols['sceSifSetDChain'],8)) == (0x24030078,12)
assert bootstrap['gpr'][4]['low']=='0000000000000004'
# Original polling branch re-enters SIF_REG_SMFLAG until actual IOP CMDINIT.
assert struct.unpack('<I',image_bytes(symbols['sceSifInitCmd']+0x194,4))[0]==0x1040fffc
assert any(t['pc']==f"{symbols['sceSifInitCmd']+0x194:08x}" and t['opcode']=='1040fffc' for t in bootstrap['trace'])
assert int(bootstrap['dmac_dispatch']['handlers'][0]['address'],16)==symbols['_SifCmdIntHandler']
assert int(bootstrap['dmac_dispatch']['handlers'][0]['gp'],16)==symbols['_gp']
assert bootstrap['dmac_dispatch']['handlers'][0]['channel']==5
assert int(bootstrap['dmac_dispatch']['handlers'][0]['arg'],16)==symbols['sys_cmd_handlers']
assert struct.unpack('<I',image_bytes(symbols['_init']+8,4))[0] == 0x04110001
# Decode the original LUI/ORI/LW sequence that now reads the idle SIF0 channel.
assert struct.unpack('<3I',image_bytes(symbols['sceSifInitCmd']+0x134,12)) == (0x3c021000,0x3442c000,0x8c420000)
# Stop immediately after the original BAL's delay slot, independently of the
# later SIF blocker. The real opcode, link and counted slot must be observable.
link_report = output/'link-checkpoint.json'
link_run = subprocess.run([str(a.host.resolve()),'--qualify-bootstrap',str(elf),str(link_report),'36529'],env=env)
checkpoint = json.loads(link_report.read_text())
assert link_run.returncode==2 and checkpoint['stop']=='instruction_limit'
assert checkpoint['instructions']==36529 and checkpoint['cp0']['events']==0
assert int(checkpoint['pc'],16)==symbols['_init']+16
assert int(checkpoint['gpr'][31]['low'],16)==symbols['_init']+16
assert checkpoint['trace'][-2]['opcode']=='04110001' and checkpoint['trace'][-2]['counted']
assert checkpoint['trace'][-1]['pc']==f"{symbols['_init']+12:08x}" and checkpoint['trace'][-1]['delay'] and checkpoint['trace'][-1]['counted']
for offset,target in [(0xa4,'_init'),(0xb0,'main')]:
    assert struct.unpack('<I',image_bytes(symbols['_main']+offset,4))[0] == 0x0c000000|((symbols[target]>>2)&0x3ffffff)
# Independently tie the scheduled worker to the original SDK symbols/stub.
worker = bootstrap['threads']['records'][1]
assert int(worker['entry'],16) == symbols['topThread']
assert int(worker['stack_base'],16) == symbols['stack'] and worker['stack_size']==0x400
assert int(worker['gp'],16) == symbols['_gp']
assert int(worker['argument'],16) == symbols['topArg']
assert int(worker['pc'],16) == symbols['WaitSema']+8
assert struct.unpack('<I',image_bytes(symbols['WaitSema']+4,4))[0] == 12
assert worker['state']==4 and worker['wait_semaphore']==1 and worker['runs']==worker['blocks']==1
work = bytearray(0x20000)
blobs = []
for destination,name,size_name in [(0x75000,'tlbsrc','size_tlbsrc'),(0x76000,'srcfile','size_srcfile'),(0x82000,'eenull','size_eenull')]:
    count = struct.unpack('<I',image_bytes(symbols[size_name],4))[0]
    assert count and count%4==0 and destination+count<=0x90000
    block = image_bytes(symbols[name],count)
    work[destination-0x70000:destination-0x70000+count] = block
    blobs.append({'symbol':name,'destination':f'{destination:08x}','bytes':count,'sha256':hashlib.sha256(block).hexdigest()})
work_hash = 2166136261
for byte in work:
    work_hash = ((work_hash^byte)*16777619)&0xffffffff
assert f'{work_hash:08x}' == bootstrap['syscall_dispatch']['work_hash'], 'Guest work RAM differs from original SDK blob copies'
objdump = dev/'ee/bin/mips64r5900el-ps2-elf-objdump'
start = int(expected['entry'],16)
disassembly = subprocess.check_output([str(objdump),'-d','--start-address='+hex(start),'--stop-address='+hex(start+128),str(elf)], text=True)
(output/'startup-disassembly.txt').write_text(disassembly.replace(str(elf),elf.name))
stop_pc = int(expected_bootstrap['pc'],16)
later_disassembly = subprocess.check_output([str(objdump),'-d','--start-address='+hex(0x101170),'--stop-address='+hex(0x1011b0),str(elf)],text=True)
later_disassembly += subprocess.check_output([str(objdump),'-d','--start-address='+hex(stop_pc-4),'--stop-address='+hex(stop_pc+12),str(elf)],text=True)
(output/'alarm-disassembly.txt').write_text(later_disassembly.replace(str(elf),elf.name))
compiler = subprocess.check_output([str(dev/'ee/bin/mips64r5900el-ps2-elf-gcc'),'--version'], text=True).splitlines()[0]
provenance = {'archive':spec['archive'],'archive_sha256_verified':True,'sources':spec['sources'],'compiler':compiler,'elf_sha256':hashlib.sha256(elf.read_bytes()).hexdigest(),'baseline_check':'expected_blocker_reproduced','emulation_status':'blocked','raw_first_missing_service':'SetupThread (60)','bootstrap_check':'expected_later_blocker_reproduced','bootstrap_first_blocker':expected_bootstrap['first_blocker'],'guest_copied_blobs':blobs,'guest_work_hash':f'{work_hash:08x}','timer_profile':'instruction_lab_1_ee_cycle','bootstrap_handled_calls':bootstrap['bootstrap']['handled_calls'],'sdk_source_modified':False,'guest_patch_applied':False,'core_pc_or_opcode_patch_applied':False,'execution_profiles':['raw','root_bootstrap_hle']}
# Resume the unchanged ELF only after seven original fixture instructions on
# the real IOP decoder post SMCOM/CMDINIT through their shared physical bus.
peer_report = output/'sif-peer-qualification.json'
peer_tool = a.host.resolve().with_name('vitasx2_sif_register_tests')
peer_run = subprocess.run([str(peer_tool),'--sdk-peer',str(elf),str(peer_report)],env=env,text=True,capture_output=True)
print(peer_run.stdout,end='')
assert peer_run.returncode==0, peer_run.stdout+peer_run.stderr
peer_summary = json.loads(next(line[len('SDK_SIF_PEER '):] for line in peer_run.stdout.splitlines() if line.startswith('SDK_SIF_PEER ')))
assert peer_summary['iop_instructions']==7 and peer_summary['iop_exceptions']==0
peer = json.loads(peer_report.read_text())
cache_checkpoint = json.loads(Path(str(peer_report)+'.cache.json').read_text())
for key,value in spec['expected_cache_hit'].items():
    assert cache_checkpoint[key]==value, ('cache',key,cache_checkpoint[key],value)
cache_pc=symbols['sceSifWriteBackDCache']+0x38
assert int(cache_checkpoint['pc'],16)==cache_pc+4
assert struct.unpack('<I',image_bytes(cache_pc,4))[0]==0xbd180000
assert cache_checkpoint['trace'][-1] == {'pc':f'{cache_pc:08x}','opcode':'bd180000','v1':0,'delay':False,'fetched':True,'counted':True}
assert cache_checkpoint['syscall'] is None and cache_checkpoint['cp0']['events']==0
before_submit=json.loads(Path(str(peer_report)+'.submit.json').read_text())
enqueued=json.loads(Path(str(peer_report)+'.enqueue.json').read_text())
delivered=json.loads(Path(str(peer_report)+'.delivered.json').read_text())
alias_checkpoint=json.loads(Path(str(peer_report)+'.alias.json').read_text())
rpc_delivered=json.loads(Path(str(peer_report)+'.rpc-delivered.json').read_text())
waiting=json.loads(Path(str(peer_report)+'.waiting.json').read_text())
for label,report,expected_key in [('peer',peer,'expected_sif_peer'),('before_submit',before_submit,'expected_before_submit'),('enqueued',enqueued,'expected_sif_enqueue'),('delivered',delivered,'expected_sif_delivered'),('alias',alias_checkpoint,'expected_alias_checkpoint'),('rpc_delivered',rpc_delivered,'expected_rpc_delivered'),('waiting',waiting,'expected_rpc_waiting')]:
    for key,value in spec[expected_key].items():
        assert report[key]==value, (label,key,report[key],value)
assert int(before_submit['entry'],16)==cache_pc+4
assert int(before_submit['pc'],16)==symbols['sceSifSetDma']+4
assert struct.unpack('<2I',image_bytes(symbols['sceSifSetDma'],8))==(0x24030077,12)
assert enqueued['trace'][-1] == {'pc':before_submit['pc'],'opcode':'0000000c','v1':119,'delay':False,'fetched':True,'counted':True}
assert enqueued['gpr'][2]['low']=='0000000000000001' and enqueued['bootstrap']['last_service']==119
alias_pc=symbols['sceSifInitRpc']+0xb0
assert int(alias_checkpoint['entry'],16)==symbols['sceSifSetDma']+8
assert int(alias_checkpoint['pc'],16)==alias_pc+4
assert struct.unpack('<I',image_bytes(alias_pc,4))[0]==0x8c430010
assert alias_checkpoint['trace'][-1]['pc']==f'{alias_pc:08x}' and alias_checkpoint['trace'][-1]['opcode']=='8c430010'
assert alias_checkpoint['trace'][-1]['fetched'] and alias_checkpoint['trace'][-1]['counted']
assert int(peer['entry'],16)==alias_pc+4
assert int(peer['pc'],16)==symbols['sceSifGetSreg']+8
assert peer['opcode']=='00042080' and peer['trace'][-1]['opcode']=='00042080'
assert struct.unpack('<I',image_bytes(symbols['sceSifGetSreg']+4,4))[0]==0x00042080
assert struct.unpack('<I',image_bytes(symbols['sceSifInitRpc']+0x170,4))[0]==0x1040fffd
assert any(int(t['pc'],16)==symbols['sceSifInitRpc']+0x170 and t['opcode']=='1040fffd' for t in peer['trace'])
observation=json.loads(next(line[len('SDK_RPC_WAIT '):] for line in peer_run.stdout.splitlines() if line.startswith('SDK_RPC_WAIT ')))
assert observation==spec['expected_rpc_wait_observation']
table,count=struct.unpack('<2I',image_bytes(symbols['_sif_rpc_data']+4,8))
assert int(observation['table'],16)==table|0x20000000 and observation['count']==count==32
assert int(observation['sregs'],16)==symbols['sregs'] and observation['sreg0']==observation['rpcinit']==0
assert int(peer['sif_registers']['system'][1],16)==symbols['_sif_cmd_data']
assert peer['syscall'] is None and peer['cp0']['events']==0
assert peer['graphics']['dma_transfers']==peer['graphics']['pixel_writes']==0
receipt=json.loads(next(line[len('SDK_SIF1_RECEIPT '):] for line in peer_run.stdout.splitlines() if line.startswith('SDK_SIF1_RECEIPT ')))
assert receipt==spec['expected_sif_receipt']
# Logical SIFCMD header:20-byte INIT_CMD, no extra data/destination, opt0.
# All32 wire bytes (including padding) were loaded by decoded IOP instructions.
assert receipt['words'][:4]==['00000014','00000000','80000002','00000000']
assert int(receipt['words'][4],16)==symbols['pktbuf']|0x20000000
wire_hash=2166136261
for byte in struct.pack('<8I',*(int(word,16) for word in receipt['words'])):
    wire_hash=((wire_hash^byte)*16777619)&0xffffffff
assert enqueued['sif1_dma']['batches'][0]['hash']==f'{wire_hash:08x}'
assert enqueued['sif1_dma']['queued']==1 and peer['sif1_dma']['queued']==2
assert peer['sif1_dma']['completions']==0 and delivered['sif1_dma']['completions']==1
assert delivered['sif1_dma']['queued']==1 and delivered['sif1_dma']['delivered_bytes']==32
assert all(peer[k]==delivered[k] for k in peer if k!='sif1_dma'), 'Explicit receive must not advance EE or invent IRQ/graphics work'
rpc_receipt=json.loads(next(line[len('SDK_SIF1_RPC_RECEIPT '):] for line in peer_run.stdout.splitlines() if line.startswith('SDK_SIF1_RPC_RECEIPT ')))
assert rpc_receipt==spec['expected_rpc_request_receipt']
assert rpc_receipt['words']==['00000010','00000000','80000002','00000001']
wire_hash=2166136261
for byte in struct.pack('<4I',*(int(word,16) for word in rpc_receipt['words'])):
    wire_hash=((wire_hash^byte)*16777619)&0xffffffff
assert peer['sif1_dma']['batches'][1]['hash']==f'{wire_hash:08x}'
assert struct.unpack('<I',image_bytes(symbols['sceSifInitRpc']+0x144,4))[0]==0x24030001
assert struct.unpack('<I',image_bytes(symbols['sceSifInitRpc']+0x164,4))[0]==0xac433f4c
assert rpc_delivered['sif1_dma']['queued']==0 and rpc_delivered['sif1_dma']['completions']==2 and rpc_delivered['sif1_dma']['delivered_bytes']==48
assert all(peer[k]==rpc_delivered[k] for k in peer if k!='sif1_dma')
assert waiting['stop']=='instruction_limit' and waiting['cp0']['events']==0 and waiting['fault_address']=='00000000'
assert waiting['sif_registers']==peer['sif_registers'] and waiting['sif_registers']['system'][2]=='00000000'
assert waiting['bootstrap']==peer['bootstrap'] and waiting['graphics']==peer['graphics']
assert waiting['sif1_dma']==rpc_delivered['sif1_dma'], 'Delivery alone cannot synthesize RPC completion'
# An independently selected kernel-entry profile installs initial IE/EIE/EDI,
# IM2/IM3 and DMAE before the first guest instruction. Never patch EE state to
# escape a wait. Original decoded IOP code constructs the reply from real SIF1
# requests; the real SDK SIF0 interrupt handler performs the sreg store.
entry_report=output/'kernel-entry-qualification.json'
child=subprocess.run([str(a.host.resolve()),'--qualify-kernel',str(elf),str(entry_report),'0'],env=env)
entry=json.loads(entry_report.read_text())
assert child.returncode==2 and entry['execution_profile']=='kernel_entry_hle'
assert entry['instructions']==entry['attempts']==0 and entry['trace']==[]
assert entry['cp0']['status']=='00030c01' and entry['cp0']['events']==0
assert entry['sif0_dma']['dmac_control']=='00000001' and entry['sif0_dma']['dmac_status']=='00000000'
assert not entry['bootstrap']['root']['active'] and entry['bootstrap']['handled_calls']==0
rpc_report=output/'rpc-reply-qualification.json'
rpc_tool=a.host.resolve().with_name('vitasx2_sif_rpc_tests')
rpc_run=subprocess.run([str(rpc_tool),'--sdk-rpc',str(elf),str(rpc_report)],env=env,text=True,capture_output=True)
print(rpc_run.stdout,end='')
assert rpc_run.returncode==0, rpc_run.stdout+rpc_run.stderr
def rpc_line(prefix):
    return json.loads(next(line[len(prefix):] for line in rpc_run.stdout.splitlines() if line.startswith(prefix)))
reply=rpc_line('SDK_RPC_REPLY ');flag=rpc_line('SDK_RPC_FLAG ');rpc_result=rpc_line('SDK_RPC_RESULT ')
rpc=json.loads(rpc_report.read_text())
stages={name:json.loads(Path(str(rpc_report)+'.'+name+'.json').read_text()) for name in ('waiting','delivered','interrupt','flag','ready')}
rpc_expected=spec['expected_rpc_reply']
for key in ('stop','pc','opcode','fault_address','instructions','attempts'):
    assert rpc[key]==rpc_expected[key], ('rpc_reply',key,rpc[key],rpc_expected[key])
assert reply['iop_instructions']==rpc_expected['iop_instructions'] and reply['iop_exceptions']==0
assert reply['learned_buffer']==f"{symbols['pktbuf']:08x}" and reply['sregs']==f"{symbols['sregs']:08x}"
assert [int(w,16) for w in reply['wire_words']]==[0x70000002,symbols['pktbuf'],0,0,24,0,0x80000001,0,0,1,0,0]
assert flag=={'pc':rpc_expected['flag_pc'],'opcode':rpc_expected['flag_opcode'],'before':0,'after':1,'rpcinit':0,'in_callback':True}
flag_pc=int(flag['pc'],16)
assert flag_pc==symbols['set_sreg']+0x18
assert struct.unpack('<I',image_bytes(flag_pc,4))[0]==int(flag['opcode'],16)
assert int(rpc['pc'],16)==symbols['init_scr']+0x34
assert rpc['trace'][-1]['pc']==f"{symbols['init_scr']+0x30:08x}" and rpc['trace'][-1]['counted']
assert struct.unpack('<I',image_bytes(symbols['init_scr']+0x30,4))[0]==int(rpc['opcode'],16)
assert rpc['dmac_initialization']=={'profile':'zero_reset_lab','writes':1}
# Actual counted main->init_scr call and its delay slot, read from the original ELF.
main_call=next(t for t in rpc['trace'] if int(t['pc'],16)==symbols['main']+0x10)
assert main_call['counted'] and main_call['opcode']==f"{0x0c000000|(symbols['init_scr']>>2):08x}"
assert struct.unpack('<I',image_bytes(symbols['main']+0x10,4))[0]==int(main_call['opcode'],16)
assert rpc_result=={'stop':rpc['stop'],'pc':rpc['pc'],'instructions':rpc['instructions'],'sreg0':1,'rpcinit':1,'irqs':1,'returns':1}
for state in [rpc,*stages.values()]:
    assert state['execution_profile']=='kernel_entry_hle' and state['compatibility']=='not_established'
    assert state['cp0']['events']==0 and state['graphics']['pixel_writes']==state['graphics']['dma_transfers']==0
wait=stages['waiting'];delivered_reply=stages['delivered'];interrupt=stages['interrupt'];flag_state=stages['flag'];ready=stages['ready']
assert wait['pc']==rpc_expected['waiting_pc'] and wait['instructions']==rpc_expected['waiting_instructions']
assert wait['sif1_dma']['queued']==2 and wait['dmac_dispatch']['irqs']==0
assert wait['cp0']['status']=='00030c11' and wait['sif0_dma']['armed']
assert delivered_reply['sif1_dma']['queued']==0 and delivered_reply['sif1_dma']['delivered_bytes']==48
assert delivered_reply['sif0_dma']['dmac_status']=='00200020' and not delivered_reply['sif0_dma']['armed']
assert delivered_reply['gpr']==wait['gpr'] and delivered_reply['cp0']==wait['cp0']
assert delivered_reply['instructions']==wait['instructions'] and delivered_reply['pc']==wait['pc']
assert int(interrupt['pc'],16)==symbols['_SifCmdIntHandler'] and interrupt['instructions']==wait['instructions']
assert interrupt['attempts']==1 and not interrupt['trace'][-1]['counted']
assert interrupt['dmac_dispatch']['active'] and interrupt['dmac_dispatch']['channel']=='00000005'
assert flag_state['instructions']==rpc_expected['flag_instructions'] and flag_state['dmac_dispatch']['active']
assert flag_state['trace']==[{'pc':flag['pc'],'opcode':flag['opcode'],'v1':0,'delay':True,'fetched':True,'counted':True}]
assert ready['instructions']==rpc_expected['ready_instructions'] and ready['pc']==wait['pc']
assert ready['gpr']==wait['gpr'] and ready['cp0']==wait['cp0']
assert ready['dmac_dispatch']['irqs']==ready['dmac_dispatch']['irq_returns']==1 and not ready['dmac_dispatch']['active']
assert ready['sif0_dma']['armed'] and ready['sif0_dma']['starts']==2
assert ready['sif0_dma']['packets']==ready['sif0_dma']['tags']==1 and ready['sif0_dma']['qwords']==2
assert all(stages[n]['sif_registers']['system'][2]=='00000000' for n in stages)
assert rpc['sif_registers']['system'][2]=='00000001' and rpc['sif1_dma']==ready['sif1_dma']
rpc_disassembly=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols['main']),'--stop-address='+hex(symbols['main']+0x40),str(elf)],text=True)
rpc_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols['init_scr']),'--stop-address='+hex(symbols['init_scr']+0x50),str(elf)],text=True)
(output/'rpc-main-disassembly.txt').write_text(rpc_disassembly)
# The original DMA reset must complete before the unchanged ROM-name query.
reset=json.loads(Path(str(rpc_report)+'.reset.json').read_text())
rom_query=json.loads(Path(str(rpc_report)+'.rom-query.json').read_text())
fio_wait=json.loads(Path(str(rpc_report)+'.fio-wait.json').read_text())
for key in ('stop','pc','instructions','attempts','opcode'):
    assert reset[key]==spec['expected_dmac_reset'][key], ('reset',key,reset[key])
assert reset['dmac_initialization']=={'profile':'zero_reset_lab','writes':5}
assert reset['sif0_dma']==rpc['sif0_dma'] and reset['dmac_dispatch']==rpc['dmac_dispatch']
assert reset['sif1_dma']==rpc['sif1_dma'] and reset['sif_registers']==rpc['sif_registers']
assert reset['cp0']==rpc['cp0'] and reset['graphics']==rpc['graphics']
assert len(reset['trace'])==17
for n,t in enumerate(reset['trace']):
    pc=symbols['init_scr']+0x34+4*n
    assert t['pc']==f'{pc:08x}' and t['counted'] and t['fetched'] and not t['delay']
    assert t['opcode']==f"{struct.unpack('<I',image_bytes(pc,4))[0]:08x}"
assert int(rom_query['pc'],16)==symbols['GetRomName'] and rom_query['instructions']==60261
assert rom_query['attempts']==2 and rom_query['dmac_initialization']==reset['dmac_initialization']
assert rom_query['trace'][0]['opcode']==f"{0x0c000000|(symbols['GetRomName']>>2):08x}"
assert all(t['counted'] for t in rom_query['trace']) and rom_query['trace'][1]['delay']
fio_expected=spec['expected_fio_wait']
for key in ('stop','pc','instructions','attempts','opcode','fault_address'):
    assert fio_wait[key]==fio_expected[key], ('fio_wait',key,fio_wait[key],fio_expected[key])
assert int(fio_wait['pc'],16)==symbols['WaitSema']+8
assert fio_wait['trace'][-1]['pc']==f"{symbols['WaitSema']+4:08x}" and fio_wait['trace'][-1]['v1']==68
bind=rpc_line('SDK_FIO_BIND ')
expected_bind=[64,0,0x80000009,0,5,int(bind['source'],16),2,symbols['_fio_cd'],int(fio_expected['server'],16)]+[0]*7
assert [int(w,16) for w in bind['words']]==expected_bind
assert bind['reset_writes']==5 and bind['instructions']==fio_wait['instructions'] and bind['wait_semaphore']==fio_expected['wait_semaphore']
queued=fio_wait['sif1_dma']
assert queued['queued']==1 and queued['submissions']==3 and queued['completions']==2
assert queued['submitted_bytes']==112 and queued['delivered_bytes']==48
assert queued['batches']==[{'id':3,'logical_bytes':64,'payload_bytes':64,'hash':fio_expected['packet_hash'],'transfers':[{'source':bind['source'],'destination':'00018000','size':64,'bytes':64,'attributes':'00000044'}]}]
bind_hash=2166136261
for byte in struct.pack('<16I',*expected_bind):bind_hash=((bind_hash^byte)*16777619)&0xffffffff
assert f'{bind_hash:08x}'==queued['batches'][0]['hash']
assert fio_wait['threads']['current']==0 and fio_wait['threads']['blocked_stops']==1
root_thread=next(t for t in fio_wait['threads']['records'] if t['id']==1)
assert root_thread['state']==4 and root_thread['wait_semaphore']==fio_expected['wait_semaphore']
assert fio_wait['semaphores']['records'][-1]=={'id':19,'count':0,'maximum':1,'initial':0,'option':'00000000'}
assert fio_wait['bootstrap']['last_service']==68 and fio_wait['dmac_initialization']==reset['dmac_initialization']
for state in (reset,rom_query,fio_wait):
    assert state['execution_profile']=='kernel_entry_hle' and state['compatibility']=='not_established'
    assert state['cp0']['events']==0 and state['fault_address']=='00000000'
    assert state['sif0_dma']==rpc['sif0_dma'] and state['dmac_dispatch']==rpc['dmac_dispatch']
    assert state['graphics']==rpc['graphics'] and state['sif_registers']['system'][2]=='00000001'
fio_disassembly=''
for name in ('GetRomName','fioInit','sceSifBindRpc','WaitSema'):
    fio_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+0x90),str(elf)],text=True)
(output/'fileio-bind-disassembly.txt').write_text(fio_disassembly)
provenance['dmac_initialization']={'profile':'zero_reset_lab','reset_checkpoint':spec['expected_dmac_reset'],'rom_query_pc':rom_query['pc'],'fio_wait':fio_expected,'bind_request':bind,'graphics_output':False,'native_iop_file_service':False,'host_ee_patch':False}
# Exercise an actual absent-server END while every EE thread is waiting.
# The existing IOP fixture is extended before its first instruction, and all
# unchanged EE prefixes must remain byte-identical to the ordinary scenario.
absent_report=output/'absent-bind-qualification.json'
absent_run=subprocess.run([str(rpc_tool),'--sdk-absent-bind',str(elf),str(absent_report)],env=env,text=True,capture_output=True)
print(absent_run.stdout,end='')
assert absent_run.returncode==0, absent_run.stdout+absent_run.stderr
for suffix in ('','.waiting.json','.delivered.json','.interrupt.json','.flag.json','.ready.json','.reset.json','.rom-query.json','.fio-wait.json'):
    assert Path(str(absent_report)+suffix).read_bytes()==Path(str(rpc_report)+suffix).read_bytes(), ('absent_prefix',suffix)
def absent_line(prefix):
    return json.loads(next(line[len(prefix):] for line in absent_run.stdout.splitlines() if line.startswith(prefix)))
end=absent_line('SDK_BIND_END ');wake_event=absent_line('SDK_BIND_WAKE ');retry_event=absent_line('SDK_BIND_RETRY ')
idle_names=('bind-delivered','idle-irq','bind-wake','bind-return','bind-delay','bind-delay-end','bind-retry')
idle={name:json.loads(Path(str(absent_report)+'.'+name+'.json').read_text()) for name in idle_names}
delivered_end=idle['bind-delivered'];idle_irq=idle['idle-irq'];wake_state=idle['bind-wake'];returned=idle['bind-return'];delay=idle['bind-delay'];delay_end=idle['bind-delay-end'];retry=idle['bind-retry']
expected_absent=spec['expected_absent_bind']
assert end['iop_instructions']==expected_absent['iop_instructions'] and end['iop_exceptions']==0
assert int(end['client'],16)==symbols['_fio_cd'] and end['packet']==bind['source']
assert [int(w,16) for w in end['words']]==[0x70000004,symbols['pktbuf'],0,0,64,0,0x80000008,0,0,int(end['packet'],16),0,symbols['_fio_cd'],0x80000009,0,0,0,0,0,0,0]
assert delivered_end['stop']=='no_runnable_thread' and delivered_end['instructions']==fio_wait['instructions']
assert delivered_end['pc']==fio_wait['pc'] and delivered_end['gpr']==fio_wait['gpr'] and delivered_end['cp0']==fio_wait['cp0']
assert delivered_end['threads']==fio_wait['threads'] and delivered_end['timers']==fio_wait['timers']
assert delivered_end['sif1_dma']['queued']==0 and delivered_end['sif1_dma']['completions']==3
assert delivered_end['sif1_dma']['delivered_bytes']==112
assert delivered_end['sif0_dma']['packets']==2 and delivered_end['sif0_dma']['qwords']==6
assert delivered_end['sif0_dma']['dmac_status']=='00200020' and not delivered_end['sif0_dma']['armed']
assert idle_irq['instructions']==60519 and idle_irq['attempts']==1 and idle_irq['threads']['current']==0
assert int(idle_irq['pc'],16)==symbols['_SifCmdIntHandler']
assert idle_irq['trace']==[{'pc':fio_wait['pc'],'opcode':'03e00008','v1':68,'delay':False,'fetched':True,'counted':False}]
assert idle_irq['dmac_dispatch']['active'] and idle_irq['dmac_dispatch']['irqs']==2
assert idle_irq['threads']['records'][0]['state']==4 and idle_irq['threads']['records'][0]['wait_semaphore']==19
assert wake_event=={'pc':f"{symbols['iSignalSema']+4:08x}",'opcode':'0000000c','service':(-67)&0xffffffff,'instructions':expected_absent['wake_instructions'],'current_thread':0,'root_state':2}
assert wake_state['instructions']==expected_absent['wake_instructions'] and wake_state['dmac_dispatch']['active']
assert wake_state['threads']['current']==0 and wake_state['threads']['wakes']==1
assert wake_state['threads']['records'][0]['state']==2 and wake_state['threads']['records'][0]['wait_semaphore']==0
assert wake_state['trace'][0]['pc']==wake_event['pc'] and wake_state['trace'][0]['v1']==wake_event['service']
assert struct.unpack('<2I',image_bytes(symbols['iSignalSema'],8))==(0x2403ffbd,12)
assert returned['instructions']==expected_absent['return_instructions'] and returned['gpr']==fio_wait['gpr'] and returned['cp0']==fio_wait['cp0']
assert returned['pc']==fio_wait['pc'] and returned['threads']['current']==1 and returned['threads']['wakes']==1
assert returned['threads']['records'][0]['state']==1 and returned['threads']['records'][0]['runs']==3
assert returned['dmac_dispatch']['irqs']==returned['dmac_dispatch']['irq_returns']==2 and not returned['dmac_dispatch']['active']
assert returned['sif0_dma']['armed'] and returned['sif0_dma']['starts']==3
assert returned['sif1_dma']['queued']==0
loop_pc=symbols['fioInit']+0xa8
assert int(delay['pc'],16)==loop_pc and delay['instructions']==expected_absent['delay_instructions']
assert delay['gpr'][2]['low']=='0000000000100001'
assert struct.unpack('<8I',image_bytes(loop_pc,32))==(0,0,0,0,0,0x2442ffff,0x1440fff9,0)
assert delay_end['attempts']==expected_absent['delay_attempts']==8*0x100001
assert delay_end['instructions']==expected_absent['delay_end_instructions'] and delay_end['instructions']-delay['instructions']==delay_end['attempts']
assert delay_end['timers']['ee_cycles']-delay['timers']['ee_cycles']==delay_end['attempts']
assert int(delay_end['pc'],16)==loop_pc+32 and delay_end['gpr'][2]['low']=='0000000000000000'
assert delay_end['trace'][-1]['pc']==f'{loop_pc+28:08x}' and delay_end['trace'][-1]['delay']
assert all(t['counted'] for t in delay_end['trace']) and delay_end['sif1_dma']==delay['sif1_dma']
assert retry['stop']=='no_runnable_thread' and retry['pc']==fio_wait['pc']
assert retry['instructions']==expected_absent['retry_instructions'] and retry['attempts']==expected_absent['retry_attempts']
assert retry_event['instructions']==retry['instructions'] and retry_event['wakes']==1 and retry_event['wait_semaphore']==20 and retry_event['client_server']==0
expected_retry=expected_bind.copy();expected_retry[6]=3
assert [int(w,16) for w in retry_event['words']]==expected_retry
retry_dma=retry['sif1_dma']
assert retry_dma['queued']==1 and retry_dma['submissions']==4 and retry_dma['completions']==3 and retry_dma['delivered_bytes']==112 and retry_dma['submitted_bytes']==176
assert retry_dma['batches']==[{'id':4,'logical_bytes':64,'payload_bytes':64,'hash':expected_absent['retry_hash'],'transfers':queued['batches'][0]['transfers']}]
retry_hash=2166136261
for byte in struct.pack('<16I',*expected_retry):retry_hash=((retry_hash^byte)*16777619)&0xffffffff
assert f'{retry_hash:08x}'==expected_absent['retry_hash']
assert retry['threads']['current']==0 and retry['threads']['wakes']==1 and retry['threads']['blocked_stops']==2
assert retry['threads']['records'][0]['state']==4 and retry['threads']['records'][0]['wait_semaphore']==20 and retry['threads']['records'][0]['blocks']==2
assert not any(s['id']==19 for s in retry['semaphores']['records']) and retry['semaphores']['records'][-1]['id']==20
for state in idle.values():
    assert state['execution_profile']=='kernel_entry_hle' and state['compatibility']=='not_established'
    assert state['cp0']['events']==0 and state['fault_address']=='00000000'
    assert state['graphics']==fio_wait['graphics'] and state['sif_registers']['system'][2]=='00000001'
idle_disassembly=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols['iSignalSema']),'--stop-address='+hex(symbols['iSignalSema']+16),str(elf)],text=True)
idle_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(loop_pc-16),'--stop-address='+hex(loop_pc+40),str(elf)],text=True)
(output/'idle-bind-disassembly.txt').write_text(idle_disassembly)
provenance['idle_rpc_round_trip']={'response':end,'guest_wake':wake_event,'retry':retry_event,'checkpoints':expected_absent,'server_present':False,'native_iop_runtime':False,'host_ee_patch':False,'delay_loop_skipped':False,'scope':'selected HLE all-waiting DMAC callback plus original decoded IOP absent-server fixture; explicit bounded transports'}
# A separate explicit empty-rom0 endpoint completes FileIO's real calls.
# Code comes from the core's original decoded IOP program, not patched EE
# service results, a host filesystem, native IRX or synthetic ROM contents.
fileio_report=output/'fileio-qualification.json'
fileio_tool=a.host.resolve().with_name('vitasx2_fileio_tests')
fileio_run=subprocess.run([str(fileio_tool),'--sdk-fileio',str(elf),str(fileio_report)],env=env,text=True,capture_output=True)
print(fileio_run.stdout,end='')
assert fileio_run.returncode==0, fileio_run.stdout+fileio_run.stderr
def fileio_line(prefix):return json.loads(next(line[len(prefix):] for line in fileio_run.stdout.splitlines() if line.startswith(prefix)))
fio_bound=fileio_line('SDK_FILEIO_BOUND ')
fio_calls=[json.loads(line[len('SDK_FILEIO_CALL '):]) for line in fileio_run.stdout.splitlines() if line.startswith('SDK_FILEIO_CALL ')]
fio_result=fileio_line('SDK_FILEIO_RESULT ')
file_expected=spec['expected_fileio']
fio_stages={name:json.loads(Path(str(fileio_report)+'.'+name+'.json').read_text()) for name in ('bind-wait','bound-return','open-wait',*[f'{stage}-{n}' for n in range(3) for stage in ('delivered','returned','after')])}
final_fileio=json.loads(fileio_report.read_text())
assert all(fio_stages['bind-wait'][k]==fio_wait[k] for k in fio_wait if k not in ('entry','attempts'))
assert fio_bound['iop_instructions']==file_expected['bind_instructions']
expected_bound=[0x70000004,symbols['pktbuf'],0,0,64,0,0x80000008,0,0,int(bind['source'],16),0,symbols['_fio_cd'],0x80000009,int(file_expected['server'],16),int(file_expected['arguments'],16),0,0,0,0,0]
assert [int(w,16) for w in fio_bound['words']]==expected_bound
assert fio_stages['bound-return']['instructions']==file_expected['bound_return'] and fio_stages['bound-return']['threads']['current']==1
assert fio_stages['bound-return']['gpr']==fio_wait['gpr'] and fio_stages['bound-return']['cp0']==fio_wait['cp0']
assert fio_stages['open-wait']['instructions']==file_expected['waiting'][0]
assert len(fio_calls)==3
for n,call in enumerate(fio_calls):
    waiting=fio_stages['open-wait'] if n==0 else fio_stages[f'after-{n-1}']
    delivered_file=fio_stages[f'delivered-{n}'];returned_file=fio_stages[f'returned-{n}'];after_file=fio_stages[f'after-{n}']
    assert call['operation']==file_expected['operations'][n] and call['id']==file_expected['ids'][n]
    assert call['result']==file_expected['results'][n] and call['qwords']==file_expected['qwords'][n]
    assert call['iop_instructions']==file_expected['iop_instructions'][n]
    packet=[int(w,16) for w in call['packet']];arguments=[int(w,16) for w in call['arguments']]
    result_dest=symbols['_fio_recv_data'] if n<2 else int(file_expected['argument_sources'][n],16)
    expected_packet=[(file_expected['sizes'][n]<<8)|64,int(file_expected['arguments'],16),0x8000000a,0,5,int(bind['source'],16),n+3,symbols['_fio_cd'],call['operation'],file_expected['sizes'][n],result_dest,4,1,int(file_expected['server'],16),0,0]
    assert packet==expected_packet
    assert waiting['instructions']==file_expected['waiting'][n] and waiting['stop']=='no_runnable_thread'
    batch=waiting['sif1_dma']['batches'][0]
    assert batch['id']==call['id'] and batch['hash']==file_expected['hashes'][n]
    assert batch['transfers']==[{'source':file_expected['argument_sources'][n],'destination':file_expected['arguments'],'size':file_expected['sizes'][n],'bytes':(file_expected['sizes'][n]+15)&~15,'attributes':'00000000'},{'source':bind['source'],'destination':'00018000','size':64,'bytes':64,'attributes':'00000044'}]
    if n==0:
        arg_bytes=struct.pack('<68I',*arguments)
        assert arguments[0]==1 and arg_bytes[4:260].split(b'\0',1)[0]==b'rom0:ROMVER'
    elif n==1:assert arguments==[0xfffffffe,0x01ffed00,14,symbols['_fio_intr_data']]
    else:assert arguments==[0xfffffffe]
    reply_words=[int(w,16) for w in call['reply']]
    result_bits=call['result']&0xffffffff
    common=[0x10000001,result_dest,0,0,result_bits,0,0,0,0x70000004,symbols['pktbuf'],0,0,0x440,result_dest,0x80000008,0,0,int(bind['source'],16),0,symbols['_fio_cd'],0x8000000a,0,0,0,0,0,0,0]
    expected_response=common if n!=1 else [0x10000003,symbols['_fio_intr_data'],0,0,0,0,arguments[1],0]+[0]*8+common
    assert reply_words==expected_response and len(reply_words)==call['qwords']*4
    assert delivered_file['instructions']==waiting['instructions'] and delivered_file['stop']=='no_runnable_thread'
    assert delivered_file['gpr']==waiting['gpr'] and delivered_file['cp0']==waiting['cp0'] and delivered_file['timers']==waiting['timers']
    assert delivered_file['threads']==waiting['threads'] and delivered_file['sif1_dma']['queued']==0
    assert delivered_file['sif0_dma']['dmac_status']=='00200020' and not delivered_file['sif0_dma']['armed']
    assert returned_file['instructions']==file_expected['returned'][n] and returned_file['threads']['current']==1
    assert returned_file['gpr']==waiting['gpr'] and returned_file['cp0']==waiting['cp0']
    assert returned_file['threads']['wakes']==n+2 and returned_file['dmac_dispatch']['irq_returns']==n+3
    semaphores={s['id']:s for s in returned_file['semaphores']['records']}
    assert semaphores[20]['count']==1 and semaphores[21]['count']==0
    assert returned_file['sif0_dma']['armed'] and returned_file['sif0_dma']['packets']==n+3
    assert after_file['instructions']==file_expected['after'][n]
    if n<2:assert after_file['threads']['records'][0]['wait_semaphore']==23+n
for key in ('stop','pc','opcode','fault_address','instructions'):assert final_fileio[key]==file_expected[key], ('fileio',key,final_fileio[key])
assert final_fileio==fio_stages['after-2']
assert fio_result=={'stop':file_expected['stop'],'pc':file_expected['pc'],'instructions':file_expected['instructions'],'fault_address':file_expected['fault_address'],'irqs':5,'returns':5,'wakes':4}
assert final_fileio['sif1_dma']['queued']==0 and final_fileio['sif1_dma']['submissions']==final_fileio['sif1_dma']['completions']==6
assert final_fileio['sif1_dma']['submitted_bytes']==final_fileio['sif1_dma']['delivered_bytes']==608
assert final_fileio['sif0_dma']['packets']==5 and final_fileio['sif0_dma']['tags']==9 and final_fileio['sif0_dma']['qwords']==24
assert final_fileio['threads']['current']==1 and final_fileio['threads']['wakes']==4
assert final_fileio['trace'][-1]=={'pc':file_expected['pc'],'opcode':file_expected['opcode'],'v1':0xffffffff,'delay':True,'fetched':True,'counted':True}
assert int(file_expected['pc'],16)==symbols['init_scr']+0xa8
assert int(final_fileio['trace'][-2]['pc'],16)==int(file_expected['pc'],16)-4
assert final_fileio['trace'][-2]['opcode']==f"{0x0c000000|(symbols['GsPutIMR']>>2):08x}"
assert struct.unpack('<I',image_bytes(int(file_expected['pc'],16),4))[0]==int(file_expected['opcode'],16)
for state in fio_stages.values():
    assert state['execution_profile']=='kernel_entry_hle' and state['compatibility']=='not_established'
    assert state['cp0']['events']==0 and state['graphics']==fio_wait['graphics']
    assert state['sif_registers']['system'][2]=='00000001'
fileio_disassembly=''
for name,size in [('fioOpen',0x130),('fioRead',0x110),('fioClose',0xe0),('GetRomNameWithIODriver',0x90),('init_scr',0xc0)]:
    fileio_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+size),str(elf)],text=True)
(output/'fileio-rom-disassembly.txt').write_text(fileio_disassembly)
provenance['empty_rom_fileio']={'profile':'original_decoded_empty_rom0_peer','bound':fio_bound,'calls':fio_calls,'result':fio_result,'checkpoints':file_expected,'file_data_provided':False,'host_filesystem_access':False,'host_ee_patch':False,'native_iop_os':False,'read_error_behavior':'pinned small invalid-descriptor READ returns zero bytes and zero-sized metadata'}
provenance['execution_profiles'].append('kernel_entry_hle')
provenance['rpc_reply']={'reply':reply,'guest_flag_store':flag,'result':rpc_result,'former_blocker_checkpoint':rpc_expected,'scope':'explicit kernel-entry HLE and original decoded IOP protocol fixture; bounded SIF1/SIF0 seams, no native IOP OS or DMA9/10 scheduler','entry_status':'00030c01','entry_dmae':1,'midrun_host_ee_patch':False,'main_reached':True,'graphics_output':False}
provenance['sif_registers'] = bootstrap['sif_registers']
provenance['sif_dma_submission']={'before':spec['expected_before_submit'],'enqueued':spec['expected_sif_enqueue'],'receipt':receipt,'delivered':spec['expected_sif_delivered'],'scope':'bounded explicit consumer, no native DMA6/DMA10/FIFO scheduler or IOP runtime'}
provenance['sdk_uncached_ram']={'alias_checkpoint':spec['expected_alias_checkpoint'],'observation':observation,'rpc_request_receipt':rpc_receipt,'rpc_delivered':spec['expected_rpc_delivered'],'still_waiting':spec['expected_rpc_waiting'],'profile':'flat32MiB_20000000_30000000_no_TLB_cache_timing'}
provenance['coherent_cache_hit'] = {'checkpoint':spec['expected_cache_hit'],'last_instruction':cache_checkpoint['trace'][-1],'profile':'coherent_memory_no_cache_lines'}
provenance['decoded_iop_register_peer'] = {'summary':peer_summary,'ee_state':spec['expected_sif_peer'],'scope':'original register fixture, no IOP runtime or DMA producer'}
provenance['dmac_dispatch'] = bootstrap['dmac_dispatch']
provenance['sif0_dma'] = bootstrap['sif0_dma']
provenance['bal_checkpoint'] = {'instructions':checkpoint['instructions'],'pc':checkpoint['pc'],'ra':checkpoint['gpr'][31]['low'],'branch':checkpoint['trace'][-2],'delay_slot':checkpoint['trace'][-1]}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'baseline_check':'expected_blocker_reproduced','emulation_status':'blocked','service':'SetupThread','id':60,'pc':observed['pc'],'instructions':observed['instructions']},sort_keys=True))
print(json.dumps({'bootstrap_check':'expected_later_blocker_reproduced','emulation_status':'blocked','pc':bootstrap['pc'],'fault_address':bootstrap['fault_address'],'instructions':bootstrap['instructions'],'handled_calls':bootstrap['bootstrap']['handled_calls']},sort_keys=True))

# Select CSR/IMR before guest execution. Keep the original FileIO stop above.
gs_report=output/'gs-control-qualification.json'
gs_run=subprocess.run([str(fileio_tool),'--sdk-gs-control',str(elf),str(gs_report)],env=env,text=True,capture_output=True)
print(gs_run.stdout,end='')
assert gs_run.returncode==0, gs_run.stdout+gs_run.stderr
gs_observed=json.loads(gs_report.read_text())
for key,value in spec['expected_gs_control'].items():
    assert gs_observed[key]==value, ('gs_control',key,gs_observed[key])
assert gs_observed['entry']==final_fileio['entry'] and gs_observed['execution_profile']=='kernel_entry_hle'
assert gs_observed['compatibility']=='not_established'
for name,previous in fio_stages.items():
    current=json.loads(Path(str(gs_report)+'.'+name+'.json').read_text())
    bank=current.pop('gs_control')
    if name!='after-2':
        assert current==previous, ('gs_pre_reset',name)
        assert bank==dict(spec['expected_gs_control']['gs_control'],writes=0,soft_resets=0)
assert gs_observed==json.loads(Path(str(gs_report)+'.after-2.json').read_text())
assert gs_observed['trace'][:-2]==final_fileio['trace'][2:]
assert gs_observed['trace'][-2:]==[
    {'pc':f"{symbols['GsPutIMR']:08x}",'opcode':'24030071','v1':0xffffffff,'delay':False,'fetched':True,'counted':True},
    {'pc':f"{symbols['GsPutIMR']+4:08x}",'opcode':'0000000c','v1':113,'delay':False,'fetched':True,'counted':True}]
assert struct.unpack('<2I',image_bytes(symbols['GsPutIMR'],8))==(0x24030071,12)
assert gs_observed['gpr'][3]['low']=='0000000000000071'
assert gs_observed['gpr'][4]['low']=='000000000000ff00'
assert gs_observed['gpr'][31]['low']==f"{symbols['init_scr']+0xac:016x}"
for n in range(32):
    if n!=3:assert gs_observed['gpr'][n]==final_fileio['gpr'][n], ('gs_gpr',n)
assert gs_observed['cp0']==dict(final_fileio['cp0'],status='00030c13',cause='00000020',epc=gs_observed['pc'],events=1)
assert gs_observed['timers']==dict(final_fileio['timers'],ee_cycles=final_fileio['timers']['ee_cycles']+2)
expected_threads=json.loads(json.dumps(final_fileio['threads']))
expected_threads['records'][0]['pc']=f"{symbols['GsPutIMR']+8:08x}"
assert gs_observed['threads']==expected_threads
for key in ('graphics','semaphores','bootstrap','sif0_dma','sif1_dma','sif_registers','dmac_dispatch','syscall_dispatch','intc'):
    assert gs_observed[key]==final_fileio[key], ('gs_preserved',key)
gs_disassembly=''
for name,size in [('init_scr',0xc0),('GsPutIMR',0x10)]:
    gs_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+size),str(elf)],text=True)
(output/'gs-control-disassembly.txt').write_text(gs_disassembly)
provenance['gs_control']={'selection':'explicit before guest execution','checkpoints':spec['expected_gs_control'],'graphics_output':False,'native_gs_events':False,'gs_kernel_syscalls':False,'host_ee_patch':False}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'gs_control_check':'csr_reset_executed','next_blocker':'GsPutIMR','pc':gs_observed['pc'],'instructions':gs_observed['instructions']},sort_keys=True))

# Independently check the four genuine wrappers from the hash-pinned SDK.
# Do not synthesize/patch/link different code into the Hello World executable.
ar=dev/'ee/bin/mips64r5900el-ps2-elf-ar'
kernel_archive=sdk/'ee/lib/libkernel.a'
stub_dir=output/'kernel-imr-stubs';stub_dir.mkdir(exist_ok=True)
stub_evidence={};stub_disassembly=''
for name,expected_stub in spec['kernel_imr_stubs'].items():
    obj=subprocess.check_output([str(ar),'p',str(kernel_archive),name+'.o'])
    assert hashlib.sha256(obj).hexdigest()==expected_stub['object_sha256'], ('imr_stub_object',name)
    assert obj[:7]==b'\x7fELF\x01\x01\x01'
    shoff=struct.unpack_from('<I',obj,32)[0]
    shentsize,shnum,shstrndx=struct.unpack_from('<3H',obj,46)
    assert shentsize==40 and shstrndx<shnum
    sections=[struct.unpack_from('<10I',obj,shoff+n*shentsize) for n in range(shnum)]
    names_section=sections[shstrndx];names_data=obj[names_section[4]:names_section[4]+names_section[5]]
    text_section=next(sec for sec in sections if names_data[sec[0]:].split(b'\0',1)[0]==b'.text')
    machine=obj[text_section[4]:text_section[4]+text_section[5]]
    expected_words=[0x24030000|(expected_stub['service']&0xffff),12,0x03e00008,0]
    assert machine==struct.pack('<4I',*expected_words), ('imr_stub_instructions',name)
    object_path=stub_dir/(name+'.o');object_path.write_bytes(obj)
    stub_disassembly+=subprocess.check_output([str(objdump),'-d',str(object_path)],text=True)
    stub_evidence[name]=dict(expected_stub,words=[f'{w:08x}' for w in expected_words])
(output/'kernel-imr-stubs.txt').write_text(stub_disassembly)

imr_report=output/'gs-imr-qualification.json'
imr_run=subprocess.run([str(fileio_tool),'--sdk-gs-imr',str(elf),str(imr_report)],env=env,text=True,capture_output=True)
print(imr_run.stdout,end='')
assert imr_run.returncode==0,imr_run.stdout+imr_run.stderr
imr_observed=json.loads(imr_report.read_text());imr_expected=spec['expected_gs_imr']
for key,value in imr_expected.items():
    if key not in ('before','after','returned'):assert imr_observed[key]==value,('gs_imr',key,imr_observed[key])
assert imr_observed==json.loads(Path(str(imr_report)+'.after-2.json').read_text())
# All earlier RPC/FileIO boundaries must still match the register-only run.
for name in fio_stages:
    if name=='after-2':continue
    previous=json.loads(Path(str(gs_report)+'.'+name+'.json').read_text())
    current=json.loads(Path(str(imr_report)+'.'+name+'.json').read_text())
    counters=current.pop('gs_imr_syscalls')
    assert current==previous,('imr_pre_call',name)
    assert counters==dict(imr_expected['gs_imr_syscalls'],puts=0)
before_imr=json.loads(Path(str(imr_report)+'.imr-before.json').read_text())
after_imr=json.loads(Path(str(imr_report)+'.imr-after.json').read_text())
returned_imr=json.loads(Path(str(imr_report)+'.imr-return.json').read_text())
for state,count,pc in [(before_imr,imr_expected['before'],symbols['GsPutIMR']+4),(after_imr,imr_expected['after'],symbols['GsPutIMR']+8),(returned_imr,imr_expected['returned'],symbols['init_scr']+0xac)]:
    assert state['instructions']==count and state['pc']==f'{pc:08x}' and state['stop']=='instruction_limit'
    assert state['cp0']['events']==0 and state['cp0']['cause']=='00000000' and state['cp0']['epc']=='00000000'
    assert state['cp0']['status']=='00030c11' and not state['cp0']['dispatched']
    assert state['gpr'][4]['low']=='000000000000ff00' and state['gpr'][31]['low']==f"{symbols['init_scr']+0xac:016x}"
    assert state['graphics']==gs_observed['graphics'] and state['dmac_dispatch']==gs_observed['dmac_dispatch']
    assert state['sif0_dma']==gs_observed['sif0_dma'] and state['sif1_dma']==gs_observed['sif1_dma']
assert before_imr['trace'][1:]==gs_observed['trace'][:-1]
assert before_imr['gpr']==gs_observed['gpr']
assert before_imr['gs_control']==gs_observed['gs_control']
for state in (after_imr,returned_imr):
    assert state['gs_control']==imr_expected['gs_control'] and state['gs_imr_syscalls']==imr_expected['gs_imr_syscalls']
    assert state['gpr'][2]==dict(before_imr['gpr'][2],low='0000000000007f00')
    for n in range(32):
        if n!=2:assert state['gpr'][n]==before_imr['gpr'][n],('imr_return_gpr',n)
    assert state['bootstrap']==dict(before_imr['bootstrap'],handled_calls=before_imr['bootstrap']['handled_calls']+1,last_service=113,last_pc=f"{symbols['GsPutIMR']+4:08x}")
assert after_imr['trace']==[{'pc':f"{symbols['GsPutIMR']+4:08x}",'opcode':'0000000c','v1':113,'delay':False,'fetched':True,'counted':True}]
assert returned_imr['trace']==[{'pc':f"{symbols['GsPutIMR']+8:08x}",'opcode':'03e00008','v1':113,'delay':False,'fetched':True,'counted':True},{'pc':f"{symbols['GsPutIMR']+12:08x}",'opcode':'00000000','v1':113,'delay':True,'fetched':True,'counted':True}]
assert imr_observed['cp0']==dict(gs_observed['cp0'],epc=imr_expected['pc'])
assert imr_observed['bootstrap']==after_imr['bootstrap']
assert imr_observed['gpr'][2]==after_imr['gpr'][2]
assert [imr_observed['gpr'][n]['low'] for n in (3,4,5,6)]==['0000000000000002','0000000000000001','0000000000000002','0000000000000000']
assert imr_observed['gpr'][31]['low']==f"{symbols['init_scr']+0xbc:016x}"
assert int(imr_expected['pc'],16)==symbols['SetGsCrt']+4
assert struct.unpack('<4I',image_bytes(symbols['GsPutIMR'],16))==tuple(int(w,16) for w in stub_evidence['GsPutIMR']['words'])
expected_threads=json.loads(json.dumps(gs_observed['threads']));expected_threads['records'][0]['pc']=f"{symbols['SetGsCrt']+8:08x}"
assert imr_observed['threads']==expected_threads
for key in ('graphics','semaphores','sif0_dma','sif1_dma','sif_registers','dmac_dispatch','syscall_dispatch','intc'):
    assert imr_observed[key]==gs_observed[key],('imr_preserved',key)
assert imr_observed['timers']==dict(gs_observed['timers'],ee_cycles=gs_observed['timers']['ee_cycles']+8)
expected_trace=[]
for pc,count in [(symbols['init_scr']+0xac,4),(symbols['SetGsCrt'],2)]:
    for n in range(count):
        instruction=struct.unpack('<I',image_bytes(pc+n*4,4))[0]
        expected_trace.append({'pc':f'{pc+n*4:08x}','opcode':f'{instruction:08x}','v1':2 if pc==symbols['SetGsCrt'] and n==1 else 113,'delay':pc==symbols['init_scr']+0xac and n==3,'fetched':True,'counted':True})
assert imr_observed['trace']==expected_trace
imr_disassembly=''
for name,size in [('init_scr',0xc0),('GsPutIMR',0x10),('SetGsCrt',0x10)]:
    imr_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+size),str(elf)],text=True)
(output/'gs-imr-disassembly.txt').write_text(imr_disassembly)
provenance['gs_imr_syscalls']={'selection':'explicit KernelImr before guest execution','checkpoints':imr_expected,'kernel_wrappers':stub_evidence,'host_ee_patch':False,'native_gs_events':False,'video_mode_configured':False,'return_abi_reference':'ps2dev/ps2sdk@631461f08e9586d31972b9a88a4b1b11a93e1026 ee/debug/src/screenshot.c restores prev_imr returned by GsPutIMR'}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'gs_imr_check':'old_mask_returned_to_sdk','next_blocker':'SetGsCrt','pc':imr_observed['pc'],'instructions':imr_observed['instructions']},sort_keys=True))

# SetGsCrt is a separate opt-in settled TV-register profile. Verify its
# original SDK wrapper without linking/patching a different guest executable.
crt_stub=spec['kernel_crt_stub']
obj=subprocess.check_output([str(ar),'p',str(kernel_archive),'SetGsCrt.o'])
assert hashlib.sha256(obj).hexdigest()==crt_stub['object_sha256']
assert obj[:7]==b'\x7fELF\x01\x01\x01'
shoff=struct.unpack_from('<I',obj,32)[0]
shentsize,shnum,shstrndx=struct.unpack_from('<3H',obj,46)
assert shentsize==40 and shstrndx<shnum
sections=[struct.unpack_from('<10I',obj,shoff+n*shentsize) for n in range(shnum)]
names_section=sections[shstrndx];names_data=obj[names_section[4]:names_section[4]+names_section[5]]
text_section=next(sec for sec in sections if names_data[sec[0]:].split(b'\0',1)[0]==b'.text')
crt_words=(0x24030002,12,0x03e00008,0)
assert obj[text_section[4]:text_section[4]+text_section[5]]==struct.pack('<4I',*crt_words)
crt_object=stub_dir/'SetGsCrt.o';crt_object.write_bytes(obj)
(output/'kernel-crt-stub.txt').write_text(subprocess.check_output([str(objdump),'-d',str(crt_object)],text=True))
assert struct.unpack('<4I',image_bytes(symbols['SetGsCrt'],16))==crt_words

crt_report=output/'gs-crt-qualification.json'
crt_run=subprocess.run([str(fileio_tool),'--sdk-gs-crt',str(elf),str(crt_report)],env=env,text=True,capture_output=True)
print(crt_run.stdout,end='')
assert crt_run.returncode==0,crt_run.stdout+crt_run.stderr
crt_observed=json.loads(crt_report.read_text());crt_expected=spec['expected_gs_crt']
for key,value in crt_expected.items():
    if key not in ('before','after','returned'):assert crt_observed[key]==value,('gs_crt',key,crt_observed[key])
assert crt_observed==json.loads(Path(str(crt_report)+'.after-2.json').read_text())
zero_crt={'profile':'untimed_tv_pcrtc_lab','configured':False,'interlace':0,'mode':0,'field':0,'component':0,'sets':0,'mmio_writes':0,'registers':['0000000000000000']*6}
for name in [*[n for n in fio_stages if n!='after-2'],'imr-before','imr-after','imr-return']:
    old=json.loads(Path(str(imr_report)+'.'+name+'.json').read_text())
    new=json.loads(Path(str(crt_report)+'.'+name+'.json').read_text())
    assert new.pop('gs_crt')==zero_crt
    assert new==old,('crt_pre_call',name)
crt_before=json.loads(Path(str(crt_report)+'.crt-before.json').read_text())
crt_after=json.loads(Path(str(crt_report)+'.crt-after.json').read_text())
crt_return=json.loads(Path(str(crt_report)+'.crt-return.json').read_text())
for state,count,pc in [(crt_before,crt_expected['before'],symbols['SetGsCrt']+4),(crt_after,crt_expected['after'],symbols['SetGsCrt']+8),(crt_return,crt_expected['returned'],symbols['init_scr']+0xbc)]:
    assert state['instructions']==count and state['pc']==f'{pc:08x}' and state['stop']=='instruction_limit'
    assert state['cp0']==before_imr['cp0']
    assert state['gpr']==imr_observed['gpr']
    for key in ('graphics','semaphores','sif0_dma','sif1_dma','sif_registers','dmac_dispatch','syscall_dispatch','intc','osd_config'):
        assert state[key]==imr_observed[key],('crt_boundary_preserved',key)
assert crt_before['gs_crt']==zero_crt
assert crt_before['trace']==imr_observed['trace'][:-1]
assert crt_after['trace']==[{'pc':f"{symbols['SetGsCrt']+4:08x}",'opcode':'0000000c','v1':2,'delay':False,'fetched':True,'counted':True}]
assert crt_return['trace']==[{'pc':f"{symbols['SetGsCrt']+8:08x}",'opcode':'03e00008','v1':2,'delay':False,'fetched':True,'counted':True},{'pc':f"{symbols['SetGsCrt']+12:08x}",'opcode':'00000000','v1':2,'delay':True,'fetched':True,'counted':True}]
for state in (crt_after,crt_return,crt_observed):
    assert state['gs_crt']==crt_expected['gs_crt']
    assert state['bootstrap']==dict(imr_observed['bootstrap'],handled_calls=imr_observed['bootstrap']['handled_calls']+1,last_service=2,last_pc=f"{symbols['SetGsCrt']+4:08x}")
    assert state['gs_control']==imr_observed['gs_control'] and state['gs_imr_syscalls']==imr_observed['gs_imr_syscalls']
# Independently pack published reference fields; this is not a core state dump.
component=(int(crt_observed['osd_config']['word'],16)>>spec['crt_tv_reference']['osd_video_output_bit'])&1
smode1=4|(32<<3)|(1<<10)|(2<<13)|(4<<21)|(component<<25)|(1<<30)|(1<<32)|(1<<33)|(1<<34)
synch1=(254<<43)|(1462<<32)|(124<<22)|(222<<11)|64
synch2=(1652<<11)|1240
syncv=(6<<53)|(480<<42)|(6<<32)|(26<<20)|(6<<10)|1
assert crt_observed['gs_crt']['registers']==[f'{word:016x}' for word in (smode1,1,8,synch1,synch2,syncv)]
assert crt_observed['cp0']==crt_return['cp0'] and crt_observed['cp0']['events']==0
for key in ('graphics','semaphores','sif0_dma','sif1_dma','sif_registers','dmac_dispatch','syscall_dispatch','intc','osd_config'):
    assert crt_observed[key]==imr_observed[key],('crt_preserved',key)
assert crt_observed['timers']==dict(imr_observed['timers'],ee_cycles=imr_observed['timers']['ee_cycles']+7)
expected_threads=json.loads(json.dumps(imr_observed['threads']));expected_threads['records'][0]['pc']=f"{int(crt_expected['pc'],16)+4:08x}"
assert crt_observed['threads']==expected_threads
assert crt_observed['gpr'][3]['low']=='000000000000ff62'
assert crt_observed['gpr'][2]['low']==f'{0x37f3fe13<<21:016x}'
for n in range(32):
    if n not in (2,3):assert crt_observed['gpr'][n]==crt_return['gpr'][n],('crt_final_gpr',n)
assert int(crt_expected['pc'],16)==symbols['init_scr']+0xcc
expected_trace=[]
for n in range(5):
    pc=symbols['init_scr']+0xbc+n*4;word=struct.unpack('<I',image_bytes(pc,4))[0]
    expected_trace.append({'pc':f'{pc:08x}','opcode':f'{word:08x}','v1':2 if n<3 else 0xff62,'delay':False,'fetched':True,'counted':True})
assert crt_observed['trace']==expected_trace
crt_disassembly=''
for name,size in [('init_scr',0xe0),('SetGsCrt',0x10)]:
    crt_disassembly+=subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+size),str(elf)],text=True)
(output/'gs-crt-disassembly.txt').write_text(crt_disassembly)
provenance['gs_crt']={'selection':'explicit KernelCrt before execution','checkpoints':crt_expected,'reference':spec['crt_tv_reference'],'kernel_stub':dict(crt_stub,words=[f'{w:08x}' for w in crt_words]),'host_ee_patch':False,'video_timing_clock':False,'dve_device':False,'display_circuits':False,'settled_pcrtc_registers':True}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'gs_crt_check':'tv_timings_committed_and_sdk_returned','next_blocker':'PMODE MMIO store','pc':crt_observed['pc'],'instructions':crt_observed['instructions']},sort_keys=True))

# Display registers are another explicit selection. Preserve every earlier
# observation up to the first PMODE write, then execute the original stores
# and DMA request without replacing the SDK's 640-pixel framebuffer setup.
display_report=output/'gs-display-qualification.json'
display_run=subprocess.run([str(fileio_tool),'--sdk-gs-display',str(elf),str(display_report)],env=env,text=True,capture_output=True)
print(display_run.stdout,end='')
assert display_run.returncode==0,display_run.stdout+display_run.stderr
display_observed=json.loads(display_report.read_text());display_expected=spec['expected_gs_display']
for key in ('stop','pc','opcode','fault_address','instructions','gs_display'):
    assert display_observed[key]==display_expected[key],('gs_display',key,display_observed[key])
assert display_observed==json.loads(Path(str(display_report)+'.after-2.json').read_text())
zero_display={'profile':'untimed_display_registers_lab','mmio_writes':0,'registers':['0000000000000000']*6}
for old_path in output.glob('gs-crt-qualification.json.*.json'):
    name=old_path.name.removeprefix('gs-crt-qualification.json.')
    if name=='after-2.json':continue
    old=json.loads(old_path.read_text());new=json.loads(Path(str(display_report)+'.'+name).read_text())
    assert new.pop('gs_display')==zero_display
    assert new==old,('display_pre_store',name)
display_states={name:json.loads(Path(str(display_report)+'.'+name+'.json').read_text()) for name in ('display-before','pmode','dispfb','display-after','dma-before')}
for name,expected_count,offset,writes in [('display-before','before',0xcc,0),('pmode','pmode',0xd0,1),('dispfb','dispfb',0xe4,2),('display-after','after',0xec,3),('dma-before','dma_before',0x120,3)]:
    state=display_states[name]
    assert state['instructions']==display_expected[expected_count] and state['pc']==f"{symbols['init_scr']+offset:08x}"
    assert state['stop']=='instruction_limit' and state['cp0']==crt_return['cp0']
    words=display_expected['gs_display']['registers'].copy()
    for index,threshold in [(0,1),(3,2),(4,3)]:
        if writes<threshold:words[index]='0000000000000000'
    assert state['gs_display']==dict(zero_display,mmio_writes=writes,registers=words)
    for key in ('bootstrap','osd_config','sif_registers','sif1_dma','sif0_dma','syscall_dispatch','intc12_dispatch','intc_dispatch','dmac_dispatch','semaphores','intc','gs_control','gs_imr_syscalls','gs_crt','graphics'):
        assert state[key]==crt_return[key],('display_boundary_preserved',name,key)
assert display_states['display-before']['gpr']==crt_observed['gpr']
assert display_states['pmode']['gpr']==display_states['display-before']['gpr']
for n in range(32):
    expected_gpr=display_states['dispfb']['gpr'][n]
    if n==3:expected_gpr=dict(expected_gpr,low='000000001000a000')
    assert display_states['display-after']['gpr'][n]==expected_gpr
# Check every instruction in each newly traversed segment against unchanged
# ELF bytes, including Dma02Wait's untaken branch and its real delay slot.
for name,start,count,service in [('display-before',0xbc,4,None),('pmode',0xcc,1,0xff62),('dispfb',0xd0,5,None),('display-after',0xe4,2,None),('dma-before',0xec,13,0x1000a000)]:
    trace=display_states[name]['trace'];assert len(trace)==count
    for n,event in enumerate(trace):
        pc=symbols['init_scr']+start+n*4;instruction=struct.unpack('<I',image_bytes(pc,4))[0]
        assert event['pc']==f'{pc:08x}' and event['opcode']==f'{instruction:08x}'
        assert event['fetched'] and event['counted'] and event['delay']==(start==0xec and n==4)
        if service is not None:assert event['v1']==service
assert [t['v1'] for t in display_states['display-before']['trace']]==[2,2,2,0xff62]
assert [t['v1'] for t in display_states['dispfb']['trace']]==[0xff62,0xff62,0x10000000,0x10000000,0x10000000]
assert [t['v1'] for t in display_states['display-after']['trace']]==[0x10000000,0x1000a000]
assert [t['opcode'] for t in (display_states['pmode']['trace'][-1],display_states['dispfb']['trace'][-1],display_states['display-after']['trace'][-1])]==['fe030000','fe040090','fe0200a0']
# Independently unpack the SDK's requested display circuit. DISPFB2 uses
# 8 KiB base units and 64-pixel stride units. DISPLAY stores count-minus-one
# output clocks/lines and magnification, independent of the rendering target.
pmode,fb,window=(int(display_observed['gs_display']['registers'][n],16) for n in (0,3,4))
assert [pmode&1,(pmode>>1)&1,(pmode>>2)&7,(pmode>>5)&1,(pmode>>6)&1,(pmode>>7)&1,(pmode>>8)&255]==[0,1,0,1,1,0,255]
assert [fb&511,(fb>>9)&63,(fb>>15)&31,(fb>>32)&2047,(fb>>43)&2047]==[0,10,0,0,0]
assert [window&4095,(window>>12)&2047,((window>>23)&15)+1,((window>>27)&3)+1,((window>>32)&4095)+1,((window>>44)&2047)+1]==[636,50,4,2,2560,448]
assert display_observed['cp0']==crt_return['cp0'] and display_observed['cp0']['events']==0
for key in ('bootstrap','osd_config','sif_registers','sif1_dma','sif0_dma','syscall_dispatch','intc12_dispatch','intc_dispatch','dmac_dispatch','semaphores','intc','gs_control','gs_imr_syscalls','gs_crt','graphics'):
    assert display_observed[key]==crt_return[key],('display_final_preserved',key)
assert display_observed['timers']==dict(crt_return['timers'],ee_cycles=64247)
expected_threads=json.loads(json.dumps(crt_return['threads']));expected_threads['records'][0]['pc']=f"{symbols['init_scr']+0x124:08x}"
assert display_observed['threads']==expected_threads
assert display_observed['gpr']==display_states['dma-before']['gpr']
assert [display_observed['gpr'][n]['low'] for n in (2,3,4)]==['0000000000000101','000000001000a000','000000001000a000']
assert display_observed['trace']==[{'pc':display_expected['pc'],'opcode':display_expected['opcode'],'v1':0x1000a000,'delay':False,'fetched':True,'counted':True}]
# The source packet is compared with all 240 bytes of the original static
# setupscr.2 in the ELF. A diagnostic copy accepts only the header: FRAME_1
# requests FBW=10, whereas the current renderer's explicit lab has FBW=1.
packet_lines=[line for line in display_run.stdout.splitlines() if line.startswith('SDK_GIF_SETUP ')]
assert len(packet_lines)==1
packet=json.loads(packet_lines[0].removeprefix('SDK_GIF_SETUP '))
for key,value in display_expected['dma_request'].items():assert packet[key]==value
assert int(packet['source'],16)==symbols['setupscr.2']
packet_bytes=b''.join(struct.pack('<QQ',*(int(word,16) for word in quad)) for quad in packet['qwords'])
assert len(packet_bytes)==240 and packet_bytes==image_bytes(symbols['setupscr.2'],240)
assert packet['qwords'][0]==['100000000000800e','000000000000000e']
frame,address=(int(word,16) for word in packet['qwords'][packet['accepted_qwords']])
assert address==0x4c and frame==0xa0000
assert [frame&511,(frame>>16)&63,(frame>>24)&63]==[0,10,0]
packet['packet_sha256']=hashlib.sha256(packet_bytes).hexdigest()
packet['first_rejected_register']=display_expected['first_rejected_register']
(output/'gs-display-packet.json').write_text(json.dumps(packet,indent=2,sort_keys=True)+'\n')
(output/'gs-display-disassembly.txt').write_text(subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols['init_scr']),'--stop-address='+hex(symbols['init_scr']+0x150),str(elf)],text=True))
provenance['gs_display']={'selection':'explicit KernelDisplay before execution','checkpoints':display_expected,'reference':spec['display_reference'],'host_ee_patch':False,'scanout':False,'shared_gs_vram':False,'gif_dma_rejected_atomically':True,'packet_sha256':packet['packet_sha256']}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'gs_display_check':'original_display_stores_reached_gif_dma','next_blocker':'FRAME_1 FBW=10 outside fixed 64x64 renderer','pc':display_observed['pc'],'instructions':display_observed['instructions']},sort_keys=True))

# Opt into shared 4 MiB color/Z memory before executing the same ELF.
# This selection deliberately stops at font-upload BITBLTBUF rather than
# falling back to the incompatible legacy isolated texture storage.
vram_report=output/'gs-vram-qualification.json'
vram_run=subprocess.run([str(fileio_tool),'--sdk-gs-vram',str(elf),str(vram_report)],env=env,text=True,capture_output=True)
print(vram_run.stdout,end='')
assert vram_run.returncode==0,vram_run.stdout+vram_run.stderr
vram_observed=json.loads(vram_report.read_text());vram_expected=spec['expected_gs_vram']
for key in ('stop','pc','opcode','fault_address','instructions','gs_vram','graphics'):
    assert vram_observed[key]==vram_expected[key],('gs_vram',key,vram_observed[key])
assert vram_observed==json.loads(Path(str(vram_report)+'.after-2.json').read_text())
# The new zero-filled local-memory policy affects the color hash even before
# drawing. Project away only that storage observation and the selected bank;
# all CPU, service, transport, trace and interrupt observations must agree.
for old_path in output.glob('gs-display-qualification.json.*.json'):
    name=old_path.name.removeprefix('gs-display-qualification.json.')
    if name=='after-2.json':continue
    old=json.loads(old_path.read_text());new=json.loads(Path(str(vram_report)+'.'+name).read_text())
    memory=new.pop('gs_vram')
    assert memory=={'profile':'shared_ct32_ct24_z32_lab','bytes':4194304,'hash':'ce1c9dc5','frame':'0000000000010000','zbuf':'0000000100000002','gif_qwords':0,'gif_writes':0,'depth_writes':0}
    assert new['graphics']==dict(old['graphics'],color_hash='38699dc5')
    new['graphics']=old['graphics']
    assert new==old,('vram_pre_start',name)
vram_before=json.loads(Path(str(vram_report)+'.dma-before.json').read_text())
vram_setup=json.loads(Path(str(vram_report)+'.setup-after.json').read_text())
vram_return=json.loads(Path(str(vram_report)+'.init-return.json').read_text())
for state,count,pc in [(vram_setup,vram_expected['setup_after'],symbols['init_scr']+0x124),(vram_return,vram_expected['init_return'],symbols['main']+0x18)]:
    assert state['instructions']==count and state['pc']==f'{pc:08x}' and state['stop']=='instruction_limit'
    assert state['gs_vram']==vram_expected['gs_vram'] and state['graphics']==vram_expected['graphics']
    assert state['cp0']==vram_before['cp0'] and state['cp0']['events']==0
    # D2 normal DMA completes synchronously: D_STAT bit 2 becomes pending.
    assert state['sif0_dma']==dict(vram_before['sif0_dma'],dmac_status='00200004')
    for key in ('bootstrap','osd_config','sif_registers','sif1_dma','syscall_dispatch','intc12_dispatch','intc_dispatch','dmac_dispatch','semaphores','intc','gs_control','gs_imr_syscalls','gs_crt','gs_display'):
        assert state[key]==vram_before[key],('vram_setup_preserved',key)
assert vram_setup['gpr']==vram_before['gpr']
assert vram_setup['trace']==[{'pc':f"{symbols['init_scr']+0x120:08x}",'opcode':'ac620000','v1':0x1000a000,'delay':False,'fetched':True,'counted':True}]
assert vram_return['pc']==vram_expected['init_return_pc']
assert len(vram_return['trace'])==9
for n,event in enumerate(vram_return['trace']):
    pc=symbols['init_scr']+0x124+n*4
    assert event=={'pc':f'{pc:08x}','opcode':f"{struct.unpack('<I',image_bytes(pc,4))[0]:08x}",'v1':0x1000a000,'delay':n in (4,8),'fetched':True,'counted':True}
assert struct.unpack('<I',image_bytes(symbols['main']+0x10,4))[0]==0x0c000000|(symbols['init_scr']>>2)
assert vram_return['gpr'][31]['low']==f"{symbols['main']+0x18:016x}"
assert vram_return['gpr'][29]['low']=='0000000001ffed30'
# The SDK clear writes zero color/Z over 640x224. Cold local memory is zero,
# so validate the full physical hash independently as well as write counts.
def zero_fnv(size):
    h=2166136261
    for _ in range(size):h=(h*16777619)&0xffffffff
    return f'{h:08x}'
assert vram_setup['gs_vram']['hash']==zero_fnv(4*1024*1024)
assert vram_setup['graphics']['color_hash']==vram_setup['graphics']['depth_hash']==zero_fnv(64*64*4)
assert vram_setup['graphics']['pixel_writes']==vram_setup['gs_vram']['depth_writes']==640*224
assert vram_observed['cp0']==vram_return['cp0']
assert vram_observed['gs_display']==display_expected['gs_display']
for key in ('bootstrap','osd_config','sif_registers','sif1_dma','sif0_dma','syscall_dispatch','intc12_dispatch','intc_dispatch','dmac_dispatch','semaphores','intc','gs_control','gs_imr_syscalls','gs_crt'):
    assert vram_observed[key]==vram_return[key],('vram_font_preserved',key)
assert vram_observed['trace'][-1]=={'pc':vram_expected['pc'],'opcode':vram_expected['opcode'],'v1':257,'delay':False,'fetched':True,'counted':True}
for event in vram_observed['trace']:
    pc=int(event['pc'],16);assert event['opcode']==f"{struct.unpack('<I',image_bytes(pc,4))[0]:08x}" and event['fetched'] and event['counted']
assert int(vram_observed['pc'],16)==symbols['scr_putchar']+0x54
assert vram_observed['gpr'][2]['low']=='000000001000a020' and vram_observed['gpr'][3]['low']=='0000000000000101'
packets={}
for label in ('SDK_VRAM_SETUP','SDK_VRAM_UPLOAD'):
    lines=[line for line in vram_run.stdout.splitlines() if line.startswith(label+' ')]
    assert len(lines)==1
    packets[label]=json.loads(lines[0][len(label)+1:])
def packet_data(packet):return b''.join(struct.pack('<QQ',*(int(word,16) for word in q)) for q in packet['qwords'])
setup_packet=packets['SDK_VRAM_SETUP'];assert setup_packet['source']=='0011ed00' and setup_packet['qwc']==15
assert packet_data(setup_packet)==image_bytes(symbols['setupscr.2'],240)
upload_packet=packets['SDK_VRAM_UPLOAD']
for key,value in vram_expected['upload_request'].items():assert upload_packet[key]==value
assert int(upload_packet['source'],16)==symbols['setupchar.1']
# scr_putchar's original SW at +0x20 sets x/y to zero for this first glyph.
# Model that guest write only for reference comparison; do not edit live RAM.
upload_template=bytearray(image_bytes(symbols['setupchar.1'],96));struct.pack_into('<I',upload_template,36,0)
assert packet_data(upload_packet)==upload_template
assert any(t['pc']==f"{symbols['scr_putchar']+0x20:08x}" and t['opcode']=='ac830024' and t['v1']==0 for t in vram_observed['trace'])
assert upload_packet['qwords'][1]==['000a000000000000','0000000000000050']
for packet in packets.values():packet['sha256']=hashlib.sha256(packet_data(packet)).hexdigest()
(output/'gs-vram-packets.json').write_text(json.dumps(packets,indent=2,sort_keys=True)+'\n')
(output/'gs-vram-disassembly.txt').write_text(''.join(subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+size),str(elf)],text=True) for name,size in [('init_scr',0x150),('main',0x30),('scr_putchar',0xc0)]))
provenance['gs_vram']={'selection':'explicit Shared32 before execution, with KernelDisplay','checkpoints':vram_expected,'reference':spec['vram_reference'],'host_ee_patch':False,'zero_initialized_local_memory':True,'sdk_setup_dma_committed':True,'init_scr_returned':True,'font_upload_rejected_atomically':True,'scanout':False,'texture_transfers':False}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'gs_vram_check':'original_sdk_setup_dma_and_init_scr_return','next_blocker':'font upload BITBLTBUF before shared-memory transfer support','pc':vram_observed['pc'],'instructions':vram_observed['instructions']},sort_keys=True))

# Forward host-to-local uploads are a separate explicit renderer selection.
# No host blit substitutes for the EE's glyph builder or original IMAGE DMA.
upload_report=output/'gs-upload-qualification.json'
upload_run=subprocess.run([str(fileio_tool),'--sdk-gs-upload',str(elf),str(upload_report)],env=env,text=True,capture_output=True)
print('\n'.join(line for line in upload_run.stdout.splitlines() if not line.startswith('SDK_GLYPH ')))
assert upload_run.returncode==0,upload_run.stdout+upload_run.stderr
upload_observed=json.loads(upload_report.read_text());upload_expected=spec['expected_gs_upload']
for key,value in upload_expected.items():
    if key not in ('boundaries','glyphs'):assert upload_observed[key]==value,('gs_upload',key,upload_observed[key])
assert upload_observed==json.loads(Path(str(upload_report)+'.after-2.json').read_text())
zero_upload={'profile':'host_to_shared_ct32_ct24_lab','active':False,'bp':0,'bw':0,'psm':0,'remaining_pixels':0,'partial_bytes':0,'partial_rgb':0,'image_qwords':0,'uploaded_pixels':0,'uploads':0}
for old_path in output.glob('gs-vram-qualification.json.*.json'):
    name=old_path.name.removeprefix('gs-vram-qualification.json.')
    if name=='after-2.json':continue
    old=json.loads(old_path.read_text());new=json.loads(Path(str(upload_report)+'.'+name).read_text())
    assert new.pop('gs_upload')==zero_upload
    assert new==old,('upload_pre_store',name)
upload_states={name:json.loads(Path(str(upload_report)+'.'+name+'.json').read_text()) for name in upload_expected['boundaries']}
for name,state in upload_states.items():
    for key,value in upload_expected['boundaries'][name].items():assert state[key]==value,('upload_boundary',name,key)
    assert state['stop']=='instruction_limit' and state['cp0']==vram_return['cp0']
    for key in ('bootstrap','osd_config','sif_registers','sif1_dma','sif0_dma','syscall_dispatch','intc12_dispatch','intc_dispatch','dmac_dispatch','semaphores','intc','gs_control','gs_imr_syscalls','gs_crt','gs_display'):
        assert state[key]==vram_return[key],('upload_boundary_preserved',name,key)
before_font=upload_states['font-before'];after_font=upload_states['font-setup'];before_glyph=upload_states['glyph-before'];after_glyph=upload_states['glyph-after'];printf_return=upload_states['printf-return']
assert before_font['gpr']==vram_observed['gpr'] and before_font['gs_vram']==vram_observed['gs_vram']
assert before_font['gs_upload']==zero_upload
assert before_font['trace']==vram_observed['trace'][-2:-1]
assert after_font['gpr']==before_font['gpr'] and after_glyph['gpr']==before_glyph['gpr']
assert after_font['trace']==[{'pc':f"{symbols['scr_putchar']+0x54:08x}",'opcode':'ac43ffe0','v1':257,'delay':False,'fetched':True,'counted':True}]
assert after_glyph['trace']==[{'pc':f"{symbols['scr_putchar']+0xe0:08x}",'opcode':'ac620000','v1':0x1000a000,'delay':False,'fetched':True,'counted':True}]
assert printf_return['pc']==f"{symbols['main']+0x24:08x}"
assert printf_return['trace']==[{'pc':f"{symbols['scr_printf']+0x3c:08x}",'opcode':'27bd0060','v1':0x1000a000,'delay':True,'fetched':True,'counted':True}]
assert struct.unpack('<I',image_bytes(symbols['main']+0x1c,4))[0]==0x0c000000|(symbols['scr_printf']>>2)
assert printf_return['gpr'][31]['low']==f"{symbols['main']+0x24:016x}"
assert printf_return['gpr'][29]['low']=='0000000001ffed30'
# Reconstruct every actual DMA input glyph independently from the pinned MSX
# font, SDK character spacing, newline clear, and final cursor policy.
glyphs=[json.loads(line.removeprefix('SDK_GLYPH ')) for line in upload_run.stdout.splitlines() if line.startswith('SDK_GLYPH ')]
assert len(glyphs)==upload_expected['glyphs']==94
message=image_bytes(0x121730,14);assert message==b'Hello, World!\n'
font=image_bytes(symbols['msx'],2048)
expected_glyphs=[(n*7,0,ch,0xffffff) for n,ch in enumerate(message[:-1])]+[(n*8,8,32,0) for n in range(80)]+[(0,8,219,0xffffff)]
block_table=((0,1,4,5,16,17,20,21),(2,3,6,7,18,19,22,23),(8,9,12,13,24,25,28,29),(10,11,14,15,26,27,30,31))
column_table=((0,1,4,5,8,9,12,13),(2,3,6,7,10,11,14,15),(16,17,20,21,24,25,28,29),(18,19,22,23,26,27,30,31),(32,33,36,37,40,41,44,45),(34,35,38,39,42,43,46,47),(48,49,52,53,56,57,60,61),(50,51,54,55,58,59,62,63))
def frame_offset(x,y):return (((y//32)*10+x//64)*2048+block_table[y%32//8][x%64//8]*64+column_table[y%8][x%8])*4
expected_memory=bytearray(4*1024*1024);first_memory=None
for n,(observed,expected) in enumerate(zip(glyphs,expected_glyphs)):
    x,y,ch,color=expected
    assert (observed['index'],observed['x'],observed['y'],observed['char'],observed['color'])==(n,x,y,ch,color)
    assert observed['source']=='00122330' and observed['qwc']==16
    if n:assert observed['instructions']>glyphs[n-1]['instructions']
    pixels=[color if font[ch*8+row]&(128>>col) else 0 for row in range(8) for col in range(8)]
    assert observed['pixels']==pixels,('glyph_pixels',n)
    for row in range(8):
        for col in range(8):struct.pack_into('<I',expected_memory,frame_offset(x+col,y+row),pixels[row*8+col])
    if n==0:first_memory=expected_memory.copy()
actual_memory=Path(str(upload_report)+'.vram.bin').read_bytes()
assert len(actual_memory)==4*1024*1024 and actual_memory==expected_memory, 'Complete VRAM differs from independently rendered SDK glyph inputs'
def fnv(data):
    h=2166136261
    for b in data:h=((h^b)*16777619)&0xffffffff
    return f'{h:08x}'
assert fnv(first_memory)==after_glyph['gs_vram']['hash']
assert fnv(actual_memory)==printf_return['gs_vram']['hash']==upload_observed['gs_vram']['hash']
logical64=b''.join(actual_memory[frame_offset(x,y):frame_offset(x,y)+4] for y in range(64) for x in range(64))
assert fnv(logical64)==printf_return['graphics']['color_hash']
assert printf_return['gs_upload']['uploaded_pixels']==len(glyphs)*64
assert printf_return['gs_upload']['image_qwords']==len(glyphs)*16
assert printf_return['graphics']['dma_transfers']==1+len(glyphs)*2
assert printf_return['graphics']['dma_qwords']==15+len(glyphs)*22
assert printf_return['gs_vram']['gif_writes']==14+len(glyphs)*4
assert printf_return['graphics']['gif_packets']==1+len(glyphs)
# Capture is an explicitly addressed framebuffer view, not simulated scanout.
frame=b''.join(actual_memory[frame_offset(x,y):frame_offset(x,y)+3] for y in range(224) for x in range(640))
(output/'gs-upload-frame.ppm').write_bytes(b'P6\n640 224\n255\n'+frame)
(output/'gs-upload-glyphs.json').write_text(json.dumps({'font_sha256':hashlib.sha256(font).hexdigest(),'message':message.decode(),'glyphs':glyphs,'vram_sha256':hashlib.sha256(actual_memory).hexdigest(),'frame_rgb_sha256':hashlib.sha256(frame).hexdigest()},indent=2,sort_keys=True)+'\n')
# Let the guest enter its real sleep path. Preserve the framebuffer while its
# root waits on semaphore 25; do not invent elapsed time, an IRQ or a wakeup.
assert upload_observed['stop']=='no_runnable_thread' and upload_observed['cp0']==printf_return['cp0'] and upload_observed['cp0']['events']==0
assert upload_observed['pc']==f"{symbols['WaitSema']+8:08x}"
assert upload_observed['bootstrap']==dict(printf_return['bootstrap'],handled_calls=printf_return['bootstrap']['handled_calls']+2,last_service=68,last_pc=f"{symbols['WaitSema']+4:08x}")
assert upload_observed['threads']['current']==0 and upload_observed['threads']['records'][0]['wait_semaphore']==25
assert upload_observed['timers']['irq_events']==0
for key in ('graphics','gs_vram','gs_upload','osd_config','sif_registers','sif1_dma','sif0_dma','syscall_dispatch','intc12_dispatch','intc_dispatch','dmac_dispatch','intc','gs_control','gs_imr_syscalls','gs_crt','gs_display'):
    assert upload_observed[key]==printf_return[key],('upload_sleep_preserved',key)
for event in upload_observed['trace']:
    pc=int(event['pc'],16);assert event['opcode']==f"{struct.unpack('<I',image_bytes(pc,4))[0]:08x}" and event['fetched'] and event['counted']
assert upload_observed['trace'][-1]['pc']==f"{symbols['WaitSema']+4:08x}" and upload_observed['trace'][-1]['v1']==68
(output/'gs-upload-disassembly.txt').write_text(''.join(subprocess.check_output([str(objdump),'-d','--start-address='+hex(symbols[name]),'--stop-address='+hex(symbols[name]+size),str(elf)],text=True) for name,size in [('scr_putchar',0x100),('scr_printf',0x40),('main',0x30),('WaitSema',0x10),('nanosleep',0xd0)]))
provenance['gs_upload']={'selection':'explicit SharedUpload32 before execution','reference':spec['upload_reference'],'checkpoints':upload_expected,'host_ee_patch':False,'host_framebuffer_blit':False,'glyphs_verified':len(glyphs),'complete_vram_compared':True,'font_sha256':hashlib.sha256(font).hexdigest(),'scanout':False,'forced_sleep_wakeup':False}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'gs_upload_check':'original_sdk_printf_return_and_complete_vram_verified','glyphs':len(glyphs),'next_blocker':'root parked in nanosleep WaitSema with instruction-only timer clock','instructions':upload_observed['instructions'],'pc':upload_observed['pc']},sort_keys=True))

# The production Vita session drives actual queues without the observer's SDK
# PC/count checkpoints. Its independently captured display must be identical.
from sdk_elf import image_digest
assert image_digest(elf)==spec['bundled_image_sha256']
presenter=a.host.resolve().parent/'vitasx2_sdk_present_tests'
session_frame=a.host.resolve().parent/'sdk-display.ppm'
session_run=subprocess.run([str(presenter),str(elf),str(session_frame)],env=env,text=True,capture_output=True)
print(session_run.stdout,end='')
assert session_run.returncode==0,session_run.stdout+session_run.stderr
assert session_frame.read_bytes()==(output/'gs-upload-frame.ppm').read_bytes()
session=json.loads((session_frame.parent/'sdk-session.json').read_text())
assert session['success'] and session['instructions']==113201 and session['uploads']==94 and session['vram_hash']=='b91cc705'
provenance['sdk_presentation']={'profile':'queue_driven_empty_rom_sdk_lab','executable_image_sha256':image_digest(elf),'session':session,'display_matches_independent_glyph_reference':True,'sdk_pc_checkpoints_in_runtime':False,'physical_vita_test':'pending'}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'sdk_presentation_check':'generic_runtime_and_display_match_full_reference','instructions':session['instructions'],'vram_hash':session['vram_hash']},sort_keys=True))

# An opt-in clock profile advances selected timers while all EE threads wait.
# This runs the same original ELF; no timestamp, PC or semaphore is patched.
idle_report=output/'sdk-idle.json'
idle_tool=a.host.resolve().with_name('vitasx2_sdk_idle_tests')
idle_run=subprocess.run([str(idle_tool),str(elf),str(idle_report)],env=env,text=True,capture_output=True)
print(idle_run.stdout,end='')
assert idle_run.returncode==0,idle_run.stdout+idle_run.stderr
idle=json.loads(idle_report.read_text())
for key,value in spec['expected_sdk_idle'].items():
    assert idle[key]==value,('idle',key,idle[key],value)
assert int(idle['pc'],16)==symbols['InitTLB']+0x4c
assert image_bytes(int(idle['pc'],16),4)==struct.pack('<I',0x40823000)
assert idle['timers']['ee_cycles']==idle['instructions']+idle['idle_clock']['ee_cycles']
park=json.loads(Path(str(idle_report)+'.park-before.json').read_text())
event=json.loads(Path(str(idle_report)+'.first-event.json').read_text())
assert park['instructions']==113201 and park['pc']==f"{symbols['WaitSema']+8:08x}"
assert park['gs_vram']['hash']==session['vram_hash'] and park['threads']['current']==0
assert park['idle_clock']['ee_cycles']==park['idle_clock']['advances']==0
for key in ('instructions','pc','opcode','gpr','cp0','threads','semaphores','gs_vram','graphics','gs_upload','intc_dispatch'):
    assert park[key]==event[key],('idle_jump_preserved',key)
counter=park['timers']['counters'][2]
distance=((counter['target']-counter['count'])%65536 or 65536)*512-park['timers']['ee_cycles']%512
assert distance==31718863 and event['idle_clock']['ee_cycles']==distance
assert event['timers']['ee_cycles']==park['timers']['ee_cycles']+distance
assert event['intc']=={'status':'00000800','mask':'00000800'}
assert event['timers']['irq_events']==1 and event['idle_clock']['advances']==1
for n in (1,2):
    wake=json.loads(Path(str(idle_report)+f'.wake{n}.json').read_text())
    assert wake['threads']['wakes']==n and wake['threads']['current']==0
    assert wake['threads']['records'][0]['state']==2 and wake['intc_dispatch']['active']
    assert wake['bootstrap']['last_service']==0xffffffbd
    assert int(wake['pc'],16)==symbols['iSignalSema']+8
    assert wake['trace'][-1]['opcode']=='0000000c' and wake['trace'][-1]['counted']

# scr_clear erases 80x40 cells before the second message. Reconstruct the full
# 4 MiB memory and visible frame independently using the original font bytes.
assert b'Hello Again, World!\n\0' in elf_data
second=b'Hello Again, World!'
idle_expected=bytearray(4*1024*1024)
for x,y,ch in [(140+n*7,160,ch) for n,ch in enumerate(second)]+[(0,168,219)]:
    for row in range(8):
        for col in range(8):
            color=0xffffff if font[ch*8+row]&(128>>col) else 0
            struct.pack_into('<I',idle_expected,frame_offset(x+col,y+row),color)
idle_memory=Path(str(idle_report)+'.vram.bin').read_bytes()
assert idle_memory==idle_expected,'Complete post-sleep VRAM differs from original SDK second message'
assert fnv(idle_memory)==idle['gs_vram']['hash']=='a0a1acbc'
idle_rgb=b''.join(idle_expected[frame_offset(x,y):frame_offset(x,y)+3] for y in range(224) for x in range(640))
assert Path(str(idle_report)+'.ppm').read_bytes()==b'P6\n640 224\n255\n'+idle_rgb
provenance['sdk_idle']={'clock':'owned_timer_events_lab','source_modified':False,'guest_or_pc_patch':False,'host_signal_semaphore':False,'full_vram_verified':True,'second_message':second.decode(),'vram_sha256':hashlib.sha256(idle_memory).hexdigest(),'frame_rgb_sha256':hashlib.sha256(idle_rgb).hexdigest(),'expected':spec['expected_sdk_idle'],'device_enabled':False,'next_blocker':'InitTLB MTC0 Wired'}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'sdk_idle_check':'both_original_sleeps_and_complete_second_frame_verified','instructions':idle['instructions'],'idle_cycles':idle['idle_clock']['ee_cycles'],'next_blocker':'InitTLB MTC0 Wired'},sort_keys=True))

# Descriptor-only execution is a separate opt-in. The guest's own syscall 86
# handler must run the real MTC0/TLBWI sequence, not a host SetTLBEntry shortcut.
tlb_report=output/'sdk-tlb.json'
tlb_run=subprocess.run([str(a.host.resolve().with_name('vitasx2_sdk_tlb_tests')),str(elf),str(tlb_report)],env=env,text=True,capture_output=True)
print(tlb_run.stdout,end='')
assert tlb_run.returncode==0,tlb_run.stdout+tlb_run.stderr
tlb=json.loads(tlb_report.read_text())
for key,value in spec['expected_sdk_tlb'].items():
    assert tlb[key]==value,('sdk_tlb',key,tlb[key],value)
assert int(tlb['pc'],16)==symbols['KExit']+4
assert struct.unpack('<2I',image_bytes(symbols['KExit'],8))==(0x24030004,12)
assert tlb['syscall']=={'id':4,'name':'unimplemented'} and tlb['gpr'][4]['low']=='0000000000000000'
before=json.loads(Path(str(tlb_report)+'.before-wired.json').read_text())
first=json.loads(Path(str(tlb_report)+'.first-write.json').read_text())
last=json.loads(Path(str(tlb_report)+'.last-write.json').read_text())
returned=json.loads(Path(str(tlb_report)+'.init-return.json').read_text())
assert int(before['pc'],16)==symbols['InitTLB']+0x4c and before['instructions']+1==idle['instructions']
assert before['tlb_descriptors']['writes']==before['tlb_descriptors']['indexed_writes']==0
for key in ('graphics','gs_vram','gs_upload','idle_clock','intc_dispatch','syscall_dispatch','semaphores'):
    assert before[key]==idle[key],('tlb_prefix',key)
    if key!='syscall_dispatch':assert tlb[key]==idle[key],('tlb_cleanup_preserved',key)
for d,n in ((first,1),(last,48)):
    assert d['trace']==[{'pc':'8007514c','opcode':'42000002','v1':86,'delay':False,'fetched':True,'counted':True}]
    assert d['tlb_descriptors']['indexed_writes']==n and d['syscall_dispatch']['depth']==1
    # The handler came from the unchanged SDK tlbsrc blob copied by guest code.
    assert image_bytes(symbols['tlbsrc']+0x14c,4)==struct.pack('<I',0x42000002)
assert returned['pc']==f"{symbols['Exit']+0x14:08x}" and returned['instructions']==2614039
assert returned['syscall_dispatch']['depth']==0 and returned['cp0']['events']==0
assert tlb['syscall_dispatch']['calls']==idle['syscall_dispatch']['calls']+48
assert tlb['syscall_dispatch']['returns']==idle['syscall_dispatch']['returns']+48

# Independent descriptor oracle: decode the pinned ELF's real source tables.
info=struct.unpack('<7I',image_bytes(symbols['TLBInfo'],28))
assert info[:4]==(13,18,8,0)
descriptors=[]
for count,address in zip(info[:3],info[4:]):
    descriptors.extend(struct.iter_unpack('<4I',image_bytes(address,count*16)))
descriptors.extend((0,0xe0000000+(i<<13),0,0) for i in range(len(descriptors),48))
for i,((mask,hi,lo0,lo1),observed_entry) in enumerate(zip(descriptors,tlb['tlb_descriptors']['entries'])):
    spr=lo0>=0x80000000
    def cache_word(value):
        mode=(value//8)%8
        return (value&0xffffffc7)+(24 if spr else 16) if spr or mode not in (2,3,7) else value
    expected_entry={'index':i,'written':True,'mask':f'{mask:08x}','hi':f'{hi:08x}','lo0':f'{cache_word(lo0):08x}','lo1':f'{cache_word(lo1):08x}'}
    assert observed_entry==expected_entry,('original_sdk_descriptor',i,observed_entry,expected_entry)
assert len(tlb['tlb_descriptors']['entries'])==48
assert tlb['tlb_descriptors']['registers']['wired']==f'{info[0]+info[1]:08x}'
assert Path(str(tlb_report)+'.vram.bin').read_bytes()==idle_memory
provenance['sdk_tlb']={'profile':'indexed_storage_lab','address_translation':False,'guest_handler_executed':True,'host_set_tlb_entry_hle':False,'original_descriptors_verified':48,'tables':['kernelTLB','defaultTLB','extendTLB'],'cp0_commands':['MFC0','MTC0','TLBR','TLBWI'],'random_probe_refill':False,'device_enabled':False,'expected':spec['expected_sdk_tlb'],'reference':spec['tlb_reference'],'next_blocker':'KExit(0) syscall 4'}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'sdk_tlb_check':'48_original_descriptors_and_InitTLB_return_verified','instructions':tlb['instructions'],'next_blocker':'KExit(0) syscall 4'},sort_keys=True))

# The opt-in process terminal policy handles only the real root KExit syscall.
# Earlier profiles retain their native unhandled-syscall blocker above.
exit_report=output/'sdk-exit.json'
exit_run=subprocess.run([str(a.host.resolve().with_name('vitasx2_sdk_exit_tests')),str(elf),str(exit_report)],env=env,text=True,capture_output=True)
print(exit_run.stdout,end='')
assert exit_run.returncode==0,exit_run.stdout+exit_run.stderr
exited=json.loads(exit_report.read_text())
for key,value in spec['expected_sdk_exit'].items():
    assert exited[key]==value,('sdk_exit',key,exited[key],value)
before_exit=json.loads(Path(str(exit_report)+'.before-exit.json').read_text())
assert before_exit['pc']==f"{symbols['KExit']+4:08x}" and before_exit['instructions']+1==exited['instructions']
assert not before_exit['process_exit']['complete'] and not before_exit['cp0']['events']
assert before_exit['threads']['current']==1 and before_exit['threads']['records'][1]['state']==4
for key in ('gpr','cp0'):
    assert before_exit[key]==exited[key],('exit_architecture_preserved',key)
for key in ('graphics','gs_vram','gs_upload','tlb_descriptors','idle_clock','timers','intc','sif_registers','sif1_dma','sif0_dma','osd_config','gs_control','gs_imr_syscalls','gs_crt','gs_display'):
    assert exited[key]==tlb[key],('exit_device_evidence',key)
assert exited['trace']==[{'pc':f"{symbols['KExit']+4:08x}",'opcode':'0000000c','v1':4,'delay':False,'fetched':True,'counted':True}]
assert exited['stop']=='process_exit' and exited['syscall'] is None and exited['cp0']['events']==0
assert exited['process_exit']['instructions']==exited['instructions']==tlb['instructions']
assert exited['bootstrap']['handled_calls']==tlb['bootstrap']['handled_calls']+1
assert not exited['bootstrap']['root']['active'] and not exited['bootstrap']['heap']['active']
assert not exited['threads']['current'] and not exited['semaphores']['records']
assert exited['process_exit']['retired_threads']==len(before_exit['threads']['records'])
assert exited['process_exit']['retired_semaphores']==len(before_exit['semaphores']['records'])
assert exited['process_exit']['retired_handlers']==sum(len(before_exit[k]['handlers']) for k in ('syscall_dispatch','intc_dispatch','dmac_dispatch'))+int(before_exit['intc12_dispatch']['handler']!='00000000')
assert all(t['state']==16 and not t['wait_semaphore'] and t['pc']=='00000000' and t['sp']=='00000000' for t in exited['threads']['records'])
for key in ('syscall_dispatch','intc_dispatch','dmac_dispatch'):
    assert not exited[key]['handlers']
assert exited['intc12_dispatch']['handler']=='00000000'
assert Path(str(exit_report)+'.vram.bin').read_bytes()==idle_memory
provenance['sdk_exit']={'profile':'owned_root_terminal_lab','original_KExit_executed':True,'code':0,'SDK_source_modified':False,'host_PC_or_guest_patch':False,'synthetic_exception_or_break':False,'guest_return_not_executed':True,'full_VRAM_preserved':True,'native_BIOS_or_OSDSYS_shutdown':False,'device_enabled':False,'expected':spec['expected_sdk_exit'],'reference':spec['exit_reference']}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'sdk_exit_check':'original_root_KExit_0_and_owned_resource_retirement_verified','instructions':exited['instructions'],'status':exited['stop'],'exit_code':exited['process_exit']['code']},sort_keys=True))

# Device-sized complete run must match the independently reconstructed SDK font
# image above, including all 4 MiB, then the actual Vita scaling geometry.
lifecycle=output/'sdk-lifecycle'
run=subprocess.run([str(a.host.resolve().with_name('vitasx2_sdk_lifecycle_tests')),str(elf),str(lifecycle)],env=env,text=True,capture_output=True)
print(run.stdout,end='')
assert run.returncode==0,run.stdout+run.stderr
assert Path(str(lifecycle)+'.vram.bin').read_bytes()==idle_memory
assert Path(str(lifecycle)+'-display.ppm').read_bytes()==b'P6\n640 224\n255\n'+idle_rgb
viewport=bytearray(bytes.fromhex('403020')*(960*544))
for y in range(336):
    for x in range(960):
        source=(y*224//336*640+x*640//960)*3
        target=((112+y)*960+x)*3
        viewport[target:target+3]=idle_rgb[source:source+3]
assert Path(str(lifecycle)+'-viewport.ppm').read_bytes()==b'P6\n960 544\n255\n'+viewport
lifecycle_report=json.loads(Path(str(lifecycle)+'.json').read_text())
assert lifecycle_report['success'] and lifecycle_report['instructions']==exited['instructions']
assert lifecycle_report['exit_code']==0 and lifecycle_report['vram_hash']=='a0a1acbc'
provenance['sdk_lifecycle']={'device_enabled':True,'guest_source_modified':False,'original_sleeps_completed':2,'final_display_verified':True,'full_VRAM_verified':True,'viewport_verified':True,'wall_clock_sleep_pacing':False,'physical_test':'pending'}
(output/'provenance.json').write_text(json.dumps(provenance,indent=2,sort_keys=True)+'\n')
print(json.dumps({'sdk_lifecycle_check':'device_chunks_final_display_and_all_VRAM_verified'},sort_keys=True))

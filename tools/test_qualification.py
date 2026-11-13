#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Black-box report, stop and bounded trace checks using small guest variants."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('--host',type=Path,required=True)
p.add_argument('--elf',type=Path,required=True)
a = p.parse_args()
host = a.host.resolve(); elf = a.elf.read_bytes()
entry, phoff = struct.unpack_from('<II',elf,24)
count = struct.unpack_from('<H',elf,44)[0]
code = None
argument_storage = None
for n in range(count):
    kind, offset, address, _, size, memsize, flags, _ = struct.unpack_from('<8I',elf,phoff+n*32)
    if kind==1 and address<=entry<address+size:
        code = offset+entry-address
    if kind==1 and flags&2 and memsize-size>=328:
        argument_storage = (address+size+3)&~3
assert code is not None
checks = 0
with tempfile.TemporaryDirectory(dir=a.elf.resolve().parent,prefix='qualification-') as temp:
    temp = Path(temp)
    def run(words=None,budget=None,expected=2,bootstrap=False):
        global checks
        checks += 1
        source = temp/f'{checks}.elf'; output = temp/f'{checks}.json'
        data = bytearray(elf)
        if words is not None:
            for i,word in enumerate(words): struct.pack_into('<I',data,code+i*4,word)
        source.write_bytes(data)
        command = [str(host),'--qualify-bootstrap' if bootstrap else '--qualify-elf',str(source),str(output)]
        if budget is not None:command.append(str(budget))
        child = subprocess.run(command,text=True,capture_output=True)
        assert child.returncode==expected, child.stdout+child.stderr
        if expected==1:
            assert not output.exists()
            return None
        report = json.loads(output.read_text())
        assert report['schema']==1 and report['compatibility']=='not_established'
        assert report['execution_profile']==('root_bootstrap_hle' if bootstrap else 'raw')
        assert (report['bootstrap'] is not None)==bootstrap
        assert (report['sif_registers'] is not None)==bootstrap
        assert (report['sif0_dma'] is not None)==bootstrap
        assert report['dmac_initialization']==({'profile':'zero_reset_lab','writes':0} if bootstrap else None)
        assert (report['sif1_dma'] is not None)==bootstrap
        if bootstrap:assert report['sif1_dma']['bound'] and report['sif1_dma']['queued']==0
        assert (report['dmac_dispatch'] is not None)==bootstrap
        assert (report['osd_config'] is not None)==bootstrap
        if bootstrap:
            assert len(report['osd_config']['extended'])==256
            assert len(bytes.fromhex(report['osd_config']['extended']))==128
        assert (report['timers'] is not None)==bootstrap
        assert (report['syscall_dispatch'] is not None)==bootstrap
        assert (report['intc12_dispatch'] is not None)==bootstrap
        assert (report['intc_dispatch'] is not None)==bootstrap
        assert (report['semaphores'] is not None)==bootstrap
        assert (report['threads'] is not None)==bootstrap
        if bootstrap:assert report['timers']['ee_cycles']==report['instructions']
        assert len(report['gpr'])==32 and len(report['trace'])<=32
        assert all(len(r['low'])==len(r['high'])==16 for r in report['gpr'])
        return report
    r=run(expected=0)
    assert r['stop']=='diagnostic_break' and r['instructions']==9844
    assert r['graphics']['color_hash']=='951421c6' and r['graphics']['depth_hash']=='a267a7a2'
    assert len(r['trace'])==32 and r['trace'][-1]['opcode']=='0000000d'
    r=run(budget=0)
    assert r['stop']=='instruction_limit' and r['instructions']==r['attempts']==0 and r['trace']==[]
    initial=temp/'kernel-entry.json'
    child=subprocess.run([str(host),'--qualify-kernel',str(a.elf.resolve()),str(initial),'0'],text=True,capture_output=True)
    checks+=1;assert child.returncode==2, child.stdout+child.stderr
    kernel_entry=json.loads(initial.read_text())
    assert kernel_entry['execution_profile']=='kernel_entry_hle' and kernel_entry['compatibility']=='not_established'
    assert kernel_entry['instructions']==kernel_entry['attempts']==0 and kernel_entry['trace']==[]
    assert kernel_entry['cp0']['status']=='00030c01' and kernel_entry['cp0']['events']==0
    assert kernel_entry['sif0_dma']['dmac_control']=='00000001' and kernel_entry['sif0_dma']['dmac_status']=='00000000'
    assert kernel_entry['dmac_initialization']=={'profile':'zero_reset_lab','writes':0}
    assert not kernel_entry['bootstrap']['root']['active'] and kernel_entry['bootstrap']['handled_calls']==0
    r=run([0x2403003c,12,13])
    assert r['syscall']=={'id':60,'name':'SetupThread'} and r['instructions']==2
    assert r['trace'][-1]['pc']==f'{entry+4:08x}' and r['trace'][-1]['v1']==60
    r=run([0x2403003c,0x10000001,12,13])
    assert r['stop']=='kernel_syscall' and r['cp0']['cause']=='80000020'
    assert r['cp0']['epc']==f'{entry+4:08x}' and r['trace'][-1]['delay'] is True
    r=run([0x3403ffff,12,13])
    assert r['syscall']=={'id':65535,'name':'unimplemented'}
    r=run([0x48000000,13])
    assert r['stop']=='unsupported_instruction' and r['syscall'] is None and r['pc']==f'{entry:08x}'
    r=run([0x3c081000,0x01000008,0,13])
    assert r['stop']=='address_or_device_access' and r['fault_address']=='10000000'
    assert r['trace'][-1]['fetched'] is False and r['trace'][-1]['counted'] is False
    r=run([0x1000ffff,0],budget=300)
    assert r['stop']=='instruction_limit' and r['instructions']==r['attempts']==300
    assert len(r['trace'])==32 and all(t['pc'] in (f'{entry:08x}',f'{entry+4:08x}') for t in r['trace'])
    assert r['graphics']['dma_transfers']==0
    r=run(expected=0,bootstrap=True)
    assert r['instructions']==9844 and r['bootstrap']['handled_calls']==0
    assert r['graphics']['color_hash']=='951421c6' and r['graphics']['depth_hash']=='a267a7a2'
    r=run([0x2403007f,12,13],bootstrap=True,expected=0)
    assert r['bootstrap']['handled_calls']==1 and r['gpr'][2]['low']=='0000000002000000'
    r=run([0x2403007f,0x10000001,12,13],bootstrap=True)
    assert r['cp0']['cause']=='80000020' and r['bootstrap']['handled_calls']==0
    r=run([0x2403003c,12,13],bootstrap=True)
    assert r['stop']=='kernel_syscall' and r['bootstrap']['handled_calls']==0
    r=run([0x3c081000,0x8d091810,13])
    assert r['stop']=='address_or_device_access' and r['fault_address']=='10001810'
    r=run([0x3c081000,0x8d091810,13],bootstrap=True,expected=0)
    assert r['timers']['reads']==1 and r['gpr'][9]['low']=='0000000000000000'
    r=run([0x3c081000,0x35081800,0x24090003,0xad090020,0x240901c0,0xad090010]+[0]*8+[0x8d0a0000,0x8d0b0010,13],bootstrap=True,expected=0)
    assert r['timers']['reads']==2 and r['timers']['writes']==2 and r['timers']['irq_events']==1
    assert r['timers']['counters'][3]=={'index':3,'count':0,'mode':'000005c0','target':3}
    assert r['intc']=={'status':'00001000','mask':'00000000'} and r['cp0']['events']==0
    assert r['gpr'][10]['low']=='0000000000000002' and r['gpr'][11]['low']=='00000000000005c0'
    r=run([0x3c081000,0x24090004,0xad091810,13],bootstrap=True)
    assert r['stop']=='address_or_device_access' and r['timers']['writes']==0
    assert r['timers']['counters'][3]['mode']=='00000000'
    r=run([0x3c081fff,0x01000008,0,13])
    assert r['stop']=='address_or_device_access' and r['trace'][-1]['fetched'] is False
    r=run([0x3c081fff,0x01000008,0,13],bootstrap=True)
    assert r['stop']=='kernel_syscall' and r['pc']=='1fff0000'
    assert r['trace'][-1]['fetched'] and r['trace'][-1]['counted'] and r['trace'][-1]['opcode']=='019f034c'
    assert r['syscall_dispatch']['depth']==r['syscall_dispatch']['returns']==0
    r=run([0x3c081fff,0x8d090000,13],bootstrap=True,expected=0)
    assert r['gpr'][9]['low']=='00000000019f034c' and r['timers']['reads']==0
    r=run([0x3c081fff,0x00004825,0xad090000,13],bootstrap=True)
    assert r['stop']=='address_or_device_access' and r['fault_address']=='1fff0000'
    r=run([0x3c081fff,0x35080010,0x01000008,0],bootstrap=True)
    assert r['stop']=='kernel_syscall' and r['pc']=='1fff0010'
    assert r['trace'][-1]['opcode']=='01a3034c' and r['trace'][-1]['counted']
    assert r['intc12_dispatch']=={'handler':'00000000','updates':0,'calls':0,'returns':0,'active':False,'return_pc':'1fff0010'}
    r=run([0x3c081fff,0x8d090010,13],bootstrap=True,expected=0)
    assert r['gpr'][9]['low']=='0000000001a3034c'
    r=run([0x3c081fff,0xad000010,13],bootstrap=True)
    assert r['stop']=='address_or_device_access' and r['fault_address']=='1fff0010'
    r=run([0x3c081fff,0x35080010,0x01000008,0])
    assert r['stop']=='address_or_device_access' and r['trace'][-1]['fetched'] is False
    assert argument_storage is not None
    def load32(rt,value):return [0x3c000000|(rt<<16)|(value>>16),0x34000000|(rt<<21)|(rt<<16)|(value&65535)]
    handler = entry+0x100
    prefix = load32(4,0x200000)+load32(5,0xffffffff)+load32(6,0x20000)+load32(7,argument_storage)+load32(8,handler)+[0x2403003c,12,0x0040e825,0x3c1c0020]
    registration = [0x24030010,0x2404000b]+load32(5,handler)+[0x2406ffff,0x2407002a,12]
    r=run(prefix+registration+[13],bootstrap=True,expected=0)
    assert r['intc_dispatch']['handlers']==[{'id':1,'cause':11,'address':f'{handler:08x}','arg':'0000002a','gp':'00200000'}]
    assert r['intc_dispatch']['updates']==1 and r['intc_dispatch']['irqs']==0
    r=run(prefix+[0x24030014,0x2404000b,12,12,13],bootstrap=True,expected=0)
    assert r['intc']=={'status':'00000000','mask':'00000800'} and r['gpr'][2]['low']=='0000000000000000'
    assert r['intc_dispatch']['mask_changes']==1
    r=run(prefix+registration+[0x24030011,0x2404000b,0x24050001,12,13],bootstrap=True,expected=0)
    assert r['intc_dispatch']['handlers']==[] and r['intc_dispatch']['updates']==2
    r=run(prefix+[0x2403ffe6,0x2404001f,12,13],bootstrap=True,expected=0)
    assert r['gpr'][2]['low']=='ffffffffffffffff' and r['intc_dispatch']['mask_changes']==0
    sema = load32(8,0x300000)+[0x24090003,0xad090004,0xad000008,0xad000014,0x01002025,0x24030040,12]
    r=run(prefix+sema+[13],bootstrap=True,expected=0)
    assert r['semaphores']=={'capacity':32,'updates':1,'queries':0,'records':[{'id':1,'count':0,'maximum':3,'initial':0,'option':'00000000'}]}
    r=run(prefix+sema+[0x24040001,0x2403ffbd,12,0x3c050030,0x34a50100,0x2403ffb8,12,0x8ca80000,13],bootstrap=True,expected=0)
    assert r['semaphores']['updates']==2 and r['semaphores']['queries']==1 and r['semaphores']['records'][0]['count']==1
    assert r['gpr'][8]['low']=='0000000000000001'
    r=run(prefix+sema+[0x24040001,0x24030044,12,13],bootstrap=True)
    assert r['stop']=='no_runnable_thread' and r['syscall'] is None and r['cp0']['events']==0
    assert r['semaphores']['updates']==2 and r['semaphores']['records'][0]['count']==0
    assert r['threads']['current']==0 and r['threads']['blocks']==1 and r['threads']['records'][0]['wait_semaphore']==1
    r=run(prefix+sema+[0x24040001,0x24030041,12,13],bootstrap=True,expected=0)
    assert r['semaphores']['updates']==2 and r['semaphores']['records']==[] and r['gpr'][2]['low']=='0000000000000001'
    def threaded(root_ops,body):
        function = entry+0x100
        create = load32(8,0x300040)+load32(9,function)+[0xad090004]+load32(9,0x400000)+[0xad090008,0x24091000,0xad09000c,0xad000010,0xad000014,0x01002025,0x24030020,12]
        start = [0x00402025,0x2405002a,0x24030022,12,0x24040001,0x24050001,0x24030029,12]
        words = prefix+root_ops[0]+create+start+root_ops[1]+load32(8,0x300200)+[0x8d0a0000,13]
        assert len(words)<=64
        return words+[0]*(64-len(words))+body
    r=run(threaded(([],[]),[0x3c080030,0xad040200,0x03e00008,0]),bootstrap=True,expected=0)
    assert r['threads']['current']==1 and r['threads']['switches']==2 and r['threads']['records'][1]['state']==16
    assert r['gpr'][10]['low']=='000000000000002a'
    assert any(t['pc']=='1fff0020' and t['opcode']=='01c7034c' and t['counted'] for t in r['trace'])
    r=run(threaded((sema,[0x24040001,0x24030042,12]),[0x24040001,0x24030044,12,0x3c080030,0xad020200,0x03e00008,0]),bootstrap=True,expected=0)
    assert r['threads']['switches']==4 and r['threads']['blocks']==r['threads']['wakes']==1
    assert r['semaphores']['records'][0]['count']==0 and r['gpr'][10]['low']=='0000000000000001'
    r=run([0x3c081fff,0x35080020,0x01000008,0],bootstrap=True)
    assert r['stop']=='kernel_syscall' and r['pc']=='1fff0020' and r['trace'][-1]['opcode']=='01c7034c'
    r=run(prefix+[0x24030023,12,13],bootstrap=True)
    assert r['stop']=='no_runnable_thread' and r['cp0']['events']==0 and r['threads']['current']==0
    assert r['threads']['records'][0]['state']==16 and r['threads']['blocked_stops']==1
    r=run(prefix+load32(4,0x300000)+[0x2403004b,12,0x8c880000,13],bootstrap=True,expected=0)
    assert r['osd_config']=={'word':'00012018','reads':1,'writes':0,'extended_reads':0,'extended_writes':0,'extended':'00'*128}
    assert r['gpr'][8]['low']=='0000000000012018'
    r=run(prefix+load32(4,0x300000)+load32(8,0x89abcdef)+[0xac880000,0x2403004a,12,0x24840004,0x2403004b,12,0x8c890000,13],bootstrap=True,expected=0)
    assert r['osd_config']['word']=='89abcdef' and r['osd_config']['writes']==r['osd_config']['reads']==1
    assert r['gpr'][9]['low']=='ffffffff89abcdef'
    r=run(prefix+load32(4,0x300001)+[0x240800a7,0xa0880000,0x24057fff,0x2406007f,0x2403006e,12,0x24840001,0x2403006f,12,0x90890000,13],bootstrap=True,expected=0)
    assert r['osd_config']['extended']=='00'*127+'a7'
    assert r['osd_config']['extended_reads']==r['osd_config']['extended_writes']==1 and r['gpr'][9]['low']=='00000000000000a7'
    assert r['gpr'][2]['low']=='0000000000000000'
    r=run(prefix+[0x00002025,0x2403004b,12,13],bootstrap=True)
    assert r['stop']=='kernel_syscall' and r['syscall']=={'id':75,'name':'GetOsdConfigParam'}
    assert r['osd_config']['reads']==0 and r['osd_config']['word']=='00012018'
    r=run(prefix+load32(4,0x300000)+[0x2405ffff,0x00003025,0x2403006e,12,13],bootstrap=True)
    assert r['syscall']=={'id':110,'name':'SetOsdConfigParam2'} and r['osd_config']['extended_writes']==0
    r=run([0x2403006f,12,13])
    assert r['syscall']=={'id':111,'name':'GetOsdConfigParam2'} and r['osd_config'] is None
    r=run([0x04110002,0x24080007,13,0x03e00008,0x25080001],expected=0)
    assert r['instructions']==5 and r['gpr'][8]['low']=='0000000000000008'
    assert r['gpr'][31]['low']==f'{entry+8:016x}' and r['cp0']['events']==0
    r=run([0x04100002,0x03e04025,13],expected=0)
    assert r['instructions']==3 and r['gpr'][8]['low']==r['gpr'][31]['low']==f'{entry+8:016x}'
    r=run([0x04120001,0x8c010001,13],expected=0)
    assert r['instructions']==2 and r['attempts']==2 and r['cp0']['events']==0
    assert [t['pc'] for t in r['trace']]==[f'{entry:08x}',f'{entry+8:08x}']
    assert r['gpr'][31]['low']==f'{entry+8:016x}'
    r=run([0x04130002,0x8c010001,13,13])
    assert r['stop']=='address_or_device_access' and r['cp0']['cause']=='80000010' and r['cp0']['epc']==f'{entry:08x}'
    assert r['gpr'][31]['low']==f'{entry+8:016x}' and r['trace'][-1]['delay'] is True
    r=run([0x10000002,0x04110001,13,13])
    assert r['stop']=='unsupported_instruction' and r['instructions']==1 and r['attempts']==2
    assert r['trace'][-1]['fetched'] is True and r['trace'][-1]['counted'] is False and r['trace'][-1]['delay'] is True
    assert r['gpr'][31]['low']=='0000000000000000'
    r=run([0x07f10001,0,13])
    assert r['stop']=='unsupported_instruction' and r['instructions']==0 and r['attempts']==1 and r['cp0']['events']==0
    assert r['gpr'][31]['low']=='0000000000000000' and not r['trace'][-1]['counted']
    r=run(prefix+[0x24030078,12]+load32(8,0x1000c000)+[0x8d090000,13],bootstrap=True,expected=0)
    assert r['sif0_dma']=={'profile':'bounded_packet_lab','chcr':'00000184','madr':'00000000','qwc':0,'armed':True,'reads':1,'writes':1,'starts':1,'stops':0,'packets':0,'tags':0,'qwords':0,'dmac_control':'00000000','dmac_status':'00000000','native_irq_routed':True}
    assert r['gpr'][9]['low']=='0000000000000184'
    r=run([0x3c081000,0x3508c000,0x8d090000,13])
    assert r['stop']=='address_or_device_access' and r['fault_address']=='1000c000' and r['sif0_dma'] is None
    r=run([0x24030078,12,13],bootstrap=True)
    assert r['syscall']=={'id':120,'name':'sceSifSetDChain'} and r['sif0_dma']['starts']==0
    r=run(prefix+[0x2403ff88,12,13],bootstrap=True,expected=0)
    assert r['sif0_dma']['armed'] and r['sif0_dma']['starts']==1
    r=run(prefix+[0x24030078,12,12,13],bootstrap=True)
    assert r['syscall']['id']==120 and r['sif0_dma']['starts']==r['sif0_dma']['writes']==1
    r=run(prefix+load32(8,0x1000c000)+[0x24091234,0x89090000,13],bootstrap=True)
    assert r['stop']=='address_or_device_access' and r['sif0_dma']['reads']==r['sif0_dma']['writes']==0
    assert r['gpr'][9]['low']=='0000000000001234'
    r=run(prefix+load32(8,0x1000c000)+load32(9,0x300000)+[0xad090010,0x24090002,0xad090020,0x24090100,0xad090000,13],bootstrap=True,expected=0)
    assert r['sif0_dma']['madr']=='00300000' and r['sif0_dma']['qwc']==2 and r['sif0_dma']['armed']
    assert r['sif0_dma']['packets']==0 and r['sif0_dma']['dmac_status']=='00000000'
    r=run(prefix+load32(8,0x1000e010)+load32(9,0x00200020)+[0xad090000,13],bootstrap=True,expected=0)
    assert r['sif0_dma']['dmac_status']=='00200000' and r['cp0']['events']==0
    reg = [0x24030012,0x24040005]+load32(5,handler)+[0x2406ffff,0x24070055,12]
    r=run(prefix+reg+[0x24030016,12,13],bootstrap=True,expected=0)
    assert r['dmac_dispatch']['handlers']==[{'id':1,'channel':5,'address':f'{handler:08x}','arg':'00000055','gp':'00200000'}]
    assert r['dmac_dispatch']['mask_changes']==1 and r['sif0_dma']['dmac_status']=='00200000'
    r=run(prefix+reg+[0x24030013,0x24050001,12,13],bootstrap=True,expected=0)
    assert r['dmac_dispatch']['handlers']==[] and r['dmac_dispatch']['updates']==2
    r=run(prefix+[0x2404001f,0x24030016,12,13],bootstrap=True,expected=0)
    assert r['gpr'][2]['low']=='ffffffffffffffff' and r['dmac_dispatch']['mask_changes']==0
    r=run(prefix+[0x24040005,0x2403ffe4,12,0x2403ffe3,12,13],bootstrap=True,expected=0)
    assert r['dmac_dispatch']['mask_changes']==2 and r['sif0_dma']['dmac_status']=='00000000'
    r=run([0x24030012,12,13],bootstrap=True)
    assert r['syscall']=={'id':18,'name':'AddDmacHandler'} and r['dmac_dispatch']['handlers']==[]
    r=run([0x24030016,12,13])
    assert r['syscall']=={'id':22,'name':'EnableDmac'} and r['dmac_dispatch'] is None
    cb=entry+0x200
    registration=[0x24030012,0x24040002]+load32(5,cb)+[0x2406ffff,0x24070055,12,0x24030016,12]
    data=load32(8,0x200000)
    for offset,value in [(0,0x8001),(4,0x10000000),(8,14),(12,0),(16,0xaabbccdd),(20,0x3f800000),(24,1),(28,0)]:
        data+=load32(9,value)+[0xad090000|offset]
    configure=load32(8,0x1000a000)+load32(9,0x200000)+[0xad090010,0x24090002,0xad090020]+load32(10,0x1000e000)+[0x24090001,0xad490000]+load32(9,0x10801)+[0x40896000,0x24090101,0xad090000]
    before_irq=prefix+registration+data+configure
    main=before_irq+load32(8,0x300200)+[0x8d0a0000,13]
    assert len(main)<128
    irq_words=main+[0]*(128-len(main))+[0x3c080030,0xad040200,0x00001025,0x03e00008,0]
    r=run(irq_words,bootstrap=True,expected=0)
    assert r['gpr'][10]['low']=='0000000000000002' and r['dmac_dispatch']['irqs']==r['dmac_dispatch']['irq_returns']==1
    assert r['dmac_dispatch']['callback_calls']==r['dmac_dispatch']['callback_returns']==1 and not r['dmac_dispatch']['active']
    assert r['graphics']['dma_transfers']==1 and r['sif0_dma']['dmac_status']=='00040000' and r['cp0']['events']==0
    assert r['attempts']==r['instructions']+1
    r=run(irq_words,budget=len(before_irq)+1,bootstrap=True)
    assert r['stop']=='instruction_limit' and r['dmac_dispatch']['active'] and r['dmac_dispatch']['channel']=='00000002'
    assert not r['intc12_dispatch']['active'] and not r['intc_dispatch']['active']
    assert r['instructions']==len(before_irq) and r['cp0']['events']==0
    r=run(prefix+load32(4,0x80000000)+load32(5,0x89abcdef)+[0x24030079,12,0x2403007a,12,13],bootstrap=True,expected=0)
    assert r['sif_registers']['system']==['89abcdef','00000000','00000000'] and r['sif_registers']['reads']==r['sif_registers']['writes']==1
    assert r['gpr'][2]['low']=='ffffffff89abcdef' and r['sif_registers']['smflag']=='00000000'
    r=run(prefix+[0x24040004,0x2403007a,12,13],bootstrap=True,expected=0)
    assert r['gpr'][2]['low']=='0000000000000000' and r['sif_registers']['system']==['00000000']*3 and r['sif_registers']['bound']
    r=run(prefix+[0x24040001,0x24051234,0x24030079,12]+load32(8,0x1000f200)+[0x8d090000,13],bootstrap=True,expected=0)
    assert r['sif_registers']['mscom']=='00001234' and r['gpr'][9]['low']=='0000000000001234'
    r=run(prefix+load32(8,0x1000f200)+load32(9,0x80000000)+[0xad090000,0x24040001,0x2403007a,12,13],bootstrap=True,expected=0)
    assert r['sif_registers']['mscom']=='80000000' and r['gpr'][2]['low']=='ffffffff80000000'
    r=run(prefix+[0x24040003,0x24050001,0x24030079,12,0x24050002,12,0x2403007a,12,13],bootstrap=True,expected=0)
    assert r['sif_registers']['msflag']=='00000003' and r['sif_registers']['smflag']=='00000000' and r['gpr'][2]['low']=='0000000000000003'
    r=run(prefix+[0x24040002,0x24051234,0x24030079,12,13],bootstrap=True)
    assert r['syscall']=={'id':121,'name':'sceSifSetReg'} and r['sif_registers']['writes']==0 and r['sif_registers']['smcom']=='00000000'
    r=run(prefix+load32(4,0x80000003)+[0x2403007a,12,13],bootstrap=True)
    assert r['syscall']['id']==122 and r['sif_registers']['reads']==0
    r=run([0x24040004,0x2403007a,12,13])
    assert r['syscall']['id']==122 and r['sif_registers'] is None
    r=run([0x24040004,0x2403007a,12,13],bootstrap=True)
    assert r['syscall']['id']==122 and not r['bootstrap']['root']['active'] and r['sif_registers']['reads']==0
    for invalid in ('-1','1000001','4x',''):run(budget=invalid,expected=1)
    child=subprocess.run([str(host),'--qualify-elf',str(temp/'missing.elf'),str(temp/'missing.json')],capture_output=True)
    checks+=1;assert child.returncode==1 and not (temp/'missing.json').exists()
    child=subprocess.run([str(host),'--qualify-elf',str(a.elf.resolve()),str(temp/'missing'/'out.json')],capture_output=True)
    checks+=1;assert child.returncode==1
print(f'QUALIFICATION REPORT {checks}/{checks} PASS (diagnostic checks, not SDK compatibility)')

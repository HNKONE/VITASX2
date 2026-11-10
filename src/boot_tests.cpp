// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,boot=0xbfc00000,eret=0x42000018;
u32 imm(unsigned op,unsigned rs,unsigned rt,int value) {return (op<<26)|(rs<<21)|(rt<<16)|u16(value);}
u32 cp0(bool write,unsigned rt,unsigned rd) {return (0x10u<<26)|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
const u32 ram_program[]={imm(9,0,2,0x2468),cp0(false,4,12),imm(0x2b,17,2,16),13};
void word(std::vector<u8>& bytes,unsigned at,u32 value) {for(unsigned i=0;i<4;++i)bytes[at+i]=u8(value>>(8*i));}
std::vector<u8> image() {
    std::vector<u8> bytes(Cpu::rom_size,0);
    // Read reset state into SPR, copy four instructions from ROM to RAM, then
    // return through ErrorEPC/ERET (ERL=1). No preloaded RAM program is required.
    const u32 code[]={imm(15,0,17,0x7000),cp0(false,8,12),imm(0x2b,17,8,0),
        cp0(false,9,16),imm(0x2b,17,9,4),(0x11u<<26)|(2u<<21)|(10u<<16)|(31u<<11),imm(0x2b,17,10,8),
        imm(15,0,11,0xbfc0),imm(13,11,11,0x100),imm(15,0,12,0x10),imm(9,0,13,4),
        imm(0x23,11,14,0),imm(0x2b,12,14,0),imm(9,11,11,4),imm(9,12,12,4),imm(9,13,13,-1),
        imm(5,13,0,-6),0,imm(15,0,15,0x10),cp0(true,15,30),eret,13};
    for(unsigned i=0;i<sizeof(code)/sizeof(code[0]);++i)word(bytes,i*4,code[i]);
    for(unsigned i=0;i<4;++i)word(bytes,0x100+i*4,ram_program[i]);
    return bytes;
}
u64 read(const Cpu& c,u32 address,unsigned bytes=4) {u64 v=0;c.read(address,bytes,v);return v;}
bool zero_cpu(const Cpu& c) {
    for(unsigned n=0;n<32;++n)if(c.GPR.r[n].UD[0] || c.GPR.r[n].UD[1] || c.fpr[n])return false;
    return !c.HI.UD[0] && !c.HI.UD[1] && !c.LO.UD[0] && !c.LO.UD[1] && !c.fpu_acc && !c.sa;
}
void ram_start(Cpu& c,u32 instruction) {
    c.reset(base);c.write(base,4,instruction);c.write(base+4,4,13);
}
}

bool prepare_boot_test(Cpu& c) {
    const auto bytes=image();
    return c.load_rom(bytes.data(),bytes.size()) && c.reset_boot();
}

bool verify_boot_test(const Cpu& c) {
    if(c.stop!=Stop::Break || !c.has_rom() || c.fault_pc!=base+12 || c.instructions!=46
        || c.GPR.r[2].UD[0]!=0x2468 || c.GPR.r[4].UD[0]!=0x70400000 || c.cp0.status!=0x70400000
        || c.cp0.error_epc!=base || c.cp0.epc || c.cp0.cause || c.cp0.bad_vaddr
        || c.fcr31!=0x01000001 || c.cp0_config()!=0x440 || c.intc_status() || c.intc_mask()
        || c.fpu_acc || c.exception.valid || c.exception_count || c.delay_slot)return false;
    const u32 expected[]={0x70400004,0x440,0x01000001,0,0x2468};
    for(unsigned i=0;i<5;++i)if(read(c,Cpu::scratch_base+i*4)!=expected[i])return false;
    for(unsigned i=0;i<4;++i)if(read(c,base+i*4)!=ram_program[i])return false;
    return true;
}

TestStats boot_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total;if(ok)++stats.passed;
        char line[180];std::snprintf(line,sizeof(line),"%s %03u BOOT %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.clear_rom();c.reset(base);c.cp0.status=0x12345678;c.fcr31=0x87654321;c.GPR.r[7].UD[1]=0xfeed;
    c.write(base,4,0x1234);c.instructions=7;
    check("Missing ROM rejects boot reset without mutation",!c.reset_boot() && c.pc==base && c.instructions==7
        && c.cp0.status==0x12345678 && c.fcr31==0x87654321 && c.GPR.r[7].UD[1]==0xfeed && read(c,base)==0x1234);
    bool prepared=prepare_boot_test(c);
    check("Boot entry, Status, FCR31 and vector mode defaults",prepared && c.pc==boot && c.next_pc==boot+4
        && c.cp0.status==0x70400004 && c.fcr31==0x01000001 && c.exception_mode==ExceptionMode::Vector
        && !c.instructions && !c.exception_count && !c.exception.valid && c.stop==Stop::Running);
    if(!prepared){emit(context,"Boot ROM allocation failed; remaining boot checks skipped");return stats;}
    c.GPR.r[1].UD[0]=1;c.GPR.r[31].UD[1]=2;c.HI.UD[1]=3;c.LO.UD[0]=4;c.fpr[31]=5;c.fpu_acc=6;c.sa=7;
    c.cp0.epc=8;c.cp0.error_epc=9;c.cp0.cause=10;c.cp0.bad_vaddr=11;c.delay_slot=true;
    c.write(base,4,~u32(0));c.write(Cpu::scratch_base+16,4,~u32(0));
    check("Boot reset clears CPU, RAM and scratchpad",c.reset_boot() && zero_cpu(c) && !c.cp0.epc && !c.cp0.error_epc
        && !c.cp0.cause && !c.cp0.bad_vaddr && !c.delay_slot && read(c,base)==0 && read(c,Cpu::scratch_base+16)==0);
    const u64 first=read(c,boot,8);
    check("Repeated boot reset retains immutable ROM",c.reset_boot() && read(c,boot,8)==first && c.has_rom() && !c.write(boot,4,0));
    bool config=true;
    for(unsigned rt: {0u,1u,31u}) {
        ram_start(c,cp0(false,rt,16));c.GPR.r[rt].UD[1]=rt ? 0x123456789abcdef0ULL : 0;
        config &= c.run(4)==Stop::Break && c.GPR.r[rt].UD[0]==(rt ? 0x440u : 0u)
            && c.GPR.r[rt].UD[1]==(rt ? 0x123456789abcdef0ULL : 0) && !c.exception_count;
    }
    check("MFC0 Config reads reset constant with r0/upper-half rules",config);
    bool config_write=true;
    for(unsigned rt: {0u,1u,31u}) {
        ram_start(c,cp0(true,rt,16));c.GPR.r[1].UD[0]=~u64(0);c.cp0.status=0x70400004;
        config_write &= c.run(4)==Stop::Break && c.cp0_config()==(rt==1 ? 0xfffff47fu : 0x440u)
            && c.cp0.status==0x70400004 && !c.exception_count;
    }
    check("MTC0 Config protects reset cache-size fields",config_write);
    check("ROM copies RAM program and ERET clears ERL",c.reset_boot() && c.run(64)==Stop::Break && verify_boot_test(c));
    bool budgets=c.reset_boot();unsigned steps=0;
    while(steps<64 && (c.stop==Stop::Running || c.stop==Stop::Budget)){c.run(1);++steps;}
    check("Single-step budgets span ROM loop, ERET and RAM",budgets && steps==46 && verify_boot_test(c));
    check("Zero budget preserves boot entry before full execution",c.reset_boot() && c.run(0)==Stop::Budget && c.pc==boot
        && !c.instructions && c.cp0.status==0x70400004 && c.run(46)==Stop::Break && verify_boot_test(c));
    c.write(base,4,0);c.write(Cpu::scratch_base+16,4,0);
    check("Repeated boot clears modified RAM and reruns ROM",c.reset_boot() && c.run(64)==Stop::Break && verify_boot_test(c));
    auto bad=image();word(bad,0,12);
    bool erl=c.load_rom(bad.data(),bad.size()) && c.reset_boot();
    erl &= c.run(1)==Stop::Unsupported && c.fault_pc==boot && c.cp0.status==0x70400004
        && c.exception.valid && !c.exception.dispatched && c.exception_count==1;
    check("ERL exception entry stays unsupported, never faked",erl);
    c.reset(base);
    check("Lab reset keeps its zero Status/FCR31 profile",c.has_rom() && c.pc==base && c.cp0.status==0
        && c.fcr31==0 && c.exception_mode==ExceptionMode::Stop && zero_cpu(c));
    bool controls=prepare_boot_test(c) && c.run(64)==Stop::Break && verify_boot_test(c);
    --c.instructions;controls &= !verify_boot_test(c);++c.instructions;
    c.fault_pc+=4;controls &= !verify_boot_test(c);c.fault_pc-=4;
    c.GPR.r[2].UD[0]^=1;controls &= !verify_boot_test(c);c.GPR.r[2].UD[0]^=1;
    c.cp0.status^=4;controls &= !verify_boot_test(c);c.cp0.status^=4;
    c.fcr31^=1;controls &= !verify_boot_test(c);c.fcr31^=1;
    c.write(Cpu::scratch_base+16,4,0);controls &= !verify_boot_test(c);c.write(Cpu::scratch_base+16,4,0x2468);
    c.write(base,4,0);controls &= !verify_boot_test(c);c.write(base,4,ram_program[0]);
    c.clear_rom();controls &= !verify_boot_test(c);
    check("Boot verifier rejects count, PC, flags, RAM and missing ROM",controls);
    return stats;
}
} // namespace vitasx2

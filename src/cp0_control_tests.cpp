// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,ei=0x42000038,di=0x42000039;
u32 cp(bool write,unsigned rt,unsigned rd=16){return (0x10u<<26)|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 expected_config(u32 v) {
    u32 result=0;
    for(unsigned bit=0;bit<32;++bit) {
        const bool on=bit==6 || bit==10 || ((bit<6 || bit>11) && ((v>>bit)&1));
        if(on)result|=u32(1)<<bit;
    }
    return result;
}
u64 signed_word(u32 v){return u64(s64(v)-((v>>31) ? 0x100000000LL : 0));}
void restart(Cpu& c,std::initializer_list<u32> code,u32 status=0) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;c.instructions=c.exception_count=0;
    c.exception={};c.exception_mode=ExceptionMode::Vector;c.cp0={};c.cp0.status=status;
    c.cp0.epc=0x12345678;c.cp0.error_epc=0x87654320;c.cp0.bad_vaddr=0x13579bdf;
    c.sa=0x123;c.fcr31=0xa583c078;c.fpu_acc=0xdeadbeef;
    std::memset(&c.GPR,0,sizeof(c.GPR));
    for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x123456789abcdef0ULL+n;c.GPR.r[n].UD[1]=0xfedcba9876543210ULL-n;}
    for(unsigned n=0;n<32;++n)c.fpr[n]=0x7fc12000+n;
    c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;
    unsigned at=base;for(u32 word:code){c.write(at,4,word);at+=4;}
}
bool unrelated(const Cpu& c) {
    if(c.cp0.epc!=0x12345678 || c.cp0.error_epc!=0x87654320 || c.cp0.bad_vaddr!=0x13579bdf
        || c.cp0.cause || c.exception.valid || c.exception_count || c.sa!=0x123
        || c.fcr31!=0xa583c078 || c.fpu_acc!=0xdeadbeef || c.HI.UD[0]!=1 || c.HI.UD[1]!=2 || c.LO.UD[0]!=3 || c.LO.UD[1]!=4)return false;
    for(unsigned n=0;n<32;++n)if(c.fpr[n]!=0x7fc12000+n)return false;
    return true;
}
bool config_case(Cpu& c,u64 input) {
    restart(c,{cp(true,1),cp(false,2),13});c.GPR.r[1].UD[0]=input;
    Gpr before[32];std::memcpy(before,c.GPR.r,sizeof(before));
    const u32 expected=expected_config(u32(input));
    if(c.run(4)!=Stop::Break || c.instructions!=3 || c.fault_pc!=base+8 || c.cp0_config()!=expected
        || c.GPR.r[2].UD[0]!=signed_word(expected) || c.cp0.status || !unrelated(c))return false;
    before[2].UD[0]=signed_word(expected);
    return !std::memcmp(before,c.GPR.r,sizeof(before));
}
bool control_case(Cpu& c,u32 code,u32 status,u32 expected) {
    restart(c,{code,13},status);const u32 config=c.cp0_config();
    Gpr before[32];std::memcpy(before,c.GPR.r,sizeof(before));
    return c.run(4)==Stop::Break && c.instructions==2 && c.fault_pc==base+4 && c.cp0.status==expected
        && c.cp0_config()==config && unrelated(c) && !std::memcmp(before,c.GPR.r,sizeof(before));
}
}

TestStats cp0_control_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok){
        ++stats.total;if(ok)++stats.passed;char line[180];
        std::snprintf(line,sizeof(line),"%s %03u CP0-CTL %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.clear_rom();c.reset(base);
    bool low=true;for(u32 v=0;v<65536 && low;++v)low &= config_case(c,0xdeadbeefa5a50000ULL|v);
    check("Config all 65536 low words / fixed cache-size bits",low);
    bool random_ok=true;u32 seed=0x160c5eed;
    for(unsigned n=0;n<1024 && random_ok;++n){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;random_ok &= config_case(c,0xcafebabe00000000ULL|seed);}
    for(u32 v:{0u,~u32(0),0xfc0u,0x80000000u,0x7fffffffu})random_ok &= config_case(c,v);
    check("Config random high bits, sign extension and ignored GPR high word",random_ok);
    restart(c,{cp(true,0),cp(false,0),13});
    bool aliases=c.run(4)==Stop::Break && c.cp0_config()==0x440 && !c.GPR.r[0].UD[0] && !c.GPR.r[0].UD[1];
    restart(c,{cp(true,1),cp(false,1),13});const u64 input=c.GPR.r[1].UD[0],upper=c.GPR.r[1].UD[1];
    aliases &= c.run(4)==Stop::Break && c.GPR.r[1].UD[0]==signed_word(expected_config(u32(input))) && c.GPR.r[1].UD[1]==upper;
    check("Config zero source/destination and repeated transfer register",aliases);
    bool reset=config_case(c,~u64(0));c.reset(base);reset &= c.cp0_config()==0x440;
    reset &= install_test_rom(c) && config_case(c,~u64(0)) && c.reset_boot() && c.cp0_config()==0x440;
    c.clear_rom();check("Both lab and boot reset restore Config 0x440",reset);
    for(u32 code:{ei,di}) {
        bool table=true;
        for(unsigned ksu=0;ksu<4;++ksu)for(unsigned overrides=0;overrides<8;++overrides)
            for(unsigned eie=0;eie<2;++eie)for(unsigned ie=0;ie<2;++ie) {
                const u32 status=0xa580a520u|(ksu<<3)|((overrides&1)<<17)|((overrides&2) ? 2u : 0)|((overrides&4) ? 4u : 0)|(eie<<16)|ie;
                const bool allowed=ksu==0 || overrides!=0;
                const u32 expected=allowed ? (code==ei ? status|0x10000u : status&~0x10000u) : status;
                table &= control_case(c,code,status,expected);
            }
        check(code==ei ? "EI all KSU/EDI/EXL/ERL/EIE/IE combinations" : "DI all KSU/EDI/EXL/ERL/EIE/IE combinations",table);
    }
    bool denied=true;
    for(u32 status:{8u,16u,24u,0x10008u,0x10010u,0x10018u})for(u32 code:{ei,di})denied &= control_case(c,code,status,status);
    check("Non-kernel EI/DI are no-ops without override bits",denied);
    check("EIE changes independently of the IE bit",control_case(c,ei,0,0x10000) && control_case(c,di,0x10001,1));
    bool malformed=true;
    for(u32 code:{ei,di})for(unsigned bit=6;bit<25;++bit) {
        restart(c,{code|(1u<<bit),13},0x70410004);const u32 cfg=c.cp0_config();
        malformed &= c.run(4)==Stop::Unsupported && c.instructions==1 && c.cp0.status==0x70410004 && c.cp0_config()==cfg && unrelated(c);
    }
    check("Noncanonical EI/DI encodings stop before state changes",malformed);
    bool selectors=true;
    for(bool write:{false,true})for(unsigned bit=0;bit<11;++bit) {
        restart(c,{cp(write,1)|(1u<<bit),13});const u32 cfg=c.cp0_config();
        selectors &= c.run(4)==Stop::Unsupported && c.instructions==1 && c.cp0_config()==cfg && unrelated(c);
    }
    check("Malformed Config selectors reject before any write",selectors);
    bool delay=true;
    for(u32 code:{ei,di}) {
        restart(c,{imm(4,0,0,2),code,0xffffffffu,13},code==ei ? 0 : 0x10000);
        delay &= c.run(1)==Stop::Budget && c.delay_slot && c.run(1)==Stop::Budget && c.pc==base+12
            && c.cp0.status==(code==ei ? 0x10000u : 0u) && c.run(1)==Stop::Break && c.instructions==3;
    }
    check("EI/DI delay slots work across single-instruction budgets",delay);
    bool annul=true;
    for(u32 code:{ei,di,cp(true,1)}) {
        restart(c,{imm(0x15,0,0,1),code,13},code==di ? 0x10000 : 0);const u32 old=c.cp0.status,cfg=c.cp0_config();
        annul &= c.run(4)==Stop::Break && c.instructions==2 && c.cp0.status==old && c.cp0_config()==cfg;
    }
    check("Untaken likely branches annul Config and EI/DI effects",annul);
    restart(c,{imm(4,0,0,2),cp(true,1),0xffffffffu,cp(false,2),13});c.GPR.r[1].UD[0]=~u64(0);
    check("Config written in delay slot is read at branch target",c.run(8)==Stop::Break && c.instructions==4
        && c.cp0_config()==0xfffff47f && c.GPR.r[2].UD[0]==0xfffffffffffff47fULL && !c.exception_count);
    restart(c,{12,imm(9,0,2,42),13},0x11);const u32 handler[]={ei,di,cp(false,26,14),imm(9,26,26,4),cp(true,26,14),0x42000018};
    for(unsigned i=0;i<6;++i)c.write(0x80000180+4*i,4,handler[i]);
    bool handled=c.run(1)==Stop::Budget && c.pc==0x80000180 && c.cp0.status==0x13;
    handled &= c.run(1)==Stop::Budget && c.cp0.status==0x10013 && c.run(1)==Stop::Budget && c.cp0.status==0x13;
    handled &= c.run(16)==Stop::Break && c.instructions==9 && c.GPR.r[2].UD[0]==42 && c.cp0.status==0x11
        && c.exception_count==1 && c.exception.dispatched && c.exception.cause==0x20 && c.cp0.epc==base+4;
    check("EI/DI inside exception handler preserve ERET recovery",handled);
    return stats;
}
} // namespace vitasx2

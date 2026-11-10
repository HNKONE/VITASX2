// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,vector=0x80000200,enabled=0x10401;
constexpr u32 stat=Cpu::intc_stat_address,mask=Cpu::intc_mask_address,eret=0x42000018;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 cp(bool write,unsigned rt,unsigned rd){return (0x10u<<26)|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
void words(Cpu& c,u32 at,std::initializer_list<u32> code){for(u32 v:code){c.write(at,4,v);at+=4;}}
void clear(Cpu& c){c.write(stat,4,~u32(0));c.write(mask,4,c.intc_mask());}
void restart(Cpu& c,std::initializer_list<u32> code,u32 status=enabled,ExceptionMode mode=ExceptionMode::Vector) {
    clear(c);c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;
    c.instructions=c.exception_count=0;c.exception={};c.cp0={};c.cp0.status=status;c.cp0.bad_vaddr=0x12345678;
    c.exception_mode=mode;c.fcr31=c.fpu_acc=c.sa=0;
    std::memset(&c.GPR,0,sizeof(c.GPR));std::memset(c.fpr,0,sizeof(c.fpr));
    c.GPR.r[1].UD[0]=stat;c.GPR.r[3].UD[0]=4;
    words(c,base,code);words(c,vector,{imm(0x2b,1,3,0),eret});
}
void pending(Cpu& c){c.request_intc(2);c.write(mask,4,4);}
bool event(const Cpu& c,u32 epc,u32 cause=0x400,u32 target=vector) {
    return c.exception.valid && c.exception.dispatched && c.exception.cause==cause && c.exception.epc==epc
        && c.exception.vector==target && !c.exception.bad_vaddr && c.cp0.epc==epc && c.cp0.cause==cause
        && c.cp0.bad_vaddr==0x12345678;
}
void put(std::vector<u8>& b,unsigned at,u32 v){for(unsigned i=0;i<4;++i)b[at+i]=u8(v>>(8*i));}
std::vector<u8> elf() {
    std::vector<u8> b(0x104,0);const u8 id[]={0x7f,'E','L','F',1,1,1};std::memcpy(b.data(),id,sizeof(id));
    b[16]=2;b[18]=8;put(b,20,1);put(b,24,base);put(b,28,52);b[40]=52;b[42]=32;b[44]=1;
    put(b,52,1);put(b,56,0x100);put(b,60,base);put(b,68,4);put(b,72,4);put(b,76,5);put(b,80,4);put(b,0x100,13);return b;
}
std::vector<u64> state(const Cpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,c.exception_count,
        u64(c.stop),u64(c.exception_mode),c.delay_slot,c.sa,c.fpu_acc,c.fcr31,c.cp0.status,c.cp0.cause,c.cp0.epc,
        c.cp0.error_epc,c.cp0.bad_vaddr,c.cp0_config(),c.intc_status(),c.intc_mask(),c.intc_pending(),c.has_rom(),
        c.exception.valid,c.exception.dispatched,c.exception.cause,c.exception.epc,c.exception.bad_vaddr,c.exception.vector};
    for(unsigned i=0;i<32;++i){v.push_back(c.GPR.r[i].UD[0]);v.push_back(c.GPR.r[i].UD[1]);v.push_back(c.fpr[i]);}
    for(const Gpr* g:{&c.HI,&c.LO}){v.push_back(g->UD[0]);v.push_back(g->UD[1]);}
    for(unsigned i=0;i<8;++i){u64 x=0;c.read(Cpu::scratch_base+8*i,8,x);v.push_back(x);c.read(base+0x100+8*i,8,x);v.push_back(x);}
    return v;
}
void differential_setup(Cpu& c,unsigned scenario,bool diagnostic) {
    switch(scenario) {
    case 0:
        restart(c,{imm(9,2,2,1),imm(9,4,4,-1),imm(5,4,0,-3),0,13});c.GPR.r[4].UD[0]=5;break;
    case 1:
        restart(c,{imm(0x2b,1,3,16),imm(9,0,2,42),13},enabled,diagnostic ? ExceptionMode::Stop : ExceptionMode::Vector);
        c.request_intc(2);break;
    case 2:
        restart(c,{imm(0x2b,1,0,16),imm(0x2b,1,3,16),imm(0x2b,17,3,0),13});c.request_intc(2);break;
    case 3:
        restart(c,{imm(4,0,0,2),imm(0x2b,1,3,16),0xffffffffu,imm(9,0,2,42),13});c.request_intc(2);break;
    case 4:
        restart(c,{imm(0x39,1,2,16),imm(0x2b,17,3,0),13});c.GPR.r[1].UD[0]=0xb000f000;c.fpr[2]=4;c.request_intc(2);break;
    case 5:
        restart(c,{imm(0x15,0,0,1),imm(0x2b,1,3,16),imm(0x2b,1,3,16),imm(9,0,2,42),13});c.request_intc(2);break;
    case 6:
        restart(c,{0x42000038,imm(9,0,2,42),13},0x401);pending(c);break;
    case 7:
        restart(c,{imm(4,0,0,-1),0});c.write(mask,4,4);break;
    case 8:
        restart(c,{imm(4,0,0,2),imm(0x28,1,3,16),0xffffffffu,imm(9,0,2,42),13});c.request_intc(2);break;
    default:
        restart(c,{imm(0x29,1,3,18),imm(0x29,1,3,16),imm(0x2b,17,3,0),13});c.request_intc(2);break;
    }
    c.GPR.r[17].UD[0]=Cpu::scratch_base;c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;
    for(unsigned i=0;i<8;++i){c.write(Cpu::scratch_base+8*i,8,0x123456789abcdef0ULL+i);c.write(base+0x100+8*i,8,0xfedcba9876543210ULL-i);}
}
// The pre-optimization bounded driver: one public step for each work unit.
// Compare against it with one CPU instance so Vita never needs a second 32 MiB RAM.
void reference_work(Cpu& c,unsigned budget) {
    if(c.stop==Stop::Budget)c.stop=Stop::Running;
    for(unsigned i=0;i<budget && c.stop==Stop::Running;++i)c.step();
    if(c.stop==Stop::Running){c.stop=Stop::Budget;c.fault_pc=c.pc;c.fault_address=0;}
}
bool differential(Cpu& c,unsigned scenario) {
    for(unsigned budget=0;budget<=24;++budget) {
        differential_setup(c,scenario,budget&1);
        std::vector<std::vector<u64>> expected;
        for(unsigned chunk=0;chunk<12;++chunk) {
            if(scenario==7 && (chunk==1 || chunk==5))c.request_intc(2);
            reference_work(c,budget);expected.push_back(state(c));
            if(c.stop!=Stop::Running && c.stop!=Stop::Budget)break;
        }
        differential_setup(c,scenario,budget&1);
        for(unsigned chunk=0;chunk<expected.size();++chunk) {
            if(scenario==7 && (chunk==1 || chunk==5))c.request_intc(2);
            c.run(budget);
            if(state(c)!=expected[chunk])return false;
        }
    }
    return true;
}
}

TestStats interrupt_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;auto check=[&](const char* name,bool ok){
        ++stats.total;if(ok)++stats.passed;char line[180];
        std::snprintf(line,sizeof(line),"%s %03u IRQ %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.clear_rom();c.reset(base);
    bool gates=true;
    for(unsigned bits=0;bits<32;++bits)for(unsigned ksu=0;ksu<4;++ksu)for(bool bev:{false,true}) {
        const u32 status=0x20000000u | (ksu<<3) | ((bits&1) ? 1u : 0) | ((bits&2) ? 0x10000u : 0)
            | ((bits&4) ? 0x400u : 0) | ((bits&8) ? 2u : 0) | ((bits&16) ? 4u : 0) | (bev ? Cpu::status_bev : 0);
        restart(c,{imm(9,0,2,42),13},status,ExceptionMode::Stop);c.cp0.cause=0x87654321;c.cp0.epc=0x76543210;pending(c);
        const bool accept=bits==7;
        const Stop result=c.run(1);
        if(accept)gates &= result==Stop::Exception && !c.instructions && c.exception_count==1 && c.cp0.status==(status|2)
            && c.cp0.cause==0x400 && c.cp0.epc==base && c.exception.vector==(bev ? 0xbfc00400u : vector);
        else gates &= result==Stop::Budget && c.instructions==1 && c.GPR.r[2].UD[0]==42 && !c.exception_count
            && c.cp0.status==status && c.cp0.cause==0x87654321 && c.cp0.epc==0x76543210;
        gates &= c.intc_status()==4 && c.intc_mask()==4 && c.cp0.bad_vaddr==0x12345678;
    }
    check("All IE/EIE/IM2/EXL/ERL gates, KSU modes and BEV choices",gates);

    bool absent=true;
    for(unsigned which=0;which<4;++which) {
        restart(c,{imm(9,0,2,42),13});
        if(which&1)c.request_intc(which==3 ? 31 : 2);
        if(which&2)c.write(mask,4,4);
        absent &= c.run(4)==Stop::Break && c.instructions==2 && c.GPR.r[2].UD[0]==42 && !c.exception_count && !c.cp0.cause;
    }
    check("No delivery without overlapping STAT/MASK low bits",absent);

    bool transitions=true;
    for(unsigned which=0;which<4;++which) {
        restart(c,{imm(9,0,2,42),13});pending(c);
        if(which==0)c.write(0xb000f000,4,4);
        if(which==1)c.write(0x9000f010,4,4);
        if(which==2){c.write(stat,4,4);c.request_intc(31);}
        if(which==3){c.write(mask,4,4);c.request_intc(2);}
        transitions &= c.run(4)==Stop::Break && !c.exception_count && c.GPR.r[2].UD[0]==42;
    }
    restart(c,{13});c.write(mask,4,4);c.request_intc(2);
    transitions &= !c.request_intc(32) && c.run(1)==Stop::Budget && event(c,base) && !c.instructions;
    check("Cached raw line follows clear/toggle/alias and request ordering",transitions);

    restart(c,{imm(9,0,2,42),13},enabled,ExceptionMode::Stop);pending(c);
    c.GPR.r[7].UD[0]=0x123456789abcdef0ULL;c.GPR.r[7].UD[1]=~u64(0);c.fpr[5]=0x7fc12345;
    c.HI.UD[0]=123;c.LO.UD[1]=456;c.fcr31=0xa583c078;c.fpu_acc=0xdeadbeef;c.sa=7;
    check("Diagnostic entry counts no instruction and preserves unrelated state",c.run(1)==Stop::Exception && !c.instructions
        && c.pc==base && c.next_pc==base+4 && !c.code && c.fault_pc==base && !c.fault_address
        && c.cp0.cause==0x400 && c.cp0.epc==base && c.cp0.status==(enabled|2) && !c.exception.dispatched
        && c.intc_status()==4 && c.intc_mask()==4 && c.GPR.r[7].UD[0]==0x123456789abcdef0ULL && c.GPR.r[7].UD[1]==~u64(0)
        && c.fpr[5]==0x7fc12345 && c.HI.UD[0]==123 && c.LO.UD[1]==456 && c.fcr31==0xa583c078 && c.fpu_acc==0xdeadbeef && c.sa==7);

    restart(c,{13});pending(c);words(c,vector,{13});words(c,0x80000180,{imm(9,0,2,99),13});
    bool vectored=c.run(1)==Stop::Budget && c.pc==vector && c.next_pc==vector+4 && !c.instructions && event(c,base)
        && c.cp0.status==(enabled|2) && c.intc_status()==4;
    vectored &= c.run(1)==Stop::Break && c.instructions==1 && c.fault_pc==vector && !c.GPR.r[2].UD[0] && c.exception_count==1;
    check("INTC enters 80000200 rather than the general exception vector",vectored);

    restart(c,{imm(9,0,2,42),13},enabled|Cpu::status_bev);pending(c);
    std::vector<u8> image(Cpu::rom_size,0);put(image,0x400,imm(0x2b,1,3,0));put(image,0x404,eret);
    bool rom=c.load_rom(image.data(),image.size()) && c.run(1)==Stop::Budget && c.pc==0xbfc00400 && event(c,base,0x400,0xbfc00400);
    rom &= c.run(8)==Stop::Break && c.instructions==4 && c.GPR.r[2].UD[0]==42 && c.cp0.status==(enabled|Cpu::status_bev)
        && !c.intc_status() && c.cp0.cause==0x400 && c.exception_count==1;c.clear_rom();
    check("BEV selects BFC00400; original ROM handler acknowledges and returns",rom);

    restart(c,{13},enabled|Cpu::status_bev);pending(c);
    check("Missing BEV ROM stops on fetch after recording the IRQ once",c.run(1)==Stop::Budget && event(c,base,0x400,0xbfc00400)
        && c.run(1)==Stop::AddressError && c.fault_pc==0xbfc00400 && !c.instructions && c.exception_count==1 && c.cp0.cause==0x400);

    restart(c,{imm(9,0,2,42),13});pending(c);
    check("W1C acknowledgement and ERET resume the interrupted instruction",c.run(8)==Stop::Break && c.instructions==4
        && c.GPR.r[2].UD[0]==42 && event(c,base) && c.exception_count==1 && c.cp0.status==enabled
        && !c.intc_status() && c.intc_mask()==4 && !c.intc_pending());

    restart(c,{13});pending(c);words(c,vector,{eret});
    check("Unacknowledged level retriggers after ERET within the work budget",c.run(8)==Stop::Budget && c.instructions==4
        && c.exception_count==4 && c.pc==base && c.cp0.status==enabled && c.intc_pending() && event(c,base));

    restart(c,{0x42000038,imm(9,0,2,42),13},0x401);pending(c);
    bool eidi=c.run(1)==Stop::Budget && c.instructions==1 && c.cp0.status==enabled && !c.exception_count
        && c.run(1)==Stop::Budget && !c.GPR.r[2].UD[0] && event(c,base+4)
        && c.run(8)==Stop::Break && c.instructions==5 && c.GPR.r[2].UD[0]==42 && c.exception_count==1;
    restart(c,{0x42000039,imm(9,0,2,42),13});eidi &= c.run(1)==Stop::Budget && c.cp0.status==0x401;pending(c);
    eidi &= c.run(4)==Stop::Break && c.GPR.r[2].UD[0]==42 && !c.exception_count && c.intc_pending();
    check("EI enables the next boundary; DI suppresses later requests",eidi);

    restart(c,{cp(true,4,12),imm(9,0,2,42),13},0);pending(c);c.GPR.r[4].UD[0]=enabled;
    check("MTC0 Status enables delivery before the following instruction",c.run(1)==Stop::Budget && !c.exception_count
        && c.run(1)==Stop::Budget && event(c,base+4) && c.instructions==1 && !c.GPR.r[2].UD[0]
        && c.run(8)==Stop::Break && c.instructions==5 && c.GPR.r[2].UD[0]==42);

    restart(c,{imm(0x2b,1,3,16),imm(9,0,2,42),13});c.request_intc(2);
    bool commands=c.run(1)==Stop::Budget && c.intc_pending() && c.run(1)==Stop::Budget && event(c,base+4)
        && c.run(8)==Stop::Break && c.instructions==5 && c.GPR.r[2].UD[0]==42;
    restart(c,{imm(0x2b,1,3,0),cp(true,4,12),13},0);pending(c);c.GPR.r[4].UD[0]=enabled;
    commands &= c.run(8)==Stop::Break && c.instructions==3 && !c.exception_count && !c.intc_pending();
    check("Guest MASK activation and masked STAT acknowledgement update delivery",commands);

    restart(c,{imm(4,0,0,2),imm(9,0,7,7),0xffffffffu,imm(9,0,2,42),13});c.write(mask,4,4);
    bool delay=c.run(1)==Stop::Budget && c.delay_slot && c.instructions==1;c.request_intc(2);
    delay &= c.run(1)==Stop::Budget && event(c,base,0x80000400) && !c.delay_slot && c.instructions==1 && !c.GPR.r[7].UD[0];
    delay &= c.run(12)==Stop::Break && c.instructions==7 && c.GPR.r[7].UD[0]==7 && c.GPR.r[2].UD[0]==42
        && c.exception_count==1 && c.cp0.epc==base && c.cp0.cause==0x80000400 && !c.intc_pending();
    check("IRQ before delay slot records BD/EPC; ERET replays the branch",delay);

    restart(c,{imm(4,0,0,2),0x42000038,0xffffffffu,imm(9,0,2,42),13},0x401);pending(c);
    check("EI in a completed delay slot delivers at the branch target without BD",c.run(2)==Stop::Budget && c.pc==base+12
        && !c.delay_slot && c.run(1)==Stop::Budget && event(c,base+12) && c.instructions==2
        && c.run(8)==Stop::Break && c.instructions==6 && c.GPR.r[2].UD[0]==42 && c.exception_count==1);

    restart(c,{imm(0x15,0,0,1),0x42000038,13},0x401);pending(c);
    bool annul=c.run(4)==Stop::Break && c.instructions==2 && c.cp0.status==0x401 && !c.exception_count && c.intc_pending();
    restart(c,{imm(0x15,0,0,1),imm(0x2b,1,3,16),13});c.request_intc(2);
    annul &= c.run(4)==Stop::Break && c.instructions==2 && !c.exception_count && !c.intc_mask();
    check("Likely annulment skips EI and MASK stores without scheduling an IRQ",annul);

    restart(c,{13});pending(c);c.pc=0x10010000;c.next_pc=c.pc+4;
    check("Boundary IRQ precedes an unmapped fetch; ERET exposes the fetch error",c.run(1)==Stop::Budget && event(c,0x10010000)
        && c.run(8)==Stop::AddressError && c.instructions==2 && c.exception_count==1 && c.fault_pc==0x10010000 && c.cp0.status==enabled);

    restart(c,{13});pending(c);bool budgets=c.run(0)==Stop::Budget && !c.exception_count && !c.instructions && c.pc==base && c.intc_pending();
    budgets &= c.run(1)==Stop::Budget && event(c,base) && !c.instructions;
    restart(c,{13});pending(c);c.stop=Stop::Cancelled;
    budgets &= !c.step() && c.run(8)==Stop::Cancelled && !c.exception_count && !c.instructions && c.intc_pending();
    check("Zero budget and stopped CPU never accept an interrupt",budgets);

    restart(c,{13});pending(c);c.reset(base);words(c,base,{13});c.cp0.status=enabled;
    bool resets=c.run(2)==Stop::Break && !c.exception_count && !c.intc_pending();
    resets &= c.load_rom(image.data(),image.size());pending(c);resets &= c.reset_boot() && !c.intc_status() && !c.intc_mask();
    c.pc=base;c.next_pc=base+4;c.cp0.status=enabled;words(c,base,{13});resets &= c.run(2)==Stop::Break && !c.exception_count;
    restart(c,{13});pending(c);std::string error;resets &= load_elf(c,elf(),error) && !c.intc_pending() && !c.has_rom();c.cp0.status=enabled;
    resets &= c.run(2)==Stop::Break && !c.exception_count && !c.intc_status() && !c.intc_mask();
    check("Lab/boot/ELF resets clear the cached line with controller state",resets);
    const char* differential_names[]={
        "Fast run vs public step: no-line branches and every budget 0..24",
        "Fast run vs public step: MASK activation, vector/diagnostic entry",
        "Fast run vs public step: zero MASK store, activation and RAM effects",
        "Fast run vs public step: activation inside a taken delay slot",
        "Fast run vs public step: SWC1 activation through KSEG1",
        "Fast run vs public step: likely annulment before activation",
        "Fast run vs public step: pending line, EI, acknowledgement and ERET",
        "Fast run vs public step: host requests between budget chunks",
        "Fast run vs public step: SB MASK activation in a delay slot",
        "Fast run vs public step: ignored high SH and low SH activation"};
    for(unsigned scenario=0;scenario<10;++scenario)check(differential_names[scenario],differential(c,scenario));
    clear(c);c.clear_rom();return stats;
}
} // namespace vitasx2

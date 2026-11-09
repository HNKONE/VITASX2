// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000;
struct WordMacVector { u32 a,b,h,l,add_lo,add_hi0,add_hi1,sub_lo,sub_hi; };
#include "word_mac_vectors.inc"
u32 encode(bool sub,unsigned rs=1,unsigned rt=2,unsigned rd=3) {
    return (0x1cu<<26)|(rs<<21)|(rt<<16)|(rd<<11)|(sub ? 4u<<6 : 0)|9u;
}
u32 word(const Gpr& g,unsigned n) {
    u32 v=0;for(unsigned i=0;i<4;++i)v|=u32(g.UC[n*4+i])<<(8*i);return v;
}
void put(Gpr& g,unsigned n,u32 v) {for(unsigned i=0;i<4;++i)g.UC[n*4+i]=u8(v>>(8*i));}
void extend(Gpr& g,unsigned bank,u32 v) {put(g,bank*2,v);put(g,bank*2+1,v>>31 ? 0xffffffffu : 0);}
bool same(const Gpr& a,const Gpr& b) {return !std::memcmp(a.UC,b.UC,16);}
const WordMacVector& directed(unsigned n) {return word_mac_vectors[932+n];}
void prepare(Cpu& c,bool sub,const WordMacVector& v,unsigned rs=1,unsigned rt=2,unsigned rd=3) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;
    c.instructions=c.exception_count=0;c.exception={};c.exception_mode=ExceptionMode::Vector;
    c.cp0={};c.cp0.status=Cpu::status_bev;c.cp0.epc=0x12345678;c.sa=0xffffffffu;
    std::memset(&c.GPR,0,sizeof(c.GPR));
    for(unsigned n=1;n<32;++n)for(unsigned i=0;i<16;++i)c.GPR.r[n].UC[i]=u8(n*13+i*7);
    for(unsigned bank=0;bank<2;++bank) {
        put(c.GPR.r[1],2*bank,v.a);put(c.GPR.r[2],2*bank,v.b);
        put(c.HI,2*bank,v.h);put(c.LO,2*bank,v.l);
        put(c.HI,2*bank+1,0x12345678u+bank);put(c.LO,2*bank+1,0x87654321u-bank);
    }
    c.fcr31=0xa583c07b;c.fpu_acc=0xdeadbeef;
    for(unsigned n=0;n<32;++n)c.fpr[n]=0x41300000+n;
    c.write(base,4,encode(sub,rs,rt,rd));c.write(base+4,4,13);
}
bool execute(Cpu& c,bool sub,const WordMacVector& v,unsigned rs=1,unsigned rt=2,unsigned rd=3) {
    prepare(c,sub,v,rs,rt,rd);
    Gpr before[32];std::memcpy(before,c.GPR.r,sizeof(before));
    Gpr hi{},lo{},dst{};
    for(unsigned bank=0;bank<2;++bank) {
        const u32 l=sub ? v.sub_lo : v.add_lo,h=sub ? v.sub_hi : bank ? v.add_hi1 : v.add_hi0;
        extend(hi,bank,h);extend(lo,bank,l);put(dst,2*bank,l);put(dst,2*bank+1,h);
    }
    if(c.run(4)!=Stop::Break || c.instructions!=2 || c.fault_pc!=base+4 || c.sa!=0xffffffffu
        || c.exception.valid || c.exception_count || c.cp0.status!=Cpu::status_bev || c.cp0.epc!=0x12345678
        || c.fcr31!=0xa583c07b || c.fpu_acc!=0xdeadbeef || !same(c.HI,hi) || !same(c.LO,lo))return false;
    for(unsigned n=0;n<32;++n)if(!same(c.GPR.r[n],n==rd && rd ? dst : before[n]) || c.fpr[n]!=0x41300000+n)return false;
    return true;
}
bool delay_case(Cpu& c,bool sub) {
    const auto& v=directed(9);prepare(c,sub,v);
    c.write(base,4,(4u<<26)|2u);c.write(base+4,4,encode(sub));
    c.write(base+8,4,0xffffffffu);c.write(base+12,4,13);
    bool ok=c.run(1)==Stop::Budget && c.delay_slot;
    ok &= c.run(1)==Stop::Budget && c.pc==base+12;
    for(unsigned bank=0;bank<2;++bank)ok &= word(c.LO,bank*2)==(sub ? v.sub_lo : v.add_lo)
        && word(c.HI,bank*2)==(sub ? v.sub_hi : bank ? v.add_hi1 : v.add_hi0);
    return ok && c.run(1)==Stop::Break && c.instructions==3 && !c.exception_count;
}
}

TestStats mmi_word_mac_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total;if(ok)++stats.passed;
        char line[180];std::snprintf(line,sizeof(line),"%s %03u MMI-W %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.reset(base);
    for(unsigned sub=0;sub<2;++sub) {
        bool ok=true;unsigned index=0;
        for(const auto& v:word_mac_vectors) {
            for(unsigned rd: {0u,1u,2u,3u})if(!execute(c,sub,v,1,2,rd)){ok=false;break;}
            if(!ok){char line[100];std::snprintf(line,sizeof(line),"Word MAC mismatch sub=%u vector=%u",sub,index);emit(context,line);break;}
            ++index;
        }
        check(sub ? "PMSUBW 944 exact integer vectors / aliases" : "PMADDW 944 exact integer vectors / aliases",ok);
    }
    check("PMADDW low-word wrap does not carry into HI",execute(c,false,directed(0)) && c.LO.UD[0]==0 && c.HI.UD[0]==0);
    check("PMSUBW low-word borrow does not decrement HI",execute(c,true,directed(1)) && c.LO.UD[0]==~u64(0) && c.HI.UD[0]==0);
    check("PMADDW correction affects only lower bank",execute(c,false,directed(2)) && c.HI.UD[0]==1 && c.HI.UD[1]==0);
    check("PMADDW equal operands suppress correction",execute(c,false,directed(3)) && c.HI.UD[0]==c.HI.UD[1]);
    check("PMADDW correction depends on operand order",execute(c,false,directed(4)) && c.HI.UD[0]==0 && c.HI.UD[1]==0);
    check("PMADDW negative quotient truncates toward zero",execute(c,false,directed(5)) && c.HI.UD[0]==0 && c.LO.UD[0]==~u64(0));
    check("PMSUBW negative quotient truncates toward zero",execute(c,true,directed(9)) && c.HI.UD[0]==0 && c.LO.UD[0]==u64(-2LL));
    bool wide=true;
    for(unsigned n: {7u,8u})for(bool sub: {false,true})wide &= execute(c,sub,directed(n));
    check("High intermediates wrap across signed 64-bit limits",wide);
    check("r0 destination still updates both HI/LO banks",execute(c,false,directed(2),1,2,0) && execute(c,true,directed(7),1,2,0));
    bool sources=true;
    for(bool sub: {false,true})sources &= execute(c,sub,directed(10),0,2,3) && execute(c,sub,directed(11),1,0,3)
        && execute(c,sub,directed(3),1,1,1);
    check("Zero/repeated sources ignore odd input words",sources);
    check("PMADDW branch delay survives single-step budgets",delay_case(c,false));
    check("PMSUBW branch delay survives single-step budgets",delay_case(c,true));
    prepare(c,false,directed(9));c.write(base,4,encode(false,1,2,1));
    c.write(base+4,4,encode(true));c.write(base+8,4,13);
    bool chain=c.run(1)==Stop::Budget && c.GPR.r[1].UL[0]==2 && c.GPR.r[1].UL[2]==2;
    chain &= c.run(4)==Stop::Break && c.instructions==3 && c.LO.UD[0]==u64(-2LL) && c.LO.UD[1]==u64(-2LL)
        && c.HI.UD[0]==0 && c.HI.UD[1]==0;
    check("PMADDW alias feeds following PMSUBW",chain);
    bool annul=true;
    for(bool sub: {false,true}) {
        prepare(c,sub,directed(7));const Gpr hi=c.HI,lo=c.LO,dst=c.GPR.r[3];
        c.write(base,4,(0x15u<<26)|1u);c.write(base+4,4,encode(sub));c.write(base+8,4,13);
        annul &= c.run(4)==Stop::Break && c.instructions==2 && same(c.HI,hi) && same(c.LO,lo) && same(c.GPR.r[3],dst);
    }
    check("Untaken likely branch annuls accumulator writes",annul);
    return stats;
}
} // namespace vitasx2

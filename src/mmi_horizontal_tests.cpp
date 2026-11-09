// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000;
u32 encode(unsigned op,unsigned rs=1,unsigned rt=2,unsigned rd=3) {
    return (0x1cu<<26)|(rs<<21)|(rt<<16)|(rd<<11)|((op==0 ? 17u : op==1 ? 21u : 27u)<<6)|(op==2 ? 0x28u : 9u);
}
u32 word(const Gpr& g,unsigned n) {
    u32 value=0;for(unsigned i=0;i<4;++i)value |= u32(g.UC[n*4+i])<<(8*i);return value;
}
void put_word(Gpr& g,unsigned n,u32 value) { for(unsigned i=0;i<4;++i)g.UC[n*4+i]=u8(value>>(8*i)); }
void put_half(Gpr& g,unsigned n,u32 value) {g.UC[n*2]=u8(value);g.UC[n*2+1]=u8(value>>8);}
s64 half(const Gpr& g,unsigned n) {
    const u32 value=g.UC[n*2]|(u32(g.UC[n*2+1])<<8);
    return s64(value)-((value&0x8000) ? 65536 : 0);
}
bool same(const Gpr& a,const Gpr& b) {return std::memcmp(a.UC,b.UC,16)==0;}
u32 random(u32& seed) {seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
void restart(Cpu& c,u32 code,u32 sa) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;
    c.instructions=c.exception_count=0;c.exception={};c.cp0={};c.exception_mode=ExceptionMode::Vector;
    c.cp0.status=Cpu::status_bev;c.cp0.epc=0x12345678;c.sa=sa;
    std::memset(&c.GPR,0,sizeof(c.GPR));
    c.HI.UD[0]=0x123456789abcdef0ULL;c.HI.UD[1]=0xfedcba9876543210ULL;
    c.LO.UD[0]=0x13579bdf2468ace0ULL;c.LO.UD[1]=0x0123456789abcdefULL;
    c.fpu_acc=0xdeadbeef;c.fcr31=0xa583c07b;
    for(unsigned n=0;n<32;++n)c.fpr[n]=0x41300000+n;
    c.write(base,4,code);c.write(base+4,4,13);
}
Gpr shifted(const Gpr& a,const Gpr& b,unsigned sa) {
    Gpr result{};
    for(unsigned n=0;n<16;++n)result.UC[n]=n+sa<16 ? b.UC[n+sa] : a.UC[n+sa-16];
    return result;
}
void horizontal(unsigned op,const Gpr& a,const Gpr& b,Gpr& dst,Gpr& hi,Gpr& lo) {
    for(unsigned pair=0;pair<4;++pair) {
        const s64 even=half(a,2*pair)*half(b,2*pair),odd=half(a,2*pair+1)*half(b,2*pair+1);
        const u32 sum=u32(op==0 ? even+odd : odd-even);
        Gpr& target=pair&1 ? hi : lo;const unsigned index=2*(pair/2);
        put_word(target,index,sum);put_word(target,index+1,op==0 ? u32(odd) : ~u32(odd));put_word(dst,pair,sum);
    }
}
bool run_case(Cpu& c,unsigned op,const Gpr& a,const Gpr& b,u32 sa,unsigned rs=1,unsigned rt=2,unsigned rd=3) {
    restart(c,encode(op,rs,rt,rd),sa);c.GPR.r[1]=a;c.GPR.r[2]=b;
    for(unsigned n=0;n<16;++n)c.GPR.r[3].UC[n]=u8(0x91+n*7);
    Gpr before[32];std::memcpy(before,c.GPR.r,sizeof(before));
    Gpr dst=before[rd],hi=c.HI,lo=c.LO;
    if(op==2)dst=shifted(before[rs],before[rt],sa);
    else horizontal(op,before[rs],before[rt],dst,hi,lo);
    if(c.run(4)!=Stop::Break || c.fault_pc!=base+4 || c.instructions!=2 || c.sa!=sa || !same(c.HI,hi) || !same(c.LO,lo)
        || c.fpu_acc!=0xdeadbeef || c.fcr31!=0xa583c07b || c.exception.valid || c.exception_count
        || c.cp0.status!=Cpu::status_bev || c.cp0.epc!=0x12345678)return false;
    for(unsigned n=0;n<32;++n)if(!same(c.GPR.r[n],n==rd && rd ? dst : before[n]) || c.fpr[n]!=0x41300000+n)return false;
    return true;
}
}

TestStats mmi_horizontal_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total;if(ok)++stats.passed;
        char line[180];std::snprintf(line,sizeof(line),"%s %03u MMI-H %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.reset(base);
    const unsigned aliases[][3]={{1,2,3},{1,2,1},{1,2,2},{1,2,0},{1,1,1},{0,2,3},{1,0,3},{0,0,3}};
    const u32 edges[]={0,1,0xffff,0x8000,0x7fff,0xfffe,2,0x5555};
    for(unsigned op=0;op<3;++op) {
        bool ok=true;u32 seed=0x110a5eed;
        for(unsigned sample=0;sample<128 && ok;++sample) {
            Gpr a{},b{};
            for(unsigned n=0;n<8;++n) {
                put_half(a,n,sample<64 ? edges[(sample/8+n)%8] : random(seed));
                put_half(b,n,sample<64 ? edges[(sample+n*3)%8] : random(seed));
            }
            for(unsigned sa=0;sa<(op==2 ? 16u : 1u) && ok;++sa)for(const auto& alias:aliases)
                if(!run_case(c,op,a,b,op==2 ? sa : 0x123,alias[0],alias[1],alias[2])) {
                    char line[180];std::snprintf(line,sizeof(line),"Mismatch horizontal op=%u sample=%u sa=%u rs=%u rt=%u rd=%u",
                        op,sample,sa,alias[0],alias[1],alias[2]);emit(context,line);ok=false;break;
                }
        }
        check(op==0 ? "PHMADH paired signed products" : op==1 ? "PHMSBH differences and complement words" : "QFSRV all SA=0..15 and register aliases",ok);
    }
    Gpr a{},b{};
    for(unsigned n=0;n<8;++n){put_half(a,n,0x8000);put_half(b,n,0x8000);}
    bool limits=run_case(c,0,a,b,0);
    for(unsigned n=0;n<4;++n)limits &= word(c.GPR.r[3],n)==0x80000000;
    limits &= c.LO.UL[0]==0x80000000 && c.LO.UL[1]==0x40000000 && c.HI.UL[2]==0x80000000 && c.HI.UL[3]==0x40000000;
    check("PHMADH INT16_MIN products wrap to 0x80000000",limits);
    for(unsigned n=0;n<8;++n){put_half(a,n,n+1);put_half(b,n,2);}
    bool mapping=run_case(c,1,a,b,0);
    mapping &= c.LO.UL[0]==2 && c.LO.UL[1]==0xfffffffbu && c.HI.UL[0]==2 && c.HI.UL[1]==0xfffffff7u
        && c.LO.UL[2]==2 && c.LO.UL[3]==0xfffffff3u && c.HI.UL[2]==2 && c.HI.UL[3]==0xffffffefu;
    check("PHMSBH exact LO/HI lane and complement mapping",mapping);
    for(unsigned n=0;n<16;++n){a.UC[n]=u8(0x80+n);b.UC[n]=u8(n);}
    bool shifts=true;
    for(unsigned sa: {0u,8u,15u})shifts &= run_case(c,2,a,b,sa);
    shifts &= c.GPR.r[3].UD[0]==0x868584838281800fULL && c.GPR.r[3].UD[1]==0x8e8d8c8b8a898887ULL;
    check("QFSRV zero, 64-bit boundary and final-byte vectors",shifts);
    check("QFSRV r0 discards destination without touching HI/LO",run_case(c,2,a,b,15,1,2,0));
    bool rejected=true;
    for(u32 sa: {16u,31u,32u,0xffffffffu,0x20000000u})for(unsigned rd: {0u,1u,2u,3u}) {
        restart(c,encode(2,1,2,rd),sa);c.GPR.r[1]=a;c.GPR.r[2]=b;
        Gpr before[32];std::memcpy(before,c.GPR.r,sizeof(before));const Gpr hi=c.HI,lo=c.LO;
        rejected &= c.run(4)==Stop::Unsupported && c.fault_pc==base && c.instructions==1 && c.sa==sa
            && !c.exception.valid && !c.exception_count && same(c.HI,hi) && same(c.LO,lo)
            && std::memcmp(before,c.GPR.r,sizeof(before))==0 && c.fpu_acc==0xdeadbeef && c.fcr31==0xa583c07b;
    }
    check("QFSRV unsupported SA values stop before any register write",rejected);

    restart(c,(4u<<21)|0x29u,0);c.GPR.r[1]=a;c.GPR.r[2]=b;c.GPR.r[4].UD[0]=0x100000008ULL;
    c.write(base+4,4,encode(2));c.write(base+8,4,(5u<<11)|0x28u);c.write(base+12,4,13);
    check("MTSA low-word -> QFSRV -> MFSA instruction chain",c.run(8)==Stop::Break && c.instructions==4
        && c.sa==8 && c.GPR.r[5].UD[0]==8 && same(c.GPR.r[3],shifted(a,b,8)));
    bool byte_sa=true;
    for(unsigned input=0;input<16 && byte_sa;++input)for(unsigned imm=0;imm<16;++imm) {
        restart(c,(1u<<26)|(4u<<21)|(0x18u<<16)|(0xfff0u|imm),0);c.GPR.r[1]=a;c.GPR.r[2]=b;c.GPR.r[4].UD[0]=input;
        c.write(base+4,4,encode(2));c.write(base+8,4,13);
        byte_sa &= c.run(4)==Stop::Break && c.sa==(input^imm) && same(c.GPR.r[3],shifted(a,b,input^imm));
    }
    check("MTSAB byte offsets and signed-immediate low bits",byte_sa);
    bool half_sa=true;
    for(unsigned input=0;input<8 && half_sa;++input)for(unsigned imm=0;imm<8;++imm) {
        restart(c,(1u<<26)|(4u<<21)|(0x19u<<16)|(0xfff8u|imm),0);c.GPR.r[1]=a;c.GPR.r[2]=b;c.GPR.r[4].UD[0]=input;
        c.write(base+4,4,encode(2));c.write(base+8,4,13);
        half_sa &= c.run(4)==Stop::Break && c.sa==((input^imm)<<1) && same(c.GPR.r[3],shifted(a,b,(input^imm)<<1));
    }
    check("MTSAH even byte offsets feed QFSRV",half_sa);
    bool delay=true;
    for(unsigned op=0;op<2;++op) {
        restart(c,(4u<<26)|2u,0);c.GPR.r[1]=a;c.GPR.r[2]=b;
        Gpr dst{},hi=c.HI,lo=c.LO;horizontal(op,a,b,dst,hi,lo);
        c.write(base+4,4,encode(op));c.write(base+8,4,0xffffffff);c.write(base+12,4,13);
        delay &= c.run(1)==Stop::Budget && c.delay_slot;
        delay &= c.run(1)==Stop::Budget && c.pc==base+12 && same(c.HI,hi) && same(c.LO,lo) && same(c.GPR.r[3],dst);
        delay &= c.run(1)==Stop::Break && c.instructions==3;
    }
    check("Horizontal operations finish in delay slot across budgets",delay);
    restart(c,(4u<<26)|2u,0xffffffff);c.GPR.r[1]=a;c.GPR.r[2]=b;c.GPR.r[4].UD[0]=15;
    c.write(base+4,4,(4u<<21)|0x29u);c.write(base+8,4,0xffffffff);c.write(base+12,4,encode(2));c.write(base+16,4,13);
    check("MTSA in branch delay slot supplies following QFSRV",c.run(8)==Stop::Break && c.instructions==4
        && c.sa==15 && same(c.GPR.r[3],shifted(a,b,15)) && !c.exception_count);
    return stats;
}
} // namespace vitasx2

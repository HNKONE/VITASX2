// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 base=0x100000, probe_op=0x42000008;
u32 transfer(bool write,unsigned rt,unsigned rd){return 0x40000000u|(write?4u<<21:0)|(rt<<16)|(rd<<11);}
void step(Cpu& c,u32 op){c.pc=base;c.next_pc=base+4;c.delay_slot=false;c.stop=Stop::Running;c.write(base,4,op);c.step();}
void put(EeTlb& t,unsigned slot,u32 mask,u32 hi,u32 lo0=0,u32 lo1=0){
    t.write(0,slot);t.write(5,mask);t.write(10,hi);t.write(2,lo0);t.write(3,lo1);t.write_indexed();
}
u32 query(EeTlb& t,u32 hi){t.write(10,hi);t.probe();return t.registers().index;}
std::vector<u64> snapshot(const EeTlb& t){
    const auto& r=t.registers();std::vector<u64> v{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes(),t.probes()};
    for(const auto& e:t.entries())for(u64 n:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})v.push_back(n);
    return v;
}
}
int main(){
    unsigned total=0,passed=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s TLB PROBE %02u %s\n",ok?"PASS":"FAIL",total,label);};
    Cpu c;auto t=std::make_shared<EeTlb>();c.attach_tlb(t);
    step(c,probe_op);
    check("Zero-initialized lab tags participate even when never written",c.stop==Stop::Running&&t->registers().index==0&&t->probes()==1&&!t->entries()[0].written);
    t->write(0,0x7fffffff);step(c,probe_op);bool ok=t->registers().index==0;
    t->write(10,1);step(c,probe_op);
    check("Hit clears stale Index bits; miss replaces Index with the P bit",ok&&t->registers().index==0x80000000&&t->probes()==3);
    *t=EeTlb{};ok=true;
    for(unsigned i=0;i<48;++i)put(*t,i,0,0x10000003+i*0x2000);
    for(unsigned i=0;i<48;++i)ok &= query(*t,0x10000003+i*0x2000)==i;
    check("All 48 slots are reachable by tag rather than prior Index",ok);
    ok=true;
    for(unsigned asid=0;asid<256;++asid){put(*t,17,0,0x40102000|asid);ok &= query(*t,0x40102000|asid)==17&&query(*t,0x40102000|((asid+1)&255))==0x80000000;}
    check("ASID occupies the low eight bits for every process ID",ok);
    ok=true;
    for(unsigned g=0;g<4;++g){put(*t,17,0,0x40102052,g&1,g>>1);ok &= query(*t,0x401020a5)==(g==3?17u:0x80000000u)&&query(*t,0x40102052)==17;}
    check("Only the AND of both Global bits bypasses ASID",ok);
    ok=true;
    // Independent expected ranges: a pair spans 2*page_size bytes. Exercise
    // both halves and every internal 8-KiB VPN, plus immediate neighbours.
    for(u32 page:{0x1000u,0x4000u,0x10000u,0x40000u,0x100000u,0x400000u,0x1000000u}){
        const u32 span=2*page,mask=(span-1)&0x01ffe000;
        put(*t,17,mask,0x4000005a|mask);
        t->write(5,~mask); // The staging mask must never select comparison bits.
        for(u32 offset=0;offset<span;offset+=0x2000)ok &= query(*t,0x4000005a+offset)==17;
        ok &= query(*t,0x4000005a-0x2000)==0x80000000&&query(*t,0x4000005a+span)==0x80000000;
    }
    check("Seven page sizes match complete even/odd pairs and reject neighbours",ok);
    ok=true;
    for(unsigned bits=0;bits<32;++bits){put(*t,17,0,0x4010205a|(bits<<8));ok &= query(*t,0x4010205a|((31-bits)<<8))==17;}
    check("Reserved EntryHi bits 12:8 never masquerade as tag or ASID",ok);
    put(*t,17,0xfe001fff,0x4010205a);t->write(5,0xffffffff);
    check("Reserved stored PageMask bits do not widen the VPN comparison",query(*t,0x4010205a)==17&&query(*t,0x4010005a)==0x80000000);
    ok=true;
    for(unsigned flags=0;flags<16;++flags){put(*t,17,0,0x4010205a,0x80000000|((flags&3)<<1),((flags>>2)&3)<<1);ok &= query(*t,0x4010205a)==17;}
    check("Invalid, clean, dirty and scratchpad entries still expose their tags",ok);
    put(*t,17,0,0x4010205a);t->write(2,0xffffffff);t->write(3,0xffffffff);
    check("Staging EntryLo flags cannot make a stored local tag global",query(*t,0x401020a5)==0x80000000);
    put(*t,7,0x6000,0x4010205a);put(*t,3,0,0x4010205a);
    check("Duplicate lab matches deterministically select the lowest slot",query(*t,0x4010205a)==3);
    put(*t,3,0,0x6020205a);put(*t,7,0,0x6040205a);put(*t,17,0,0x6060205a);
    check("Indexed replacement immediately removes the old probe tag",query(*t,0x4010205a)==0x80000000&&query(*t,0x6060205a)==17);
    t->write(5,0xdeadbeef);t->write(2,0x11223344);t->write(3,0x55667788);t->write(6,0xabcdef01);t->write(10,0x6060205a);
    auto before=snapshot(*t);step(c,probe_op);auto after=snapshot(*t);
    before[0]=17;++before[10];
    check("Probe changes only Index and its own counter",before==after&&c.stop==Stop::Running);
    ok=true;before=snapshot(*t);
    for(unsigned bit=6;bit<25;++bit){const auto count=c.instructions;step(c,probe_op|(1u<<bit));ok &= c.stop==Stop::Unsupported&&c.instructions==count+1&&snapshot(*t)==before;}
    check("Noncanonical TLBP encodings stop before any bank mutation",ok);
    step(c,0x42000006);check("TLBWR remains unsupported with a probe-capable bank",c.stop==Stop::Unsupported&&snapshot(*t)==before);
    const auto count=c.instructions;const auto exceptions=c.exception_count;const auto gpr=c.GPR;
    step(c,probe_op);
    bool registers=true;for(unsigned i=0;i<32;++i)for(unsigned lane=0;lane<2;++lane)registers &= c.GPR.r[i].UD[lane]==gpr.r[i].UD[lane];
    check("Canonical TLBP retires once without a GPR write or CP0 exception",c.stop==Stop::Running&&c.instructions==count+1&&c.exception_count==exceptions&&registers);
    t->write(10,0x6060205a);c.pc=base;c.next_pc=base+4;c.delay_slot=false;c.stop=Stop::Running;
    c.write(base,4,0x10000002);c.write(base+4,4,probe_op);c.write(base+12,4,13);
    const auto probes=t->probes();c.run(1);ok=c.delay_slot;c.run(1);ok &= c.pc==base+12&&!c.delay_slot&&t->probes()==probes+1&&t->registers().index==17;c.run(1);
    check("Probe in a taken branch delay slot survives one-instruction slices",ok&&c.stop==Stop::Break);
    c.pc=base;c.next_pc=base+4;c.delay_slot=false;c.stop=Stop::Running;c.write(base,4,0x54000001);c.write(base+4,4,probe_op);c.write(base+8,4,13);before=snapshot(*t);c.run(4);
    check("Untaken likely branch annuls the probe completely",c.stop==Stop::Break&&snapshot(*t)==before);
    std::vector<u64> reference;ok=true;
    for(unsigned budget:{1u,7u,4096u}){
        Cpu guest;auto bank=std::make_shared<EeTlb>();put(*bank,47,0,0x1234605a);guest.attach_tlb(bank);guest.GPR.r[1].UD[0]=0x1234605a;guest.GPR.r[2].UD[1]=0xfeedfacecafebeef;
        const u32 code[]={transfer(true,1,10),0,probe_op,0,transfer(false,2,0),13};
        for(unsigned i=0;i<6;++i)guest.write(base+i*4,4,code[i]);
        guest.pc=base;guest.next_pc=base+4;
        do{guest.run(budget);}while(guest.stop==Stop::Budget||guest.stop==Stop::Running);
        ok &= guest.stop==Stop::Break&&guest.GPR.r[2].UD[0]==47&&guest.GPR.r[2].UD[1]==0xfeedfacecafebeef&&bank->probes()==1&&guest.instructions==6;
        auto result=snapshot(*bank);if(reference.empty())reference=result;else ok &= result==reference;
    }
    check("Guest MTC0/TLBP/MFC0 sequence is identical across budget partitions",ok);
    // Use mapped-in-lab main RAM to verify that descriptors do not redirect it.
    u64 value=0;c.write(0x400000,4,0xaabbccdd);put(*t,0,0,0x400000,0x1f,0x5f);query(*t,0x400000);c.read(0x400000,4,value);
    check("Probe does not enable address translation on the flat lab bus",value==0xaabbccdd);
    before=snapshot(*t);c.reset(base);step(c,probe_op);
    check("Reset detaches the bank and default CPU retains Unsupported",!c.tlb()&&c.stop==Stop::Unsupported&&snapshot(*t)==before);
    std::printf("TLB PROBE %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

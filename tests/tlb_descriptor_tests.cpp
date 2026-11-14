// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 base=0x100000;
u32 transfer(bool write,unsigned rt,unsigned rd){return 0x40000000u|(write?4u<<21:0)|(rt<<16)|(rd<<11);}
std::vector<u64> state(const EeTlb& t){const auto& r=t.registers();std::vector<u64> v{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes()};for(const auto& e:t.entries())for(u64 n:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})v.push_back(n);return v;}
void step(Cpu& c,u32 op){c.pc=base;c.next_pc=base+4;c.delay_slot=false;c.stop=Stop::Running;c.write(base,4,op);c.step();}
u32 normalized(u32 value,bool spr){unsigned mode=(value/8)%8;return spr?(value&0xffffffc7u)+24:(mode==2||mode==3||mode==7?value:(value&0xffffffc7u)+16);}
void stage(EeTlb& t,u32 i,u32 mask,u32 hi,u32 lo0,u32 lo1){t.write(0,i);t.write(5,mask);t.write(10,hi);t.write(2,lo0);t.write(3,lo1);}
}
int main(){
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s TLB %02u %s\n",ok?"PASS":"FAIL",total,name);};
    Cpu c;auto t=std::make_shared<EeTlb>();c.attach_tlb(t);bool ok=true;
    for(auto n:state(*t))ok &= !n;
    check("New descriptor bank is deterministically empty",ok);
    ok=true;u32 seed=0x91c0ffee;
    for(unsigned rd:{0u,2u,3u,5u,6u,10u})for(unsigned n=0;n<64;++n){seed=seed*1664525+1013904223;c.GPR.r[1].UD[0]=0xa1b2c3d400000000ULL|seed;c.GPR.r[2].UD[1]=0x123456789abcdef0;step(c,transfer(true,1,rd));ok &= c.stop==Stop::Running;step(c,transfer(false,2,rd));ok &= c.stop==Stop::Running&&c.GPR.r[2].UD[0]==u64(s64(s32(seed)))&&c.GPR.r[2].UD[1]==0x123456789abcdef0;}
    check("All six raw CP0 transfers preserve low-word/sign and upper GPR",ok);
    step(c,transfer(true,0,6));c.GPR.r[0].UD[0]=0;step(c,transfer(false,0,6));
    check("Zero register source/destination remains zero",!c.GPR.r[0].UD[0]&&!c.GPR.r[0].UD[1]&&!t->registers().wired);
    ok=true;for(unsigned rd=0;rd<32;++rd){if(rd==0||rd==2||rd==3||rd==5||rd==6||rd==10||rd==8||rd==12||rd==13||rd==14||rd==15||rd==16||rd==30)continue;for(bool wr:{false,true}){auto before=state(*t);step(c,transfer(wr,1,rd));ok &= c.stop==Stop::Unsupported&&state(*t)==before;}}
    check("Unselected CP0 registers retain explicit unsupported stops",ok);
    ok=true;for(unsigned rd:{0u,2u,3u,5u,6u,10u})for(bool wr:{false,true})for(unsigned bit=0;bit<11;++bit){auto before=state(*t);step(c,transfer(wr,1,rd)|(1u<<bit));ok &= c.stop==Stop::Unsupported&&state(*t)==before;}
    check("Malformed transfer selectors cannot change descriptor state",ok);
    *t=EeTlb{};ok=true;
    for(unsigned i=0;i<48;++i){stage(*t,i,0x7e000,i*0x80000,0x1001f+i*64,0x2001f+i*64);step(c,0x42000002);ok &= c.stop==Stop::Running&&t->entries()[i].written&&t->entries()[i].hi==i*0x80000;}
    check("Counted TLBWI writes every one of 48 independent slots",ok&&t->indexed_writes()==48);
    ok=true;for(unsigned i=0;i<48;++i){t->write(0,0x80000000|i);step(c,0x42000001);ok &= c.stop==Stop::Running&&t->registers().index==(0x80000000|i)&&t->registers().mask==0x7e000&&t->registers().hi==i*0x80000&&t->registers().lo0==0x1001f+i*64&&t->registers().lo1==0x2001f+i*64;}
    check("TLBR reads all slots with six-bit Index and stable table",ok&&t->indexed_reads()==48);
    ok=true;for(unsigned i=48;i<64;++i)for(u32 op:{0x42000001u,0x42000002u}){t->write(0,i);auto before=state(*t);auto count=c.instructions;step(c,op);ok &= c.stop==Stop::Unsupported&&c.instructions==count+1&&state(*t)==before;}
    check("Invalid physical slot stops atomically for TLBR and TLBWI",ok);
    ok=true;for(unsigned spr=0;spr<2;++spr)for(unsigned a=0;a<8;++a)for(unsigned b=0;b<8;++b){u32 lo0=0x7c123407|(a<<3)|(spr<<31),lo1=0xfc567807|(b<<3);stage(*t,0,0,0,lo0,lo1);t->write_indexed();ok &= t->entries()[0].lo0==normalized(lo0,spr)&&t->entries()[0].lo1==normalized(lo1,spr);}
    check("All cache-mode pairs and SPR force match independent normalization",ok);
    ok=true;for(u32 mask:{0u,0x6000u,0x1e000u,0x7e000u,0x1fe000u,0x7fe000u,0x1ffe000u,0xffffffffu})for(unsigned g=0;g<4;++g){stage(*t,0,mask,0xffffffffu,0xffffffffu-(g&1),0xffffffffu-((g>>1)&1));t->write_indexed();const auto e=t->entries()[0];t->read_indexed();const auto r=t->registers();const u32 global=(g==0);ok &= r.mask==(mask&0x1ffe000)&&r.hi==(0xffffffffu&~((mask&0x1ffe000)|0x1f00))&&r.lo0==((e.lo0&0x03fffffe)|global)&&r.lo1==((e.lo1&0x83fffffe)|global);}
    check("TLBR masks reserved/covered VPN bits and ANDs both Global bits",ok);
    t->write(6,31);stage(*t,0,0,0x70000000,0x80000007,7);t->write_indexed();
    check("Indexed writes can replace a wired slot; Wired remains separate",t->registers().wired==31&&t->entries()[0].lo0==0x8000001f);
    *t=EeTlb{};stage(*t,47,0xffffffff,0xffffffff,0xffffffff,0xffffffff);auto entry=t->entries()[47];t->read_indexed();
    check("Unwritten lab slot reads zero without marking the entry written",!entry.written&&!t->entries()[47].written&&!t->registers().mask&&!t->registers().hi&&!t->registers().lo0&&!t->registers().lo1);
    ok=true;for(u32 op:{0x42000006u,0x42000008u}){auto before=state(*t);step(c,op);ok &= c.stop==Stop::Unsupported&&state(*t)==before;}
    check("Random write and probe remain explicit unsupported operations",ok);
    ok=true;for(u32 op:{0x42000001u,0x42000002u})for(unsigned bit=6;bit<25;++bit){auto before=state(*t);step(c,op|(1u<<bit));ok &= c.stop==Stop::Unsupported&&state(*t)==before;}
    check("Noncanonical indexed encodings leave every register and slot unchanged",ok);
    *t=EeTlb{};stage(*t,3,0,0x400000,0x1f,0x5f);c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;c.write(base,4,0x10000002);c.write(base+4,4,0x42000002);c.write(base+12,4,13);const auto count=c.instructions;c.run(1);ok=c.delay_slot;c.run(1);ok &= c.pc==base+12&&!c.delay_slot&&t->entries()[3].written&&c.instructions==count+2;c.run(1);
    check("Indexed write in a branch delay slot survives split budgets",ok&&c.stop==Stop::Break);
    *t=EeTlb{};c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;c.write(base,4,0x54000001);c.write(base+4,4,0x42000002);c.write(base+8,4,13);auto before=state(*t);c.run(4);
    check("Untaken likely branch annuls indexed table mutation",c.stop==Stop::Break&&state(*t)==before);
    stage(*t,5,0,0x400000,0x1f,0x5f);t->write_indexed();c.write(0x400000,4,0xaabbccdd);u64 value=0;c.read(0x400000,4,value);
    check("Descriptor storage leaves the documented flat lab bus unchanged",value==0xaabbccdd);
    auto held=state(*t);c.reset(base);check("CPU reset detaches the bank without corrupting its external owner",!c.tlb()&&state(*t)==held);
    ok=true;for(u32 op:{transfer(true,1,6),transfer(false,2,0),0x42000001u,0x42000002u}){step(c,op);ok &= c.stop==Stop::Unsupported;}
    check("Default CPU profile never enables descriptor operations implicitly",ok);
    std::printf("TLB %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

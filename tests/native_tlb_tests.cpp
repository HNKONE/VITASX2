// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include "vitasx2/mmu_lab.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 pc=0x80100000,va=0x70000000;
u32 transfer(bool write,unsigned rt,unsigned rd){return 0x40000000u|(write?4u<<21:0)|(rt<<16)|(rd<<11);}
void stage(EeTlb& t,u32 slot,u32 mask,u32 hi,u32 lo0,u32 lo1){t.write(0,slot);t.write(5,mask);t.write(10,hi);t.write(2,lo0);t.write(3,lo1);}
std::shared_ptr<EeTlb> fresh(Cpu& c){c.reset(pc);auto t=std::make_shared<EeTlb>();c.attach_tlb(t);c.set_native_mmu(true);return t;}
void program(Cpu& c,u32 address,const std::vector<u32>& words){for(u32 w:words){c.write(address,4,w);address+=4;}}
u64 word(const Cpu& c,u32 address){u64 x=0;c.read(address,4,x);return x;}
std::vector<u64> state(const EeTlb& t){const auto& r=t.registers();std::vector<u64> out{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes(),t.probes()};for(const auto& e:t.entries())for(u64 v:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})out.push_back(v);return out;}
// The guest reads the stored mapping rather than manufacturing EntryLo words.
std::vector<u32> repair(){return {0x3c0a7000,transfer(true,10,10),0x42000008,0x42000001,
    transfer(false,10,2),0x354a0004,transfer(true,10,2),
    transfer(false,11,3),0x356b0004,transfer(true,11,3),0x42000002};}
}
int main(){
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s NATIVE TLBR %02u %s\n",ok?"PASS":"FAIL",total,name);};
    Cpu c;auto t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();
    c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x12345678;
    auto guest=repair();guest.insert(guest.end(),{0xad090000,0x8d0c0000,13});program(c,pc,guest);c.run(32);
    check("Guest probe/read/Dirty update/write preserves SPR and directs SW/LW to scratch",c.stop==Stop::Break&&!c.exception_count&&word(c,Cpu::scratch_base)==0x12345678&&word(c,0)==0&&c.GPR.r[12].UD[0]==0x12345678&&t->probes()==1&&t->indexed_reads()==1&&t->indexed_writes()==2);
    check("Native readback puts S in EntryLo0 and clears reserved EntryLo1 S",(t->registers().lo0&0x80000000u)&&!(t->registers().lo1&0x80000000u));
    bool ok=true;
    // Observe guest-visible words for all slots and unrelated high Index bits.
    for(unsigned slot=0;slot<48;++slot)for(unsigned g=0;g<4;++g){
        t=fresh(c);stage(*t,slot,0xfe000000,0x70001f42,0xfc12345e|(g&1),0xfcabcdee|(g>>1));t->write_indexed();
        const auto stored=t->entries()[slot];t->write(0,0xa5a50000|slot);t->write(6,0x12345678);
        const auto writes=t->writes();c.GPR.r[2].UD[1]=0x8877665544332211ULL;
        program(c,pc,{0x42000001,transfer(false,2,2),transfer(false,3,3),transfer(false,4,5),transfer(false,5,10),13});c.run(8);
        const u32 global=g==3;const u32 expected0=(stored.lo0%0x4000000u)|0x80000000u;
        const u32 expected1=stored.lo1%0x4000000u;
        ok &= c.stop==Stop::Break&&!c.exception_count&&c.GPR.r[2].UD[0]==u64(s64(s32((expected0&~1u)|global)))&&c.GPR.r[2].UD[1]==0x8877665544332211ULL&&c.GPR.r[3].UD[0]==((expected1&~1u)|global)&&c.GPR.r[4].UD[0]==0&&c.GPR.r[5].UD[0]==0x70000042&&t->registers().index==(0xa5a50000|slot)&&t->registers().wired==0x12345678&&t->writes()==writes&&t->indexed_reads()==1&&t->indexed_writes()==1;
    }
    check("All 48 slots mask reserved fields, reconstruct Global and preserve GPR high halves",ok);
    ok=true;
    for(u32 page:{4096u,16384u,65536u,262144u,1048576u,4194304u,16777216u})for(unsigned g=0;g<4;++g){
        t=fresh(c);const u32 mask=(page*2-1)&0x01ffe000u;
        stage(*t,47,mask,0x40001f42|mask,(0x12345u<<6)|0x16|(g&1),(0xfedcbu<<6)|0x3e|(g>>1));t->write_indexed();
        std::vector<EeTlb::Translation> before;for(u32 off:{0u,page-1,page,page*2-1})before.push_back(t->translate_native(0x40000000+off,EeTlb::Access::Write));
        program(c,pc,{0x42000001,0x42000002,13});c.run(3);
        unsigned n=0;ok &= c.stop==Stop::Break&&!c.exception_count;
        for(u32 off:{0u,page-1,page,page*2-1}){
            const auto a=before[n++],b=t->translate_native(0x40000000+off,EeTlb::Access::Write);
            ok &= a.status==b.status&&a.physical==b.physical&&a.page_size==b.page_size&&a.odd==b.odd&&a.cache_mode==b.cache_mode&&a.contiguous_bytes==b.contiguous_bytes&&b.target==EeTlb::Target::Physical;
        }
    }
    check("Read/write round trips preserve all seven ordinary page sizes and both Global combinations",ok);
    ok=true;
    for(unsigned flags:{0u,2u,6u}){
        t=fresh(c);stage(*t,47,0,va|0x42,0x80000019|flags,0x19|flags);t->write_indexed();
        program(c,pc,{0x42000001,0x42000002,13});c.run(3);
        for(u32 off:{0u,4096u,8192u,16383u})for(auto access:{EeTlb::Access::Read,EeTlb::Access::Write}){
            const auto r=t->translate_native(va+off,access);const auto want=flags==0?EeTlb::TranslationStatus::Invalid:flags==2&&access==EeTlb::Access::Write?EeTlb::TranslationStatus::Modified:EeTlb::TranslationStatus::Mapped;
            ok &= c.stop==Stop::Break&&r.status==want&&(want!=EeTlb::TranslationStatus::Mapped||(r.target==EeTlb::Target::Scratchpad&&r.scratch_offset==off));
        }
    }
    check("SPR read/write round trips retain Invalid, clean and dirty mappings over the full window",ok);
    t=fresh(c);stage(*t,47,0,va,0x1f,0x8000001f);t->write_indexed();program(c,pc,{0x42000001,transfer(false,2,2),transfer(false,3,3),13});c.run(4);
    check("Reserved S in EntryLo1 cannot manufacture scratchpad on native readback",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1f&&c.GPR.r[3].UD[0]==0x1f);
    ok=true;for(unsigned slot=48;slot<64;++slot){
        t=fresh(c);stage(*t,0x80000000|slot,0x6000,0x70000042,0x81234567,0x89abcdef);const auto before=state(*t);program(c,pc,{0x42000001});c.run(1);
        ok &= c.stop==Stop::Unsupported&&c.instructions==1&&!c.exception_count&&state(*t)==before;
    }
    check("Invalid indices stop before mutating staging words, entries or counters",ok);
    t=fresh(c);program(c,pc,{0x42000001,transfer(false,2,2),transfer(false,3,3),13});c.run(4);
    check("Unwritten slots are deterministic and readback does not mark a descriptor written",c.stop==Stop::Break&&!c.GPR.r[2].UD[0]&&!c.GPR.r[3].UD[0]&&!t->entries()[0].written&&t->indexed_reads()==1);
    t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();program(c,pc,{0x10000001,0x42000001,transfer(false,2,2),13});c.run(4);
    check("Native TLBR executes normally in a branch delay slot",c.stop==Stop::Break&&c.instructions==4&&c.GPR.r[2].UD[0]==0xffffffff8000001bULL&&t->indexed_reads()==1);
    t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();const auto before_annul=state(*t);program(c,pc,{0x54000001,0x42000001,13});c.run(3);
    check("Annulled likely-branch TLBR has no bank or counter effect",c.stop==Stop::Break&&c.instructions==2&&state(*t)==before_annul);
    t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();c.GPR.r[8].UD[0]=va+0x3ffc;c.GPR.r[9].UD[0]=0x2468ace0;program(c,pc,{0xad090000,13});
    guest=repair();guest.push_back(0x42000018);program(c,0x80000180,guest);c.exception_mode=ExceptionMode::Vector;c.run(64);
    check("Guest Modified handler probes/reads/updates the real entry and ERET retries SW",c.stop==Stop::Break&&c.exception_count==1&&c.cp0.epc==pc&&!(c.cp0.status&Cpu::status_exl)&&word(c,Cpu::scratch_base+0x3ffc)==0x2468ace0&&word(c,0xffc)==0&&t->indexed_reads()==1&&t->indexed_writes()==2);
    t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x11223344;program(c,pc,{0x10000001,0xad090000,13});
    guest=repair();guest.push_back(0x42000018);program(c,0x80000180,guest);c.exception_mode=ExceptionMode::Vector;c.run(64);
    check("Delay-slot Modified repair preserves branch EPC/BD and retries the branch/store",c.stop==Stop::Break&&c.exception_count==1&&c.cp0.epc==pc&&c.cp0.cause==0x80000004&&word(c,Cpu::scratch_base)==0x11223344&&t->indexed_reads()==1);
    // Flat/HLE descriptor inspection remains the historical pinned PCSX2 lab.
    t=fresh(c);c.set_native_mmu(false);stage(*t,47,0,va,0x8000001b,0x8000001b);t->write_indexed();program(c,pc,{0x42000001,transfer(false,2,2),transfer(false,3,3),13});c.run(4);
    check("Flat descriptor lab retains its old masks independently of native mode",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1b&&c.GPR.r[3].UD[0]==0xffffffff8000001bULL);
    t=fresh(c);c.attach_tlb({});program(c,pc,{0x42000001});c.run(1);
    check("Detached native bank remains Unsupported without a fabricated fault",c.stop==Stop::Unsupported&&!c.exception_count&&!c.instructions);
    t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();program(c,pc,{0x42000041});const auto before_bad=state(*t);c.run(1);
    check("Noncanonical TLBR encoding stops without descriptor effects",c.stop==Stop::Unsupported&&state(*t)==before_bad);
    // Budget splitting must not change the repaired mapping or guest state.
    ok=true;for(u64 budget:{1u,2u,7u,64u}){
        t=fresh(c);stage(*t,47,0,va,0x8000001b,0x1b);t->write_indexed();c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x13579bdf;
        guest=repair();guest.insert(guest.end(),{0xad090000,13});program(c,pc,guest);
        for(unsigned n=0;n<64&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);
        ok &= c.stop==Stop::Break&&c.instructions==13&&!c.exception_count&&word(c,Cpu::scratch_base)==0x13579bdf&&t->indexed_reads()==1&&t->indexed_writes()==2;
    }
    check("Guest read/modify/write sequence is invariant across instruction budgets",ok);
    std::printf("NATIVE TLBR %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

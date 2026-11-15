// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
using A=EeTlb::Access;using S=EeTlb::TranslationStatus;using T=EeTlb::Target;
constexpr u32 pc=0x80100000,va=0x70000000;
void put(EeTlb& t,unsigned slot,u32 base,u32 lo0=0x8000001f,u32 lo1=0x1f,u32 mask=0,unsigned asid=0){
    t.write(0,slot);t.write(5,mask);t.write(10,(base&0xffffe000u)|asid);
    t.write(2,lo0);t.write(3,lo1);t.write_indexed();
}
std::shared_ptr<EeTlb> fresh(Cpu& c){c.reset(pc);auto t=std::make_shared<EeTlb>();c.attach_tlb(t);c.set_native_mmu(true);return t;}
void program(Cpu& c,u32 address,std::initializer_list<u32> words){for(u32 w:words){c.write(address,4,w);address+=4;}}
u32 mem(unsigned op,unsigned offset=0){return (op<<26)|(8u<<21)|(9u<<16)|offset;}
u64 word(const Cpu& c,u32 address,unsigned width=4){u64 x=0;c.read(address,width,x);return x;}
std::vector<u64> state(const EeTlb& t){const auto& r=t.registers();std::vector<u64> out{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes(),t.probes()};for(const auto& e:t.entries())for(u64 v:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})out.push_back(v);return out;}
}
int main(){
    unsigned total=0,passed=0;auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SPR MMU %02u %s\n",ok?"PASS":"FAIL",total,label);};
    EeTlb t;bool ok=true;
    // Independent quotient/modulo oracle, including every byte in each mapping.
    for(u32 base:{0x10000u,0x14000u,va,0xffffc000u}){
        t=EeTlb{};put(t,47,base,0x83ffffdf,0x03ffffdf);
        for(unsigned offset=0;offset<16384;++offset)for(A a:{A::Read,A::Write}){
            const auto r=t.translate_native(base+offset,a);
            ok &= r.status==S::Mapped&&r.target==T::Scratchpad&&!r.physical&&r.scratch_offset==(base+offset)%16384&&r.page_size==16384&&r.contiguous_bytes==16384-offset&&r.cache_mode==2&&!r.odd;
        }
        if(base)ok &= t.translate_native(base-1,A::Read).status==S::Miss;
        if(base!=0xffffc000u)ok &= t.translate_native(base+16384,A::Read).status==S::Miss;
    }
    check("Four aligned virtual windows resolve all 16384 byte offsets without a PFN",ok);
    ok=true;
    for(unsigned flags:{0u,2u,6u}){
        t=EeTlb{};put(t,47,va,0x80000018|flags,0x18|flags);
        for(u32 off:{0u,4095u,4096u,8192u,12288u,16383u})for(A a:{A::Read,A::Write}){
            const auto r=t.translate_native(va+off,a);const auto want=flags==0?S::Invalid:a==A::Write&&flags==2?S::Modified:S::Mapped;
            ok &= r.status==want&&(want==S::Mapped||(!r.physical&&!r.scratch_offset&&!r.contiguous_bytes));
        }
    }
    check("Both halves share V/D; Invalid precedes Modified and failures expose no offset",ok);
    ok=true;for(unsigned asid=0;asid<256;++asid){t=EeTlb{};put(t,47,va,0x8000001e,0x1e,0,0x42);t.write(10,asid);ok &= t.translate_native(va,A::Read).status==(asid==0x42?S::Mapped:S::Miss);}
    for(unsigned g=0;g<4;++g){t=EeTlb{};put(t,47,va,0x8000001e|(g&1),0x1e|(g>>1),0,0x42);t.write(10,0x99);ok &= t.translate_native(va,A::Write).status==(g==3?S::Mapped:S::Miss);}
    check("All ASIDs and both Global bits qualify the special SPR tag",ok);
    ok=true;for(u32 mask:{0x2000u,0x6000u,0x1ffe000u}){t=EeTlb{};put(t,47,va,0x8000001f,0x1f,mask);ok &= t.translate_native(va,A::Read).status==S::Unsupported;}
    for(unsigned f0=0;f0<4;++f0)for(unsigned f1=0;f1<4;++f1)if(f0!=f1||f0==2){t=EeTlb{};put(t,47,va,0x80000019|(f0<<1),0x19|(f1<<1));ok &= t.translate_native(va,A::Read).status==S::Unsupported;}
    t=EeTlb{};put(t,47,va+0x2000);ok &= t.translate_native(va,A::Read).status==S::Unsupported;
    check("Undefined masks, unaligned windows and mismatched/invalid-dirty V/D stop Unsupported",ok);
    t=EeTlb{};put(t,47,va);const auto before=state(t);for(A a:{A::Read,A::Write,A::Fetch})t.translate_native(va+31,a);
    check("Native resolution is read-only and SPR instruction fetch stays unqualified",state(t)==before&&t.translate_native(va,A::Fetch).status==S::Unsupported);
    check("Old descriptor inspection keeps its raw tag and Unsupported SPR contract",t.translate(va,A::Read).status==S::Unsupported&&t.translate(va/2,A::Read).status==S::Miss);
    put(t,46,va);check("Two SPR aliases to the same virtual window reject ambiguity",t.translate_native(va,A::Read).status==S::MultipleMatch);
    t=EeTlb{};put(t,47,va);t.write(0,46);t.write(10,va);t.write(2,0x17);t.write(3,0x17);t.write_indexed();
    check("Overlapping physical and SPR windows reject ambiguity",t.translate_native(va,A::Read).status==S::MultipleMatch);
    // A paired region uses ordinary 4 KiB entries without overlapping the SPR.
    t=EeTlb{};put(t,47,0x10000);t.write(0,0);t.write(10,0x14000);t.write(2,0x8017);t.write(3,0xc017);t.write_indexed();
    check("Adjacent ordinary 4 KiB pages coexist with the 16 KiB SPR",t.translate_native(0x13fff,A::Read).target==T::Scratchpad&&t.translate_native(0x14000,A::Read).physical==0x200000&&t.translate_native(0x15000,A::Read).physical==0x300000);
    Cpu c;auto bank=fresh(c);put(*bank,47,va);c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x89abcdef;
    program(c,pc,{mem(0x2b,0x3ffc),mem(0x27,0x3ffc),13});c.run(3);
    check("Native SW/LWU reach the last scratch word and leave physical RAM untouched",c.stop==Stop::Break&&!c.exception_count&&c.GPR.r[9].UD[0]==0x89abcdef&&word(c,Cpu::scratch_base+0x3ffc)==0x89abcdef&&word(c,0)==0);
    ok=true;
    for(unsigned op:{0x20u,0x24u,0x21u,0x25u,0x23u,0x27u,0x37u,0x28u,0x29u,0x2bu,0x3fu,0x31u,0x39u,0x1eu,0x1fu,0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du}){
        std::vector<u64> reference;
        for(bool native:{false,true}){
            bank=fresh(c);put(*bank,47,0x10000);c.set_native_mmu(native);
            c.GPR.r[8].UD[0]=native?0x10000:Cpu::scratch_base;c.GPR.r[9].UD[0]=0x8877665544332211ULL;c.GPR.r[9].UD[1]=0xffeeddccbbaa9988ULL;c.fpr[9]=0xdeadbeef;
            for(unsigned n=0;n<32;++n)c.write(Cpu::scratch_base+n,1,u8(n*37+0x83));
            const unsigned offset=(op==0x1e||op==0x1f)?15:(op==0x22||op==0x26||op==0x2a||op==0x2e||op==0x1a||op==0x1b||op==0x2c||op==0x2d)?11:8;
            program(c,pc,{mem(op,offset),13});c.run(2);
            std::vector<u64> out{u64(c.stop),c.instructions,c.exception_count,c.GPR.r[9].UD[0],c.GPR.r[9].UD[1],c.fpr[9]};
            for(unsigned n=0;n<32;n+=8)out.push_back(word(c,Cpu::scratch_base+n,8));
            if(!native)reference=out;else ok &= out==reference&&c.stop==Stop::Break;
        }
    }
    check("All 23 scalar/COP1/quadword/merge operations preserve existing byte lanes",ok);
    ok=true;for(unsigned flags:{0u,2u})for(bool store:{false,true}){
        bank=fresh(c);put(*bank,47,va,0x80000019|flags,0x19|flags);c.GPR.r[8].UD[0]=va+0x2000;c.GPR.r[9].UD[0]=0xfeedface;c.write(Cpu::scratch_base+0x2000,4,0x12345678);
        program(c,pc,{mem(store?0x2b:0x27)});c.run(1);
        if(flags==2&&!store)ok &= c.stop==Stop::Budget&&c.GPR.r[9].UD[0]==0x12345678;
        else ok &= c.stop==Stop::Exception&&c.cp0.cause==(flags==0?(store?12u:8u):4u)&&c.exception.vector==0x80000180&&c.cp0.epc==pc&&c.cp0.bad_vaddr==va+0x2000&&c.GPR.r[9].UD[0]==0xfeedface;
        ok &= word(c,Cpu::scratch_base+0x2000)==0x12345678;
    }
    check("CPU Invalid/Modified faults preserve destination and scratch bytes",ok);
    ok=true;for(unsigned op:{0x1fu,0x2cu,0x2du}){
        bank=fresh(c);put(*bank,47,va,0x8000001b,0x1b);c.GPR.r[8].UD[0]=va+0x3fff;c.GPR.r[9].UD[0]=~u64(0);c.GPR.r[9].UD[1]=~u64(0);
        for(unsigned n=0;n<16;++n)c.write(Cpu::scratch_base+0x3ff0+n,1,n+1);
        const auto low=word(c,Cpu::scratch_base+0x3ff0,8),high=word(c,Cpu::scratch_base+0x3ff8,8);
        program(c,pc,{mem(op)});c.run(1);
        ok &= c.stop==Stop::Exception&&c.cp0.cause==4&&c.cp0.bad_vaddr==va+0x3fff&&word(c,Cpu::scratch_base+0x3ff0,8)==low&&word(c,Cpu::scratch_base+0x3ff8,8)==high;
    }
    check("Protected quadword/merge stores are atomic at the last scratch byte",ok);
    bank=fresh(c);put(*bank,47,va);c.GPR.r[8].UD[0]=va+0x4000;program(c,pc,{0x10000001,mem(0x23)});c.run(2);
    check("First byte outside SPR refills with branch EPC/BD and original BadVAddr",c.stop==Stop::Exception&&c.cp0.cause==0x80000008&&c.cp0.epc==pc&&c.cp0.bad_vaddr==va+0x4000&&c.exception.vector==0x80000000);
    bank=fresh(c);put(*bank,47,va);c.GPR.r[8].UD[0]=va+1;program(c,pc,{mem(0x2b)});c.run(1);
    check("Alignment error precedes SPR lookup",c.stop==Stop::AddressError&&c.cp0.cause==20&&c.cp0.bad_vaddr==va+1);
    bank=fresh(c);put(*bank,47,va);c.pc=va;c.next_pc=va+4;u32 instruction=0;const auto initial=state(*bank);ok=!c.instruction_word(va,instruction)&&state(*bank)==initial;c.run(1);
    check("SPR fetch never executes data or invents a hardware exception",ok&&c.stop==Stop::Unsupported&&!c.instructions&&!c.exception_count);
    bank=fresh(c);put(*bank,47,va);put(*bank,46,0x10000);c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0xaabbccdd;program(c,pc,{mem(0x2b),13});c.run(2);
    c.pc=pc;c.next_pc=pc+4;c.stop=Stop::Running;c.GPR.r[8].UD[0]=0x10000;program(c,pc,{mem(0x27),13});c.run(2);
    check("Two disjoint virtual mappings share one physical scratch array",c.stop==Stop::Break&&c.GPR.r[9].UD[0]==0xaabbccdd);
    // Real guest configures SPR from reset; no test helper installs this entry.
    bank=fresh(c);program(c,pc,{0x240a002f,0x408a0000,0x40802800,0x3c0a7000,0x408a5000,0x3c0a8000,0x354a001f,0x408a1000,0x240a001f,0x408a1800,0x42000002,0x3c087000,0x24091234,mem(0x2b,0x3000),mem(0x27,0x3000),13});c.run(32);
    check("Guest MTC0/TLBWI installs SPR and executes translated loads/stores",c.stop==Stop::Break&&!c.exception_count&&bank->indexed_writes()==1&&c.GPR.r[9].UD[0]==0x1234&&word(c,Cpu::scratch_base+0x3000)==0x1234);
    // Write protection handler changes descriptor and retries the SAME store.
    bank=fresh(c);put(*bank,47,va,0x8000001b,0x1b);c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x55667788;
    program(c,pc,{mem(0x2b),13});program(c,0x80000180,{0x3c0a7000,0x408a5000,0x3c0a8000,0x354a001f,0x408a1000,0x240a001f,0x408a1800,0x42000002,0x42000018});c.exception_mode=ExceptionMode::Vector;c.run(32);
    check("Guest handler repairs Modified SPR entry and ERET retries protected store",c.stop==Stop::Break&&c.exception_count==1&&bank->indexed_writes()==2&&word(c,Cpu::scratch_base)==0x55667788&&!(c.cp0.status&Cpu::status_exl));
    bank=fresh(c);put(*bank,47,va);put(*bank,47,0x10000);c.GPR.r[8].UD[0]=va;program(c,pc,{mem(0x27)});c.run(1);
    check("Indexed remapping immediately removes the old virtual window",c.stop==Stop::Exception&&c.exception.vector==0x80000000);
    c.write(Cpu::scratch_base,4,0xdeadbeef);
    c.reset(pc);check("Reset clears scratchpad and detaches native profile",!c.native_mmu()&&!c.tlb()&&!word(c,Cpu::scratch_base));
    std::printf("SPR MMU %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

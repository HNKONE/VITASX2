// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
using A=EeTlb::Access;using S=EeTlb::TranslationStatus;
void put(EeTlb& t,unsigned slot,u32 mask,u32 hi,u32 lo0,u32 lo1){t.write(0,slot);t.write(5,mask);t.write(10,hi);t.write(2,lo0);t.write(3,lo1);t.write_indexed();}
std::vector<u64> state(const EeTlb& t){
    const auto& r=t.registers();std::vector<u64> out{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes(),t.probes()};
    for(const auto& e:t.entries())for(u64 v:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})out.push_back(v);
    return out;
}
bool unavailable(const EeTlb::Translation& t,S status){return t.status==status&&!t.physical&&!t.contiguous_bytes;}
}
int main(){
    unsigned passed=0,total=0;auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s TLB TRANSLATE %02u %s\n",ok?"PASS":"FAIL",total,label);};
    EeTlb t;bool ok=unavailable(t.translate(0x40000000,A::Read),S::Miss);
    check("Miss has no usable physical address or contiguous range",ok);
    check("Duplicate zero lab tags are rejected rather than guessed",unavailable(t.translate(0,A::Read),S::MultipleMatch));
    ok=true;
    for(u32 page:{4096u,16384u,65536u,262144u,1048576u,4194304u,16777216u})for(unsigned slot:{0u,23u,47u}){
        t=EeTlb{};const u32 mask=(page*2-1)&0x01ffe000u;
        put(t,slot,mask,0x40000052|mask,(0x12345u<<6)|0x16,(0xfedcbu<<6)|0x3e);
        t.write(5,~mask);t.write(10,0xdead0052);
        for(u32 offset:{0u,1u,17u,page-1,page,page+1,page*2-1})for(A access:{A::Read,A::Write,A::Fetch}){
            const auto result=t.translate(0x40000000+offset,access);const bool odd=offset>=page;
            const u32 frame=odd?0xfedcb:0x12345;
            const u32 expected=(frame/(page/4096))*page+offset%page;
            ok &= result.status==S::Mapped&&result.physical==expected&&result.slot==slot&&result.page_size==page&&result.odd==odd&&result.cache_mode==(odd?7u:2u)&&result.contiguous_bytes==page-offset%page;
        }
        ok &= unavailable(t.translate(0x40000000+page*2,A::Read),S::Miss)&&unavailable(t.translate(0x3fffe000,A::Read),S::Miss);
    }
    check("Seven sizes select even/odd PFN and exact offset/span with independent division",ok);
    t=EeTlb{};put(t,47,0,0x40000042,0x12346,0x56786);ok=true;
    for(unsigned asid=0;asid<256;++asid){t.write(10,0xa5a50000|asid);const auto result=t.translate(0x40000000,A::Read);ok &= result.status==(asid==0x42?S::Mapped:S::Miss);}
    check("Current staging ASID controls translation independently of its VPN",ok);
    ok=true;for(unsigned g=0;g<4;++g){put(t,47,0,0x40000042,0x12346|(g&1),0x56786|(g>>1));t.write(10,0x99);ok &= t.translate(0x40000000,A::Read).status==(g==3?S::Mapped:S::Miss);}
    check("Both stored Global bits are required to ignore current ASID",ok);
    ok=true;for(unsigned even=0;even<4;++even)for(unsigned odd=0;odd<4;++odd){put(t,47,0,0x40000042,(0x12345u<<6)|(even<<1),(0x6789au<<6)|(odd<<1));
        for(unsigned half=0;half<2;++half)for(A access:{A::Read,A::Write,A::Fetch}){
            const unsigned flags=half?odd:even;const S want=!(flags&1)?S::Invalid:access==A::Write&&!(flags&2)?S::Modified:S::Mapped;
            const auto result=t.translate(0x40000000+half*4096,access);ok &= result.status==want&&(want==S::Mapped||(!result.physical&&!result.contiguous_bytes));
        }
    }
    check("Selected-half Valid precedes Dirty; reads/fetches accept clean valid pages",ok);
    ok=true;for(unsigned mode=0;mode<8;++mode){put(t,47,0,0x40000042,0x12340006|(mode<<3),0x56780006|(mode<<3));for(u32 address:{0x40000000u,0x40001000u}){
        const auto result=t.translate(address,A::Read);ok &= result.status==S::Mapped&&result.cache_mode==(mode==2||mode==3||mode==7?mode:2);
    }}
    check("Cache attributes reflect the already normalized selected EntryLo",ok);
    put(t,47,0xfe001fff,0x40001f42,0x7c123456,0xfcabcdef);auto r=t.translate(0x40000025,A::Read);
    check("Reserved mask/EntryHi/EntryLo fields cannot leak into physical bits",r.status==S::Mapped&&r.physical==(((0x7c123456u/64)%1048576)*4096+0x25));
    ok=true;for(u32 mask:{0x2000u,0x4000u,0xa000u,0x12000u,0x1ffa000u}){t=EeTlb{};put(t,7,mask,0x40000042,6,6);ok &= unavailable(t.translate(0x40000000,A::Read),S::Unsupported);}
    check("Illegal selected page-size patterns reject explicitly",ok);
    t=EeTlb{};put(t,7,0,0x70000042,0x80000007,7);
    check("SPR never silently becomes an ordinary physical-RAM page",unavailable(t.translate(0x70000000,A::Read),S::Unsupported));
    put(t,7,0,0x40000042,6,6);put(t,8,0,0x40000042,0,0);t.probe();const u32 index=t.registers().index;
    check("Overlapping tags reject for translation while TLBP retains its lab first slot",index==7&&unavailable(t.translate(0x40000000,A::Write),S::MultipleMatch)&&t.registers().index==7);
    t=EeTlb{};put(t,47,0,0x40000042,6,6);put(t,0,0x2000,0x50000042,0x80000007,7);t.write(10,0x42);
    check("Unrelated unsupported entries do not poison a unique supported mapping",t.translate(0x40000000,A::Read).status==S::Mapped);
    t=EeTlb{};put(t,47,0,0xffffe042,0x03ffffc6,0x03ffffc6);r=t.translate(0xffffffff,A::Write);
    check("Top virtual/PFN boundary reaches ffffffff without signed overflow",r.status==S::Mapped&&r.physical==0xffffffff&&r.odd&&r.contiguous_bytes==1);
    t=EeTlb{};put(t,47,0,0x40000042,6,6);r=t.translate(0x40000000,A::Read);
    check("Physical address zero is valid only with an explicit Mapped result",r.status==S::Mapped&&!r.physical&&r.contiguous_bytes==4096);
    auto before=state(t);for(u32 address:{0u,0x40000000u,0x40001000u,0xffffffffu})for(A access:{A::Read,A::Write,A::Fetch})t.translate(address,access);
    check("Queries preserve every staging word, descriptor and observer counter",state(t)==before);
    check("Invalid access selectors fail with no memory or state effects",unavailable(t.translate(0x40000000,static_cast<A>(99)),S::Unsupported)&&state(t)==before);
    put(t,47,0,0x40000042,0x406,0x806);const auto old=t.translate(0x40000000,A::Read);put(t,47,0,0x40000042,0xc06,0x1006);r=t.translate(0x40000000,A::Read);
    check("Indexed writes are immediately visible without a stale mapping cache",old.physical==0x10000&&r.physical==0x30000);
    const auto copy=t;t.write(10,0x99);
    check("Copied banks retain independent process ASID state",copy.translate(0x40000000,A::Read).status==S::Mapped&&t.translate(0x40000000,A::Read).status==S::Miss);
    Cpu c;c.attach_tlb(std::make_shared<EeTlb>(copy));c.write(0x400000,4,0x12345678);u64 word=0;c.read(0x400000,4,word);
    check("Resolver availability does not enable CPU bus translation implicitly",word==0x12345678&&!c.tlb()->probes());
    std::printf("TLB TRANSLATE %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

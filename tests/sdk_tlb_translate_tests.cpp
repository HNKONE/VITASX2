// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
using A=EeTlb::Access;using S=EeTlb::TranslationStatus;
EeTlb::Translation oracle(const EeTlb& bank,u32 address,A access){
    EeTlb::Translation out;
    for(unsigned i=0;i<48;++i){const auto& e=bank.entries()[i];
        const u64 span=(u64((e.mask/8192)%4096)+1)*8192;
        if(u64(address)/span!=u64(e.hi&0xffffe000u)/span)continue;
        if(!(e.lo0%2&&e.lo1%2)&&e.hi%256!=bank.registers().hi%256)continue;
        if(out.slot!=0xffffffffu){out.status=S::MultipleMatch;return out;}
        out.slot=i;
    }
    if(out.slot==0xffffffffu)return out;
    const auto& e=bank.entries()[out.slot];const u32 field=(e.mask/8192)%4096;
    bool legal=false;u32 page=4096;
    for(unsigned n=0;n<7;++n,page*=4)if(field==(2*page-1)/8192){legal=true;out.page_size=page;break;}
    if(!legal||e.lo0>=0x80000000){out.status=S::Unsupported;out.page_size=0;return out;}
    const u32 position=address%(out.page_size*2);out.odd=position>=out.page_size;
    const u32 lo=out.odd?e.lo1:e.lo0;out.cache_mode=(lo/8)%8;
    if((lo/2)%2==0){out.status=S::Invalid;return out;}
    if(access==A::Write&&(lo/4)%2==0){out.status=S::Modified;return out;}
    const u64 bytes=u64((lo/64)%1048576)*4096;
    out.physical=u32((bytes/out.page_size)*out.page_size+address%out.page_size);
    out.contiguous_bytes=out.page_size-address%out.page_size;out.status=S::Mapped;return out;
}
bool equal(const EeTlb::Translation& a,const EeTlb::Translation& b){return a.status==b.status&&a.physical==b.physical&&a.slot==b.slot&&a.page_size==b.page_size&&a.contiguous_bytes==b.contiguous_bytes&&a.cache_mode==b.cache_mode&&a.odd==b.odd;}
std::vector<u64> state(const EeTlb& t){const auto& r=t.registers();std::vector<u64> out{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes(),t.probes()};for(const auto& e:t.entries())for(u64 v:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})out.push_back(v);return out;}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    unsigned passed=0,total=0;auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SDK TLB TRANSLATE %02u %s\n",ok?"PASS":"FAIL",total,label);};
    Cpu cpu;SdkSession session(cpu,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors,SdkSession::Exit::Process);std::string error;
    if(!session.load_file(argv[1],error))return 1;
    for(u64 count=0;count<4000000;count+=2048){const auto stop=session.run(2048,error);if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;}
    check("Unchanged SDK completes with real KExit(0) and no new exceptions",error.empty()&&cpu.stop==Stop::Exited&&cpu.instructions==2614043&&!cpu.exception_count&&session.graphics().kernel()->process_exit().complete&&!session.graphics().kernel()->process_exit().code);
    const auto source=cpu.tlb();if(!source)return 1;const auto original=state(*source);EeTlb bank=*source;
    bool written=true;for(const auto& e:bank.entries())written &= e.written;
    check("All 48 descriptors come from the original guest TLBWI instructions",written&&bank.indexed_writes()==48);
    u64 queries=0;unsigned mapped=0,invalid=0,miss=0,unsupported=0,multiple=0,modified=0;bool exact=true,stable=true;
    for(const auto& e:source->entries()){
        const u32 span=(((e.mask/8192)%4096)+1)*8192,start=(e.hi&0xffffe000u)/span*span,page=span/2;
        for(u32 asid:{e.hi%256,(e.hi+1)%256,255u}){
            bank.write(10,0xdead0000|asid);const auto before=state(bank);
            for(u32 offset:{0u,1u,page-1,page,page+1,span-1,span})for(A access:{A::Read,A::Write,A::Fetch}){
                const u32 address=start+offset;const auto result=bank.translate(address,access);const auto expected=oracle(bank,address,access);exact &= equal(result,expected);++queries;
                switch(result.status){case S::Mapped:++mapped;break;case S::Invalid:++invalid;break;case S::Miss:++miss;break;case S::Unsupported:++unsupported;break;case S::MultipleMatch:++multiple;break;case S::Modified:++modified;break;}
            }
            stable &= state(bank)==before;
        }
    }
    check("3024 address/access/ASID queries match independent range/PFN division",exact&&queries==3024&&mapped&&invalid&&miss&&unsupported);
    check("Every query is read-only, including staging fields and all counters",stable&&state(*source)==original);
    check("Original VRAM, display uploads and IOP progress remain exact",session.graphics().gs()->local_memory()->checksum()==0xa0a1acbc&&session.graphics().gs()->vram_uploads()==3394&&session.replies()==5&&session.graphics().kernel()->thread_wakes()==2);
    bool native_spr=true;const auto& spr=source->entries()[0];
    native_spr &= spr.hi==0x70000000&&spr.mask==0&&spr.lo0==0x8000001f&&spr.lo1==0x1f;
    for(u32 offset:{0u,4095u,4096u,8192u,12288u,16383u})for(A access:{A::Read,A::Write}){
        const auto r=source->translate_native(0x70000000+offset,access);
        native_spr &= r.status==S::Mapped&&r.target==EeTlb::Target::Scratchpad&&!r.physical&&r.scratch_offset==offset&&r.contiguous_bytes==16384-offset;
    }
    native_spr &= source->translate_native(0x70004000,A::Read).status==S::Miss;
    check("Actual SDK SPR descriptor resolves its complete native 16 KiB window",native_spr&&state(*source)==original);
    EeTlb native=*source;native.write(0,0);
    bool native_roundtrip=native.read_indexed_native()&&native.registers().lo0==0x8000001f&&native.registers().lo1==0x1f;
    native_roundtrip &= native.write_indexed();
    const auto after_read=native.translate_native(0x70003fff,A::Write);
    check("Native TLBR/TLBWI preserves the actual SDK SPR entry on an independent bank",native_roundtrip&&after_read.status==S::Mapped&&after_read.target==EeTlb::Target::Scratchpad&&after_read.scratch_offset==16383&&after_read.contiguous_bytes==1&&state(*source)==original);
    session.run(2048,error);check("Resolution never reactivates the exited original process",error.empty()&&cpu.stop==Stop::Exited&&cpu.instructions==2614043&&state(*source)==original);
    check("Reload replaces the descriptor bank without stale resolver state",session.load_file(argv[1],error)&&cpu.tlb()!=source&&!cpu.tlb()->indexed_writes()&&!cpu.tlb()->probes());
    std::printf("SDK TLB TRANSLATE %u/%u %s (%llu queries: %u mapped, %u invalid, %u miss, %u unsupported, %u multiple, %u modified)\n",passed,total,passed==total?"PASS":"FAIL",(unsigned long long)queries,mapped,invalid,miss,unsupported,multiple,modified);return passed==total?0:1;
}

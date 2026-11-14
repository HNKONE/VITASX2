// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
// Independent range/division oracle for the legal page sizes in the original
// SDK table; no implementation tag-mask expression is used here.
u32 expected(const EeTlb& bank,u32 hi){
    const auto& entries=bank.entries();
    for(unsigned i=0;i<entries.size();++i){
        const auto& e=entries[i];const u64 span=(u64((e.mask>>13)&4095)+1)*8192;
        if(u64(hi&0xffffe000u)/span==u64(e.hi&0xffffe000u)/span &&
           (((e.lo0%2)&&(e.lo1%2))||e.hi%256==hi%256))return i;
    }
    return 0x80000000;
}
bool same_entries(const EeTlb& a,const EeTlb& b){
    for(unsigned i=0;i<48;++i){const auto& x=a.entries()[i];const auto& y=b.entries()[i];
        if(x.mask!=y.mask||x.hi!=y.hi||x.lo0!=y.lo0||x.lo1!=y.lo1||x.written!=y.written)return false;}
    return true;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    unsigned total=0,passed=0;auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SDK TLB PROBE %02u %s\n",ok?"PASS":"FAIL",total,label);};
    Cpu original;SdkSession session(original,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors,SdkSession::Exit::Process);std::string error;
    if(!session.load_file(argv[1],error)){std::puts(error.c_str());return 1;}
    u64 attempts=0;while(attempts<4000000){const auto stop=session.run(2048,error);attempts+=2048;if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;}
    check("Unchanged SDK still completes both sleeps and its real KExit(0)",error.empty()&&original.stop==Stop::Exited&&original.instructions==2614043&&!original.exception_count&&session.graphics().kernel()->process_exit().complete&&!session.graphics().kernel()->process_exit().code);
    const auto source=original.tlb();if(!source)return 1;
    bool written=true;for(const auto& e:source->entries())written &= e.written;
    check("Guest SetTLBEntry populated all 48 slots without invoking TLBP",written&&source->indexed_writes()==48&&source->probes()==0);
    auto bank=std::make_shared<EeTlb>(*source);Cpu probe;probe.attach_tlb(bank);
    // Execute actual guest instructions against a copy of the real SDK bank.
    // The original session remains terminal and its canonical state untouched.
    constexpr u32 base=0x100000;
    const u32 code[]={0x40815000,0,0x42000008,0,0x40020000,13};
    for(unsigned i=0;i<6;++i)probe.write(base+i*4,4,code[i]);
    bool results=true,retirement=true,upper=true;u64 queries=0;unsigned misses=0,hits=0;
    for(const auto& e:source->entries()){
        const u32 span=(((e.mask>>13)&4095)+1)*8192;
        const u32 start=(e.hi&0xffffe000u)/span*span;
        for(u32 address:{start,start+span/2,start+span-8192,start-8192,start+span})for(u32 asid:{e.hi%256,(e.hi+1)%256,255u}){
            const u32 hi=(address&0xffffe000u)|asid,want=expected(*source,hi);
            probe.pc=base;probe.next_pc=base+4;probe.delay_slot=false;probe.stop=Stop::Running;
            probe.GPR.r[1].UD[0]=hi;probe.GPR.r[2].UD[1]=0xfeedface12345678;
            const auto count=probe.instructions;const u64 budget=(queries%3==0?1:queries%3==1?7:4096);
            do{probe.run(budget);}while(probe.stop==Stop::Running||probe.stop==Stop::Budget);
            results &= probe.GPR.r[2].UD[0]==u64(s64(s32(want)))&&bank->registers().index==want;
            retirement &= probe.stop==Stop::Break&&probe.instructions==count+6&&!probe.exception_count;
            upper &= probe.GPR.r[2].UD[1]==0xfeedface12345678;
            ++queries;if(want==0x80000000)++misses;else ++hits;
        }
    }
    check("SDK page-pair boundaries and ASIDs match the independent range oracle",results&&hits&&misses&&queries==720);
    check("Every MTC0/TLBP/MFC0 sequence retires once across split budgets",retirement&&bank->probes()==queries);
    check("Guest observes sign-extended miss and preserves upper 64 GPR bits",upper&&results);
    check("Probing leaves all original SDK descriptors intact",same_entries(*bank,*source)&&source->probes()==0);
    check("Real second-message framebuffer and device evidence remain exact",session.graphics().gs()->local_memory()->checksum()==0xa0a1acbc&&session.graphics().gs()->vram_uploads()==3394&&session.replies()==5&&session.graphics().kernel()->thread_wakes()==2);
    session.run(2048,error);
    check("Completed original process is stable after external probe validation",error.empty()&&original.stop==Stop::Exited&&original.instructions==2614043&&source->probes()==0);
    const auto old=original.tlb();check("Successful reload installs a fresh unprobed bank",session.load_file(argv[1],error)&&original.tlb()!=old&&original.tlb()->probes()==0&&original.tlb()->indexed_writes()==0);
    std::printf("SDK TLB PROBE %u/%u %s (%llu queries, %u hits, %u misses)\n",passed,total,passed==total?"PASS":"FAIL",(unsigned long long)queries,hits,misses);return passed==total?0:1;
}

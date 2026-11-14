// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include "vitasx2/qualification.hpp"
#include "vitasx2/gs_present.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
std::vector<u64> state(const Cpu& c,const SdkSession& s){std::vector<u64> v{c.instructions,u64(c.pc),u64(c.next_pc),u64(c.stop),c.exception_count,c.timers()->cycles(),c.timers()->irq_events(),s.graphics().kernel()->idle_cycles(),s.graphics().kernel()->idle_advances(),s.graphics().kernel()->list_callbacks(),s.graphics().kernel()->list_returns(),s.graphics().kernel()->thread_wakes(),s.graphics().gs()->vram_uploads()};for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}for(const auto& counter:c.timers()->counters()){v.push_back(counter.count);v.push_back(counter.mode);v.push_back(counter.target);}return v;}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    Cpu c;std::vector<u32> reference_memory;std::vector<u64> reference_state;std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SDK IDLE %02u %s\n",ok?"PASS":"FAIL",total,label);};
    std::vector<u64> frozen_state;std::vector<u32> frozen_memory;
    {SdkSession frozen(c);if(!frozen.load_file(argv[1],error))return 1;
        for(unsigned n=0;n<1000;++n){const auto stop=frozen.run(4096,error);if(stop!=Stop::Budget&&stop!=Stop::Running)break;}
        frozen_state=state(c,frozen);frozen_memory=frozen.graphics().gs()->local_memory()->words();
    }
    for(u64 budget:{1u,7u,4096u}){
        SdkSession s(c,SdkSession::Clock::IdleEvents);if(!s.load_file(argv[1],error))return 1;
        TraceEntry last{};
        auto report=[&](const char* suffix){Qualification q{};q.entry=c.pc;q.count=1;q.trace[0]=last;return write_qualification(c,*s.graphics().gs(),*s.graphics().dma(),q,(std::string(argv[2])+suffix).c_str(),error);};
        auto before=state(c,s);s.run(0,error);check("Idle profile zero budget preserves CPU and clock",state(c,s)==before&&error.empty());
        u64 jumps=0,dispatches=0,wakes=0;bool valid=true,parked=false;
        for(u64 n=0;n<4000000;n+=budget){
            const auto count=c.instructions,cycles=s.graphics().kernel()->idle_cycles(),callbacks=s.graphics().kernel()->list_callbacks(),wake=s.graphics().kernel()->thread_wakes();const u32 pc=c.pc,status=c.cp0.status;
            if(budget==1&&!parked&&c.stop==Stop::Blocked){parked=true;valid &= state(c,s)==frozen_state&&s.graphics().gs()->local_memory()->words()==frozen_memory&&report(".park-before.json")&&s.graphics().gs()->local_memory()->checksum()==0xb91cc705;}
            TraceEntry next{};if(budget==1){next.pc=c.pc;next.delay=c.delay_slot;next.service=c.GPR.r[3].UL[0];next.fetched=c.instruction_word(c.pc,next.opcode);}
            const auto stop=s.run(budget,error);
            if(budget==1){next.counted=c.instructions!=count;last=next;}
            if(budget==1){
                if(s.graphics().kernel()->idle_cycles()!=cycles){++jumps;valid &= c.instructions==count&&c.pc==pc&&c.cp0.status==status&&c.stop==Stop::Blocked&&c.intc_pending();if(jumps==1)valid &= report(".first-event.json");}
                if(s.graphics().kernel()->list_callbacks()!=callbacks){++dispatches;valid &= c.instructions==count;}
                if(s.graphics().kernel()->thread_wakes()!=wake){++wakes;valid &= !s.graphics().kernel()->current_thread()&&s.graphics().kernel()->interrupt_active()&&report(wakes==1?".wake1.json":".wake2.json");}
            }
            if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;
        }
        const auto& k=*s.graphics().kernel();const auto& g=*s.graphics().gs();
        check("Both original SDK sleeps wake through counted timer callbacks and guest signals",error.empty()&&c.stop==Stop::Unsupported&&c.fault_pc==0x10768c&&c.code==0x40823000&&!c.exception_count&&c.instructions==2612428&&k.thread_wakes()==2&&k.list_callbacks()==263&&k.list_returns()==263&&g.vram_uploads()==3394);
        check("64-bit virtual clock accounts separately for counted instructions and idle cycles",c.timers()->cycles()==4426250463ULL&&k.idle_cycles()==4423638035ULL&&c.timers()->cycles()==c.instructions+k.idle_cycles()&&c.timers()->irq_events()==264);
        if(budget==1)check("Event jumps, idle entries and signals are observed without PC or wake patches",valid&&parked&&jumps==k.idle_advances()&&dispatches==263&&wakes==2);
        const auto final=state(c,s);before=state(c,s);s.run(1000,error);check("Unsupported CP0 Wired stop is stable with no further time progress",state(c,s)==before);
        if(reference_memory.empty()){
            reference_memory=g.local_memory()->words();reference_state=final;if(!report(""))return 1;
            if(!write_display_ppm(g,*s.control(),(std::string(argv[2])+".ppm").c_str(),error))return 1;
            FILE* f=std::fopen((std::string(argv[2])+".vram.bin").c_str(),"wb");if(!f)return 1;
            bool written=true;for(u32 w:reference_memory){const u8 bytes[]={u8(w),u8(w>>8),u8(w>>16),u8(w>>24)};if(std::fwrite(bytes,1,4,f)!=4){written=false;break;}}
            if(std::fclose(f)||!written)return 1;
            std::printf("SDK_IDLE_RESULT instructions=%llu cycles=%llu idle=%llu advances=%llu events=%llu callbacks=%llu wakes=%llu uploads=%llu\n",(unsigned long long)c.instructions,(unsigned long long)c.timers()->cycles(),(unsigned long long)k.idle_cycles(),(unsigned long long)k.idle_advances(),(unsigned long long)c.timers()->irq_events(),(unsigned long long)k.list_callbacks(),(unsigned long long)k.thread_wakes(),(unsigned long long)g.vram_uploads());
        }else check("Whole memory, GPRs, counters and callback state agree across budget partitions",g.local_memory()->words()==reference_memory&&final==reference_state);
    }
    std::printf("SDK IDLE %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

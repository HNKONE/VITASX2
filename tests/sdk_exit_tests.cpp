// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include "vitasx2/qualification.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
std::vector<u64> state(const Cpu& c,const SdkSession& s){const auto k=s.graphics().kernel();const auto& e=k->process_exit();const auto t=c.tlb();const auto& r=t->registers();std::vector<u64> v{c.pc,c.next_pc,c.instructions,u64(c.stop),c.exception_count,c.cp0.status,c.cp0.cause,c.cp0.epc,c.timers()->cycles(),e.enabled,e.complete,e.code,e.pc,e.instructions,e.threads,e.semaphores,e.handlers,k->root().active,k->heap().active,k->current_thread(),k->handled_calls(),k->dispatches(),k->returns(),k->depth(),k->idle_cycles(),k->idle_advances(),s.replies(),r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t->writes(),t->indexed_writes()};for(const auto& g:c.GPR.r){v.push_back(g.UD[0]);v.push_back(g.UD[1]);}for(const auto& slot:t->entries())for(u64 n:{u64(slot.mask),u64(slot.hi),u64(slot.lo0),u64(slot.lo1),u64(slot.written)})v.push_back(n);for(const auto& thread:k->threads())for(u64 n:{u64(thread.id),u64(thread.state),u64(thread.wait_semaphore),u64(k->thread_saved_pc(thread.id)),u64(k->thread_saved_sp(thread.id))})v.push_back(n);return v;}
std::vector<u64> regs(const Cpu& c){std::vector<u64> v{c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc};for(const auto& g:c.GPR.r){v.push_back(g.UD[0]);v.push_back(g.UD[1]);}return v;}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    Cpu c;std::string error;std::vector<u64> reference;std::vector<u32> memory;unsigned total=0,passed=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SDK EXIT %02u %s\n",ok?"PASS":"FAIL",total,label);};
    for(u64 budget:{1u,7u,4096u}){
        SdkSession s(c,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors,SdkSession::Exit::Process);if(!s.load_file(argv[1],error))return 1;
        auto k=s.graphics().kernel();const auto initial=state(c,s);s.run(0,error);check("Fresh explicit process policy and zero budget preserve state",k->process_exit().enabled&&!k->process_exit().complete&&state(c,s)==initial);
        TraceEntry last{};bool observed=false,unchanged=false;std::vector<u64> before_regs;
        auto report=[&](const char* suffix){Qualification q{};q.entry=c.pc;q.count=1;q.trace[0]=last;return write_qualification(c,*s.graphics().gs(),*s.graphics().dma(),q,(std::string(argv[2])+suffix).c_str(),error);};
        for(u64 n=0;n<4000000;n+=budget){
            if(budget==1&&c.pc==0x1078d4){observed=report(".before-exit.json");before_regs=regs(c);}
            const u64 count=c.instructions;TraceEntry next{};
            if(budget==1){next.pc=c.pc;next.delay=c.delay_slot;next.service=c.GPR.r[3].UL[0];next.fetched=c.instruction_word(c.pc,next.opcode);}
            const auto stop=s.run(budget,error);
            if(budget==1){next.counted=c.instructions!=count;last=next;if(stop==Stop::Exited)unchanged=before_regs==regs(c)&&next.pc==0x1078d4&&next.opcode==12&&next.counted;}
            if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;
        }
        const auto& e=k->process_exit();const auto g=s.graphics().gs();
        check("Unchanged SDK reaches genuine KExit(0) with a terminal process record",error.empty()&&c.stop==Stop::Exited&&e.complete&&!e.code&&e.pc==0x1078d4&&e.instructions==2614043&&c.instructions==e.instructions&&!c.exception_count&&!c.cp0.cause&&k->last_service()==4);
        check("All 48 original TLB writes and two timer wakes finish before exit",c.tlb()->indexed_writes()==48&&k->dispatches()==63&&k->returns()==63&&!k->depth()&&k->thread_wakes()==2&&k->idle_cycles()==4423638035ULL&&c.timers()->cycles()==4426252078ULL);
        bool retired=!k->root().active&&!k->heap().active&&!k->current_thread()&&!k->intc_size()&&!k->dmac_size();for(const auto& t:k->threads())if(t.id)retired &= t.state==BootstrapKernel::ThreadState::Dormant&&!t.wait_semaphore&&!k->thread_saved_pc(t.id);for(const auto& sem:k->semaphores())retired &= !sem.id;
        check("Both EE threads, ten semaphores and fourteen callbacks retire",retired&&e.threads==2&&e.semaphores==10&&e.handlers==14);
        check("Final second-message framebuffer remains available after process exit",g->local_memory()->checksum()==0xa0a1acbc&&g->vram_uploads()==3394);
        if(budget==1)check("Observed exit is one original syscall with unchanged GPRs and CP0",observed&&unchanged);
        const auto final=state(c,s);for(u64 n:{0u,1u,4096u})s.run(n,error);check("Terminal SDK run attempts do not service queues or advance time",error.empty()&&state(c,s)==final&&!c.step());
        if(reference.empty()){
            reference=final;memory=g->local_memory()->words();if(!report(""))return 1;
            FILE* f=std::fopen((std::string(argv[2])+".vram.bin").c_str(),"wb");if(!f)return 1;bool ok=true;for(u32 w:memory){const u8 b[]={u8(w),u8(w>>8),u8(w>>16),u8(w>>24)};if(std::fwrite(b,1,4,f)!=4){ok=false;break;}}if(std::fclose(f)||!ok)return 1;
        }else check("Whole table, GPRs, process record and VRAM agree across budgets",reference==final&&memory==g->local_memory()->words());
        const auto held=state(c,s);const auto missing=std::string(argv[1])+".missing-exit-test";
        check("Rejected reload retains the completed process and frame",!s.load_file(missing.c_str(),error)&&state(c,s)==held&&c.bootstrap()==k);
        if(budget==4096){check("Accepted reload creates an independent live process policy",s.load_file(argv[1],error)&&s.graphics().kernel()!=k&&!s.graphics().kernel()->process_exit().complete&&!c.instructions&&k->process_exit().complete);}
    }
    std::printf("SDK EXIT %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

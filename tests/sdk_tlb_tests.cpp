// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include "vitasx2/qualification.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
std::vector<u64> state(const Cpu& c,const SdkSession& s){
    const auto t=c.tlb();const auto& r=t->registers();const auto k=s.graphics().kernel();
    std::vector<u64> v{c.instructions,c.pc,c.next_pc,u64(c.stop),c.cp0.status,c.cp0.cause,c.cp0.epc,c.exception_count,r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t->reads(),t->writes(),t->indexed_reads(),t->indexed_writes(),k->dispatches(),k->returns(),k->depth(),k->thread_wakes(),k->idle_cycles(),k->idle_advances(),c.timers()->cycles()};
    for(const auto& e:t->entries())for(u64 n:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})v.push_back(n);
    for(const auto& g:c.GPR.r){v.push_back(g.UD[0]);v.push_back(g.UD[1]);}return v;
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    Cpu c;std::string error;std::vector<u64> reference;std::vector<u32> memory;
    auto prior=std::make_shared<EeTlb>();prior->write(6,17);c.attach_tlb(prior);
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SDK TLB %02u %s\n",ok?"PASS":"FAIL",total,name);};
    for(u64 budget:{1u,7u,4096u}){
        SdkSession s(c,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors);if(!s.load_file(argv[1],error))return 1;
        auto bank=c.tlb();check("Explicit session installs a fresh descriptor bank",bank&&bank!=prior&&!bank->writes()&&!bank->indexed_writes());
        const auto initial=state(c,s);s.run(0,error);check("Zero attempts preserve every descriptor and CPU field",error.empty()&&initial==state(c,s));
        TraceEntry last{};bool before_wired=false,first=false,final=false,returned=false,valid=true;
        auto report=[&](const char* suffix){Qualification q{};q.entry=c.pc;q.count=1;q.trace[0]=last;return write_qualification(c,*s.graphics().gs(),*s.graphics().dma(),q,(std::string(argv[2])+suffix).c_str(),error);};
        for(u64 n=0;n<4000000;n+=budget){
            if(budget==1&&!before_wired&&c.pc==0x10768c){before_wired=true;valid &= c.instructions==2612427&&!bank->writes()&&!bank->indexed_writes()&&!c.exception_count&&report(".before-wired.json");}
            const u64 count=c.instructions,writes=bank->indexed_writes();TraceEntry next{};
            if(budget==1){next.pc=c.pc;next.delay=c.delay_slot;next.service=c.GPR.r[3].UL[0];next.fetched=c.instruction_word(c.pc,next.opcode);}
            const auto stop=s.run(budget,error);
            if(budget==1){
                next.counted=c.instructions!=count;last=next;
                if(bank->indexed_writes()!=writes){valid &= next.counted&&next.opcode==0x42000002&&s.graphics().kernel()->depth()==1&&bank->indexed_writes()==writes+1;
                    if(!first){first=true;valid &= report(".first-write.json");}
                    if(bank->indexed_writes()==48){final=true;valid &= report(".last-write.json");}
                }
                if(!returned&&final&&c.pc==0x10782c){returned=true;valid &= !s.graphics().kernel()->depth()&&!c.exception_count&&report(".init-return.json");}
            }
            if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;
        }
        const auto k=s.graphics().kernel();const auto g=s.graphics().gs();
        check("Original SDK writes all 48 entries and reaches real KExit(0)",error.empty()&&c.stop==Stop::Exception&&c.fault_pc==0x1078d4&&c.code==12&&c.GPR.r[3].UL[0]==4&&!c.GPR.r[4].UL[0]&&c.instructions==2614043&&c.exception_count==1&&c.cp0.cause==0x20&&bank->indexed_writes()==48&&bank->writes()==242&&bank->registers().wired==31&&k->dispatches()==63&&k->returns()==63&&!k->depth());
        check("Idle events and framebuffer remain intact through descriptor cleanup",k->thread_wakes()==2&&k->idle_cycles()==4423638035ULL&&c.timers()->cycles()==c.instructions+k->idle_cycles()&&g->local_memory()->checksum()==0xa0a1acbc&&g->vram_uploads()==3394);
        if(budget==1)check("Actual TLBWI boundaries and InitTLB return are observed",valid&&before_wired&&first&&final&&returned);
        auto held=state(c,s);s.run(4096,error);check("Unhandled KExit remains terminal without fabricated completion",error.empty()&&held==state(c,s));
        const auto current=state(c,s);
        if(reference.empty()){
            reference=current;memory=g->local_memory()->words();if(!report(""))return 1;
            FILE* f=std::fopen((std::string(argv[2])+".vram.bin").c_str(),"wb");if(!f)return 1;bool ok=true;
            for(u32 w:memory){const u8 bytes[]={u8(w),u8(w>>8),u8(w>>16),u8(w>>24)};if(std::fwrite(bytes,1,4,f)!=4){ok=false;break;}}
            if(std::fclose(f)||!ok)return 1;
        }else check("Whole table, registers, CPU and VRAM agree across budget partitions",reference==current&&memory==g->local_memory()->words());
        held=state(c,s);const auto bad=std::string(argv[1])+".missing-tlb-test";
        check("Rejected reload preserves the existing descriptor attachment and state",!s.load_file(bad.c_str(),error)&&c.tlb()==bank&&held==state(c,s));
        if(budget==4096){
            check("Accepted reload resets descriptors while the old owner retains its table",s.load_file(argv[1],error)&&c.tlb()!=bank&&!c.tlb()->indexed_writes()&&bank->indexed_writes()==48&&!c.instructions);
        }
    }
    check("Session teardown restores the prior bank without overwriting it",c.tlb()==prior&&prior->registers().wired==17);
    auto replacement=std::make_shared<EeTlb>();
    {SdkSession s(c,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors);if(!s.load_file(argv[1],error))return 1;c.attach_tlb(replacement);}
    check("Session teardown does not clobber a replacement attachment",c.tlb()==replacement);
    std::printf("SDK TLB %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,worker=entry+0x80,callback=entry+0xc0,descriptor=0x300000,sema=descriptor+0x80,marker=descriptor+0x100;
void program(Cpu& c,u32 at,const std::vector<u32>& code){for(u32 w:code){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> resources(const BootstrapKernel& k){const auto& e=k.process_exit();std::vector<u64> v{e.enabled,e.complete,e.code,e.pc,e.instructions,e.threads,e.semaphores,e.handlers,k.root().active,k.heap().active,k.current_thread(),k.handled_calls(),k.depth(),k.dispatches(),k.returns(),k.intc_size(),k.dmac_size()};for(const auto& t:k.threads())for(u64 x:{u64(t.id),u64(t.state),u64(t.wait_semaphore),u64(k.thread_saved_pc(t.id)),u64(k.thread_saved_sp(t.id))})v.push_back(x);for(const auto& s:k.semaphores())for(u32 x:{s.id,s.count,s.maximum})v.push_back(x);return v;}
std::vector<u64> registers(const Cpu& c){std::vector<u64> v;for(const auto& g:c.GPR.r){v.push_back(g.UD[0]);v.push_back(g.UD[1]);}for(u32 n:{c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.fcr31,c.fpu_acc,c.sa})v.push_back(n);for(u32 n:c.fpr)v.push_back(n);for(const auto* g:{&c.HI,&c.LO}){v.push_back(g->UD[0]);v.push_back(g->UD[1]);}return v;}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s PROCESS EXIT %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 a=0,u32 b=0,u32 d=0){program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a;c.GPR.r[5].UD[0]=b;c.GPR.r[6].UD[0]=d;return c.run(1);};
    auto fresh=[&](bool enabled=true,bool root=true){if(!s.load_file(argv[1],ExceptionMode::Stop,error,true))return false;if(!s.kernel()->set_process_exit(enabled))return false;if(!root)return true;u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=worker;return args&&service(60,0x200000,0xffffffffu,0x20000)==Stop::Budget;};
    bool ok=fresh(false);auto before=resources(*s.kernel());ok &= service(4)==Stop::Exception&&c.exception_count==1&&!s.kernel()->process_exit().complete&&resources(*s.kernel())==before;
    check("Default profile retains the native unhandled KExit syscall",ok);
    fresh(true,false);before=resources(*s.kernel());check("Exit without an owned root is rejected without resource changes",service(4)==Stop::Exception&&resources(*s.kernel())==before);
    fresh();const auto count=c.instructions;const auto handled=s.kernel()->handled_calls();check("Genuine root KExit(0) reaches a distinct counted terminal stop",service(4)==Stop::Exited&&c.instructions==count+1&&!c.exception_count&&s.kernel()->handled_calls()==handled+1&&s.kernel()->last_service()==4&&s.kernel()->process_exit().pc==entry&&s.kernel()->process_exit().instructions==c.instructions);
    ok=true;for(u32 code:{0u,1u,7u,0x7fffffffu,0x80000000u,0xffffffffu}){fresh();c.GPR.r[4].UD[1]=0xabcdef;c.GPR.r[2].UD[0]=0x123456789abcdef0;ok &= service(4,code)==Stop::Exited&&s.kernel()->process_exit().code==code&&c.GPR.r[2].UD[0]==0x123456789abcdef0&&c.GPR.r[4].UD[1]==0xabcdef;}
    check("Zero, nonzero and negative status words are recorded without fake return values",ok);
    fresh();c.GPR.r[3].UD[0]=4;c.GPR.r[4].UD[0]=0xfedcba9876543210;c.GPR.r[17].UD[1]=0xfedcba9876543210;c.HI.UD[1]=17;c.LO.UD[0]=23;c.fpr[5]=0x7fa12345;c.fcr31=0xa55ac080;program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;auto saved=registers(c);c.run(1);
    check("Exit preserves GPR, FPU, HI/LO and CP0 state without a syscall exception",c.stop==Stop::Exited&&registers(c)==saved&&!c.exception.valid&&!c.exception_count);
    fresh();program(c,entry,{0x24030004,12,0xae220000,13});c.GPR.r[17].UD[0]=marker;c.GPR.r[2].UD[0]=99;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(100);
    check("Nonreturning Exit never executes the following guest store",c.stop==Stop::Exited&&!word(c,marker)&&c.pc==entry+8&&c.instructions==3);
    fresh();ok=!s.kernel()->set_process_exit(false)&&s.kernel()->process_exit().enabled;check("Process exit policy cannot be changed after SetupThread",ok);
    auto setup_worker=[&]{fresh();program(c,sema,{0,3,0,0,0,0});service(64,sema);service(41,1,1);program(c,descriptor,{0,worker,0x400000,0x1000,0x200000,0,0,0,0});service(32,descriptor);program(c,worker,{0x24030044,0x24040001,12,13});program(c,entry+4,{13});service(34,2);c.run(100);return c.stop==Stop::Break&&s.kernel()->current_thread()==1&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Waiting;};
    ok=setup_worker();service(116,55,callback);service(116,300,callback);service(16,11,callback,0xffffffffu);service(18,5,callback,0);ok &= service(4)==Stop::Exited;const auto retired=s.kernel()->process_exit();
    check("Exit retires a waiting worker, semaphore and all owned callback families",ok&&retired.threads==2&&retired.semaphores==1&&retired.handlers==4&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Dormant&&!s.kernel()->thread(2)->wait_semaphore&&!s.kernel()->thread_saved_pc(2)&&!s.kernel()->semaphore(1)&&!s.kernel()->handler(55)&&!s.kernel()->intc_size()&&!s.kernel()->dmac_size());
    fresh();service(41,1,1);program(c,descriptor,{0,worker,0x400000,0x1000,0x200000,0,0,0,0});service(32,descriptor);service(34,2);before=resources(*s.kernel());
    check("A worker cannot use the root-only terminal policy",s.kernel()->current_thread()==2&&service(4)==Stop::Exception&&resources(*s.kernel())==before);
    ok=true;for(unsigned mode=0;mode<3;++mode){fresh();if(mode==0)c.exception_mode=ExceptionMode::Vector;if(mode==1)c.cp0.status|=Cpu::status_exl;if(mode==2)c.cp0.status|=Cpu::status_erl;before=resources(*s.kernel());service(4);ok &= !s.kernel()->process_exit().complete&&resources(*s.kernel())==before;}
    check("Vector, EXL and ERL modes retain exception handling and resource ownership",ok);
    fresh();program(c,entry,{0x10000002,12,0,13});c.GPR.r[3].UD[0]=4;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;before=resources(*s.kernel());c.run(3);
    check("Delay-slot KExit remains an exception with the original BD/EPC",c.stop==Stop::Exception&&(c.cp0.cause&0x80000000)&&c.cp0.epc==entry&&resources(*s.kernel())==before);
    fresh();program(c,entry,{0x54000001,12,13});c.GPR.r[3].UD[0]=4;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;before=resources(*s.kernel());c.run(10);
    check("Annulled likely-branch syscall does not terminate the process",c.stop==Stop::Break&&resources(*s.kernel())==before);
    fresh();++c.exception_count;before=resources(*s.kernel());check("Stale exception epoch cannot retire the process",service(4)==Stop::Exception&&resources(*s.kernel())==before);
    fresh();program(c,entry,{0x4c});c.GPR.r[3].UD[0]=4;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;before=resources(*s.kernel());c.run(1);
    check("Noncanonical syscall encoding remains unhandled",c.stop==Stop::Exception&&resources(*s.kernel())==before);
    fresh();c.GPR.r[3].UD[0]=4;c.GPR.r[4].UD[0]=0;program(c,callback,{0x03e00008,0});service(116,4,callback);const auto updates=s.kernel()->dispatches();service(4);c.run(3);
    check("Guest SetSyscall override keeps precedence over terminal HLE",!s.kernel()->process_exit().complete&&s.kernel()->dispatches()==updates+1&&s.kernel()->returns()==1);
    fresh();program(c,callback,{0x24030004,12,0x03e00008,0});service(116,55,callback);service(55);c.run(1);before=resources(*s.kernel());c.run(1);
    check("Nested guest callback cannot trigger root process retirement",c.stop==Stop::Exception&&resources(*s.kernel())==before&&!s.kernel()->process_exit().complete&&s.kernel()->depth()==1);
    fresh();program(c,callback,{0x24030004,12,0x03e00008,0});service(16,11,callback,0xffffffffu);service(20,11);c.cp0.status=0x10401;c.request_intc(11);c.stop=Stop::Running;c.step();c.run(1);before=resources(*s.kernel());c.run(1);
    check("Interrupt callback cannot trigger root process retirement",c.stop==Stop::Exception&&resources(*s.kernel())==before&&!s.kernel()->process_exit().complete&&s.kernel()->interrupt_active());
    fresh();program(c,descriptor,{12});c.GPR.r[3].UD[0]=4;c.pc=descriptor;c.next_pc=descriptor+4;c.stop=Stop::Running;before=resources(*s.kernel());c.run(1);
    check("Syscall outside original executable image is not accepted as process exit",c.stop==Stop::Exception&&resources(*s.kernel())==before);
    fresh();c.write(Cpu::intc_mask_address,4,1u<<11);c.request_intc(11);service(4);before=resources(*s.kernel());saved=registers(c);const auto ticks=c.timers()->cycles(),ins=c.instructions;for(u64 budget:{0u,1u,4096u})c.run(budget);
    check("Repeated runs and pending IRQs cannot revive or advance an exited root",c.stop==Stop::Exited&&resources(*s.kernel())==before&&registers(c)==saved&&c.instructions==ins&&c.timers()->cycles()==ticks&&!c.step());
    check("Owned root is dormant and all active process ownership is released",!s.kernel()->root().active&&!s.kernel()->heap().active&&!s.kernel()->current_thread()&&s.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Dormant&&!s.kernel()->thread_saved_pc(1)&&s.kernel()->process_exit().threads==1);
    auto old=s.kernel();fresh();check("Reload creates a new process without altering the retired owner",s.kernel()!=old&&!s.kernel()->process_exit().complete&&old->process_exit().complete&&old->thread(1)->state==BootstrapKernel::ThreadState::Dormant);
    std::printf("PROCESS EXIT %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

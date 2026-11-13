// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,worker=entry+0x80,other=entry+0xc0,descriptor=0x300000,sema=0x300080,log=0x300200,stack=0x400000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> regs(const Cpu& c){
    std::vector<u64> r;for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(const auto* g:{&c.HI,&c.LO}){r.push_back(g->UD[0]);r.push_back(g->UD[1]);}
    for(auto f:c.fpr)r.push_back(f);
    for(u32 x:{c.sa,c.fpu_acc,c.fcr31,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.error_epc,c.cp0.bad_vaddr,c.cp0_config()})r.push_back(x);
    return r;
}
std::vector<u64> table(const BootstrapKernel& k){
    std::vector<u64> r{k.current_thread(),k.context_switches(),k.thread_blocks(),k.thread_wakes(),k.blocked_stops()};
    for(const auto& t:k.threads())for(u64 x:{u64(t.id),u64(t.state),u64(t.entry),u64(t.stack_base),u64(t.stack_size),u64(t.gp),u64(t.priority),u64(t.initial_priority),u64(t.argument),u64(t.wait_semaphore),t.order,t.wait_order,t.runs,t.blocks,u64(k.thread_saved_pc(t.id)),u64(k.thread_saved_sp(t.id))})r.push_back(x);
    for(const auto& s:k.semaphores())for(u32 x:{s.id,s.count,s.maximum,s.initial,s.option})r.push_back(x);
    r.push_back(k.semaphore_updates());r.push_back(k.semaphore_queries());return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=regs(c);auto t=table(*c.bootstrap());r.insert(r.end(),t.begin(),t.end());
    for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),u64(c.stop),c.instructions,c.exception_count,u64(c.intc_status()),u64(c.intc_mask()),c.timers()?c.timers()->cycles():0,c.bootstrap()->handled_calls()})r.push_back(x);
    for(unsigned n=0;n<12;++n)r.push_back(word(c,log+n*4));
    return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s THREAD %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 a0=0,u32 a1=0){c.write(entry,4,12);c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a0;c.GPR.r[5].UD[0]=a1;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;c.run(1);};
    auto fresh=[&](bool root=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        c.zero_ram(descriptor,1024);if(!root)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=worker;
        service(60,0x200000,0xffffffffu);if(!args||!s.kernel()->root().active)return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];return true;
    };
    auto make=[&](u32 at,u32 function,u32 base,u32 size,u32 priority,u32 gp=0x200000){program(c,at,{0xdeadbeef,function,base,size,gp,priority,0x87654321,0xabcdef01,0xfedcba98});};
    auto create=[&](u32 priority=0,u32 function=worker,u32 base=stack){make(descriptor,function,base,0x1000,priority);service(32,descriptor);return s32(c.GPR.r[2].UL[0]);};
    auto finish=[&]{unsigned rounds=0;while((c.stop==Stop::Running||c.stop==Stop::Budget)&&++rounds<1000)c.run(100);};
    auto start=[&](u32 id,u32 arg=0){program(c,entry+4,{13});service(34,id,arg);};
    auto priority=[&](u32 id,u32 value){service(41,id,value);return s32(c.GPR.r[2].UL[0]);};
    auto semaphore=[&]{program(c,sema,{0,3,0,0,0,0});service(64,sema);};
    const std::vector<u32> wait_code={0x00808025,0x24040001,0x24030044,12,0xae020000,0x03e00008,0};
    auto blocked_worker=[&]{fresh();semaphore();create();priority(1,1);program(c,worker,wait_code);start(2,log);finish();return c.stop==Stop::Break&&s.kernel()->current_thread()==1&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Waiting;};
    auto irq=[&]{program(c,other,{0x24040001,0x2403ffbd,12,0x00001025,0x03e00008,0});c.GPR.r[6].UD[0]=0xffffffffu;c.GPR.r[7].UD[0]=0;service(16,11,other);};
    fresh();check("SetupThread establishes one running root and stable identity",s.kernel()->current_thread()==1&&s.kernel()->thread(1)&&s.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Running&&s.kernel()->thread(1)->runs==1);
    bool ok=true;for(u32 op:{32u,33u,34u,35u,41u,43u,u32(-47)}){fresh(false);service(op,descriptor);ok &= c.stop==Stop::Exception&&!s.kernel()->current_thread();}
    check("Thread APIs require an initialized root process",ok);
    fresh();make(descriptor,worker,stack,0x1000,3,0x80012340);std::vector<u32> input;for(unsigned n=0;n<9;++n)input.push_back(word(c,descriptor+4*n));c.GPR.r[2].UD[1]=0xabcdef0123456789ULL;service(32,descriptor);const auto child=s.kernel()->thread(2);
    check("Create validates selected fields and returns a dormant child handle",child&&child->state==BootstrapKernel::ThreadState::Dormant&&child->entry==worker&&child->stack_base==stack&&child->gp==0x80012340&&child->priority==3&&c.GPR.r[2].UD[0]==2&&c.GPR.r[2].UD[1]==0xabcdef0123456789ULL);
    ok=true;for(unsigned n=0;n<9;++n)ok &= word(c,descriptor+4*n)==input[n];
    check("Create preserves descriptor bytes and ignores uninitialized SDK fields",ok);
    auto before=table(*s.kernel());ok=true;for(u32 at:{0u,descriptor+1,Cpu::ram_size-32,0xfffffff0u,Cpu::scratch_base,Cpu::rom_base,0x10001810u,BootstrapKernel::thread_exit_pc}){service(32,at);ok &= c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before;}
    check("Incomplete, unaligned and non-RAM thread descriptors reject atomically",ok&&c.timers()->reads()==0);
    fresh();ok=true;for(u32 fn:{0u,worker+1,0x101000u,0x200000u,Cpu::scratch_base,BootstrapKernel::thread_exit_pc}){make(descriptor,fn,stack,0x1000,0);before=table(*s.kernel());service(32,descriptor);ok &= c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before;}
    check("Invalid executable entry addresses cannot reserve a thread",ok);
    ok=true;for(auto span:{std::array<u32,2>{stack+1,0x1000},{stack,0x1001},{stack,0x100},{0xfffffff0u,0x1000},{Cpu::ram_size-0x100,0x1000},{Cpu::scratch_base,0x1000},{entry,0x1000},{descriptor,0x1000},{s.kernel()->root().stack_base,0x1000}}){make(descriptor,worker,span[0],span[1],0);before=table(*s.kernel());service(32,descriptor);ok &= c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before;}
    check("Stack guards cover alignment, size, code, descriptor, root and mapping overlap",ok);
    fresh();make(descriptor,worker,stack,0x1000,128);service(32,descriptor);check("Priority must fit the selected0..127 range",c.GPR.r[2].UD[0]==~u64(0)&&!s.kernel()->thread(2));
    fresh();ok=create()==2&&create(0,worker,stack+0x800)==-1&&create(0,worker,stack+0x1000)==3;
    check("Stacks remain reserved by dormant children until deletion",ok);
    fresh();ok=create(0,worker+0x80000000u,stack+0xa0000000u)==2;make(descriptor,other,stack+0x2000,0x1000,1);service(32,descriptor+0x80000000u);
    check("Validated code, stack and descriptor KSEG aliases are accepted",ok&&c.GPR.r[2].UD[0]==3);
    fresh();ok=true;for(unsigned n=0;n<BootstrapKernel::thread_slots-1;++n)ok &= create(n,worker,stack+n*0x2000)==s32(n+2);before=table(*s.kernel());ok &= create(0,worker,stack+0x10000)==-1&&table(*s.kernel())==before;service(33,2);ok &= c.GPR.r[2].UD[0]==2&&create(0,worker,stack)==9;
    check("Eight total thread slots enforce capacity and non-repeating retired IDs",ok);
    fresh();create(0);program(c,worker,{0x03e00008,0});start(2,0x80000055);
    check("Equal-priority Start leaves the root running and returns the child handle",s.kernel()->current_thread()==1&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Ready&&c.GPR.r[2].UD[0]==2&&s.kernel()->context_switches()==0);
    before=table(*s.kernel());service(34,2,42);check("Starting an already ready thread rejects without queue changes",c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before);
    service(41,1,1);
    check("Priority change dispatches the higher-priority child at its real entry",s.kernel()->current_thread()==2&&c.pc==worker&&s.kernel()->context_switches()==1&&s.kernel()->root().priority==1);
    check("Fresh child ABI has its own SP, FP, GP, signed32 argument and immutable exit RA",c.GPR.r[29].UD[0]==stack+0x1000-32&&c.GPR.r[30].UD[0]==c.GPR.r[29].UD[0]&&c.GPR.r[28].UD[0]==0x200000&&c.GPR.r[4].UD[0]==0xffffffff80000055ULL&&c.GPR.r[31].UD[0]==BootstrapKernel::thread_exit_pc&&c.GPR.r[4].UD[1]==0);
    program(c,entry+4,{13});finish();check("Guest JR/slot/exit gate makes a child dormant and restores root continuation",c.stop==Stop::Break&&s.kernel()->current_thread()==1&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Dormant&&s.kernel()->context_switches()==2&&!c.exception_count);
    start(2,99);finish();check("A dormant child can restart with a fresh argument and initial priority",c.stop==Stop::Break&&s.kernel()->thread(2)->runs==2&&s.kernel()->thread(2)->argument==99&&s.kernel()->thread(2)->priority==0);
    service(33,2);before=table(*s.kernel());service(33,2);check("Deleting a dormant child retires its ID and repeated deletion fails",!s.kernel()->thread(2)&&c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before);
    fresh();create();before=table(*s.kernel());service(33,1);ok=c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before;start(2);before=table(*s.kernel());service(33,2);ok &= c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before;
    check("Root and ready-thread deletion do not destroy runnable ownership",ok);
    fresh();create();priority(1,1);program(c,worker,{0x24030023,12});start(2);finish();check("Explicit ExitThread switches back without returning to the worker",c.stop==Stop::Break&&s.kernel()->current_thread()==1&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Dormant);
    fresh();create();priority(1,1);program(c,worker,{0x40888000,0x03e00008,0});
    for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x123400000000ULL+n;c.GPR.r[n].UD[1]=0xabcdef0000000000ULL+n;}
    c.GPR.r[3].UD[0]=34;c.GPR.r[4].UD[0]=2;c.GPR.r[5].UD[0]=0x55;c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;c.sa=17;c.fpu_acc=0x12345678;c.fcr31=0x800000;for(unsigned n=0;n<32;++n)c.fpr[n]=n*0x10203;
    auto expected=regs(c);expected[4]=2;start(2,0x55);
    for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=100+n;c.GPR.r[n].UD[1]=200+n;}c.GPR.r[31].UD[0]=BootstrapKernel::thread_exit_pc;c.GPR.r[8].UD[0]=0x12345678;c.HI={};c.LO={};for(auto& f:c.fpr)f=0;c.sa=c.fpu_acc=c.fcr31=0;c.cp0.status=0x10410;c.cp0.cause=0x888;c.cp0.epc=0x1234;c.cp0.bad_vaddr=0x5678;c.cp0.error_epc=0x9abc;finish();
    check("Context switches restore every128-bit lane, HI/LO, COP1, SA, CP0 and Config",c.stop==Stop::Break&&regs(c)==expected&&s.kernel()->current_thread()==1);
    fresh();create(0);create(0,other,stack+0x2000);program(c,worker,{0x3c080030,0x24090002,0xad090200,0x03e00008,0});program(c,other,{0x3c080030,0x24090003,0xad090204,0x03e00008,0});start(2);start(3);service(43,0);program(c,entry+4,{13});finish();
    check("Equal-priority rotation runs ready children in FIFO order",c.stop==Stop::Break&&word(c,log)==2&&word(c,log+4)==3&&s.kernel()->current_thread()==1&&s.kernel()->context_switches()==3);
    check("Normal and explicit interrupt-safe GetThreadId report current ownership",(service(47),c.GPR.r[2].UD[0]==1)&&(service(u32(-47)),c.GPR.r[2].UD[0]==1));
    fresh();create();priority(1,1);program(c,worker,{0x2403002f,12,0x3c080030,0xad020200,0x2403ffd1,12,0xad020204,0x03e00008,0});start(2);finish();
    check("Both GetThreadId variants return the active child rather than the root ID",c.stop==Stop::Break&&word(c,log)==2&&word(c,log+4)==2&&s.kernel()->current_thread()==1);
    ok=blocked_worker();check("A real worker blocks on an empty semaphore and resumes its root",ok&&s.kernel()->thread_blocks()==1&&s.kernel()->semaphore_waiters(1)==1&&s.kernel()->context_switches()==2&&s.kernel()->thread_saved_pc(2)==worker+16);
    service(71,1,descriptor);check("ReferSemaStatus reports actual blocked waiter count",word(c,descriptor+12)==1);
    service(66,1);finish();check("Signal hands a token directly to a waiter and preempts to higher priority",c.stop==Stop::Break&&word(c,log)==1&&s.kernel()->thread_wakes()==1&&s.kernel()->semaphore(1)->count==0&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Dormant&&s.kernel()->context_switches()==4);
    blocked_worker();before=table(*s.kernel());service(33,2);check("A waiting thread cannot be deleted through the dormant-only API",c.GPR.r[2].UD[0]==~u64(0)&&table(*s.kernel())==before);
    blocked_worker();service(65,1);finish();check("Deleting a semaphore wakes its waiter with a signed error",c.stop==Stop::Break&&word(c,log)==0xffffffffu&&!s.kernel()->semaphore(1)&&s.kernel()->semaphore_waiters(1)==0);
    fresh();semaphore();create();create(0,worker,stack+0x2000);priority(1,2);program(c,worker,wait_code);start(2,log);finish();start(3,log+4);finish();ok=s.kernel()->semaphore_waiters(1)==2;service(66,1);finish();ok &= word(c,log)==1&&word(c,log+4)==0&&s.kernel()->semaphore_waiters(1)==1;service(66,1);finish();
    check("Multiple blocked threads receive direct handoff in FIFO wait order",ok&&word(c,log+4)==1&&s.kernel()->thread_wakes()==2&&s.kernel()->semaphore(1)->count==0);
    fresh();semaphore();create();create(0,worker,stack+0x2000);priority(1,2);program(c,worker,wait_code);start(2,log);finish();start(3,log+4);finish();service(65,1);finish();
    check("Semaphore deletion releases all waiters before retiring the resource",c.stop==Stop::Break&&word(c,log)==0xffffffffu&&word(c,log+4)==0xffffffffu&&s.kernel()->thread_wakes()==2&&!s.kernel()->semaphore(1));
    blocked_worker();irq();program(c,entry+4,{13});c.write(Cpu::intc_mask_address,4,1u<<11);c.request_intc(11);c.cp0.status=0x10401;c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;c.run(1);c.run(3);
    check("Interrupt-safe Signal wakes a thread while IRQ ownership remains unchanged",s.kernel()->current_thread()==1&&s.kernel()->list_active()&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Ready);
    c.run(4);check("Deferred IRQ wakeup dispatches only after the protected IRQ return",s.kernel()->current_thread()==2&&!s.kernel()->list_active()&&s.kernel()->list_returns()==1);finish();
    check("The woken thread completes and returns to the interrupted root",c.stop==Stop::Break&&word(c,log)==1&&s.kernel()->current_thread()==1);
    blocked_worker();irq();program(c,entry+4,{0x10000002,0x2408002a,0x24080007,13});c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;c.run(1);c.attach_timers({});c.write(Cpu::intc_mask_address,4,1u<<11);c.request_intc(11);c.cp0.status=0x10401;c.stop=Stop::Running;c.run(1);c.run(7);
    ok=s.kernel()->current_thread()==1&&c.pc==entry+8&&c.next_pc==entry+16&&c.delay_slot;c.run(1);ok &= s.kernel()->current_thread()==2&&s.kernel()->thread_saved_pc(1)==entry+16;finish();
    check("Deferred switches preserve the interrupted delay slot even without a clock device",ok&&c.stop==Stop::Break&&c.GPR.r[8].UD[0]==42&&c.fault_pc==entry+16);
    blocked_worker();program(c,other,{0x24040001,0x24030042,12,0x03e00008,0});service(116,90,other);program(c,entry+4,{13});service(90);c.run(3);
    check("A guest syscall capsule defers scheduling after waking a thread",s.kernel()->current_thread()==1&&s.kernel()->depth()==1&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Ready);
    finish();check("The syscall return restores its caller before handing off CPU ownership",c.stop==Stop::Break&&s.kernel()->current_thread()==1&&s.kernel()->depth()==0&&s.kernel()->returns()==1&&word(c,log)==1);
    fresh();semaphore();service(68,1);check("No runnable thread produces a distinct blocked stop without CPU exception",c.stop==Stop::Blocked&&s.kernel()->current_thread()==0&&s.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Waiting&&!c.exception_count&&s.kernel()->blocked_stops()==1);
    auto snapshot=state(c);ok=!c.step()&&c.run(100)==Stop::Blocked&&state(c)==snapshot;
    check("Blocked stops do not burn instructions, clock ticks or repeat queue operations",ok);
    fresh();service(35);check("Root exit with no ready thread is quiescent rather than an invented BREAK",c.stop==Stop::Blocked&&!s.kernel()->current_thread()&&s.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Dormant&&!c.exception_count);
    fresh();u64 value=0;u32 instruction=0;ok=c.read(BootstrapKernel::thread_exit_pc,4,value)&&value==BootstrapKernel::thread_exit_opcode&&c.instruction_word(BootstrapKernel::thread_exit_pc,instruction)&&instruction==value;
    ok &= !c.write(BootstrapKernel::thread_exit_pc,4,0)&&!c.zero_ram(BootstrapKernel::thread_exit_pc,4)&&!c.mapped(BootstrapKernel::thread_exit_pc+4,4);
    check("Thread epilogue is an isolated immutable observed instruction",ok);
    c.pc=BootstrapKernel::thread_exit_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);check("The root cannot forge a child-function return",c.stop==Stop::Exception&&s.kernel()->current_thread()==1&&s.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Running);
    fresh();create();priority(1,1);program(c,worker,{0x2403ffff,BootstrapKernel::thread_exit_opcode});start(2);finish();check("Copied epilogue opcode does not select ExitThread at an ordinary PC",c.stop==Stop::Exception&&s.kernel()->current_thread()==2&&s.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Running);
    fresh();create();priority(1,1);start(2);c.pc=BootstrapKernel::thread_exit_pc;c.next_pc=c.pc+4;c.delay_slot=true;c.run(1);check("Delay-slot child return retains BD and active thread ownership",c.stop==Stop::Exception&&c.cp0.cause==0x80000020&&s.kernel()->current_thread()==2);
    fresh();create();priority(1,1);program(c,worker,{0x2403ffff,12});start(2);finish();c.cp0.status=0;c.stop=Stop::Running;c.pc=BootstrapKernel::thread_exit_pc;c.next_pc=c.pc+4;c.run(1);
    check("A new thread fault cannot be erased by switching to a saved context",c.exception_count==2&&s.kernel()->current_thread()==2&&s.kernel()->context_switches()==1);
    fresh();create();priority(1,1);program(c,worker,{0x48000000});start(2);finish();check("Unsupported worker instructions stop at their actual PC",c.stop==Stop::Unsupported&&c.fault_pc==worker&&s.kernel()->current_thread()==2);
    auto prepare=[&]{fresh();semaphore();make(descriptor,worker,stack,0x1000,0);program(c,worker,wait_code);program(c,entry,{0x3c040030,0x24030020,12,0x00408025,0x24040001,0x24050001,0x24030029,12,0x02002025,0x3c050030,0x34a50200,0x24030022,12,0x24040001,0x24030042,12,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;};
    prepare();finish();const auto final=state(c);ok=c.stop==Stop::Break&&word(c,log)==1&&s.kernel()->context_switches()==4;
    for(u32 budget:{1u,2u,3u,7u}){prepare();unsigned rounds=0;while((c.stop==Stop::Running||c.stop==Stop::Budget)&&++rounds<1000)c.run(budget);ok &= state(c)==final;}
    prepare();while(c.step()){};ok &= state(c)==final;check("Run, step and small budgets agree over creation, blocking, wakeup and return",ok);
    blocked_worker();auto held=s.kernel();before=table(*held);check("Rejected reload preserves runnable and waiting process state",!s.load_file("",ExceptionMode::Stop,error,true)&&s.kernel()==held&&table(*held)==before);
    check("Accepted reload resets all process threads and ownership",s.load_file(argv[1],ExceptionMode::Stop,error,true)&&s.kernel()!=held&&!s.kernel()->current_thread()&&!s.kernel()->thread(1)&&held->thread(2));
    fresh();create();held=s.kernel();c.reset();instruction=123;check("Reset detaches thread state and the epilogue without mutating snapshots",!c.bootstrap()&&!c.instruction_word(BootstrapKernel::thread_exit_pc,instruction)&&instruction==123&&held->thread(2));
    s.load_file(argv[1],ExceptionMode::Stop,error);service(32,descriptor);check("Raw ELF execution retains native CreateThread exceptions",c.stop==Stop::Exception&&c.cp0.cause==0x20&&!c.bootstrap());
    std::printf("THREAD SCHEDULER %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

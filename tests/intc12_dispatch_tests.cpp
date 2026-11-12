// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,callback=entry+0x80,second=entry+0xc0,marker=0x300000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 word:words){c.write(at,4,word);at+=4;}}
std::vector<u64> regs(const Cpu& c){
    std::vector<u64> r;for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(const auto* g:{&c.HI,&c.LO}){r.push_back(g->UD[0]);r.push_back(g->UD[1]);}
    for(auto f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.error_epc,c.cp0.bad_vaddr,c.cp0_config()})r.push_back(v);
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=regs(c);auto k=c.bootstrap();u64 word=0;c.read(marker,4,word);
    for(u64 v:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),c.instructions,c.exception_count,u64(c.intc_status()),u64(c.intc_mask()),c.timers()->cycles(),k->interrupts(),k->interrupt_returns(),k->dispatches(),k->returns(),word})r.push_back(v);
    return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s INTC12 %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id){c.write(entry,4,12);c.GPR.r[3].UD[0]=id;c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        c.zero_ram(marker,4);
        if(!root)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[4].UD[0]=0x200000;c.GPR.r[5].UD[0]=~u64(0);c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=callback;
        if(!args||!service(60))return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];return true;
    };
    auto install=[&](u32 target,u32 id=300){c.GPR.r[4].UD[0]=id;c.GPR.r[5].UD[0]=target;return service(116);};
    auto arm=[&]{c.write(Cpu::intc_mask_address,4,1u<<12);c.request_intc(12);c.cp0.status=0x10401;c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;c.delay_slot=false;};
    auto enter=[&]{arm();const auto n=c.instructions;return c.run(1)==Stop::Budget&&c.instructions==n&&c.pc==callback&&s.kernel()->interrupt_active();};
    auto finish=[&]{while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(100);};
    fresh();check("Root starts without an INTC12 callback or active context",!s.kernel()->intc12_handler()&&!s.kernel()->interrupts()&&!s.kernel()->interrupt_active());
    fresh(false);check("Registration requires SetupThread",!install(callback)&&c.stop==Stop::Exception&&!s.kernel()->interrupt_updates());
    fresh();c.GPR.r[2].UD[1]=0xabcdef1234567890ULL;
    check("ID300 has separate storage and preserves the upper return lane",install(callback)&&s.kernel()->intc12_handler()==callback&&!s.kernel()->handler(300)&&!s.kernel()->table_updates()&&s.kernel()->interrupt_updates()==1&&c.GPR.r[2].UD[0]==0&&c.GPR.r[2].UD[1]==0xabcdef1234567890ULL);
    check("Replacement and removal preserve ordinary syscall entries",install(second)&&install(0)&&!s.kernel()->intc12_handler()&&s.kernel()->interrupt_updates()==3&&!s.kernel()->table_updates());
    bool ok=true;for(u32 address:{callback+1,0x101000u,0x200000u,0x90000u,Cpu::scratch_base,Cpu::rom_base,BootstrapKernel::return_pc,BootstrapKernel::interrupt_return_pc}){fresh();install(callback);ok &= !install(address)&&s.kernel()->intc12_handler()==callback&&s.kernel()->interrupt_updates()==1;}
    check("Invalid registrations reject transactionally",ok);
    ok=true;for(u32 address:{callback+0x80000000u,callback+0xa0000000u,0x80070000u,0x8008fffcu}){fresh();ok &= install(address)&&s.kernel()->intc12_handler()==address;}
    check("Executable aliases and SDK work-window bounds are accepted",ok);
    ok=true;for(u32 id:{256u,299u,301u,0xffffffffu}){fresh();ok &= !install(callback,id)&&!s.kernel()->intc12_handler()&&!s.kernel()->interrupt_updates();}
    check("Other special IDs do not alias INTC12",ok);
    fresh();install(callback);program(c,callback,{0x3c080030,0x2409002a,0xad090000,0x0000000f,0x42000038,0x03e00008,0});program(c,entry+4,{13});
    const auto n=c.instructions;ok=enter();
    check("Enabled pending INTC12 enters without fetching or advancing the clock",ok&&c.instructions==n&&c.timers()->cycles()==n&&c.GPR.r[31].UD[0]==BootstrapKernel::interrupt_return_pc&&!(c.cp0.status&0x1b)&&!c.intc_status()&&!c.exception_count);
    finish();u64 word=0;c.read(marker,4,word);
    check("Guest stores and SDK ExitHandler sync/EI/JR preserve the interrupted state",c.stop==Stop::Break&&word==42&&c.fault_pc==entry+4&&c.cp0.status==0x10401&&!s.kernel()->interrupt_active()&&s.kernel()->interrupt_returns()==1&&!c.exception_count);
    fresh();install(callback);program(c,callback,{0x03e00008,0});arm();
    for(unsigned i=1;i<32;++i){c.GPR.r[i].UD[0]=0x123400000000ULL+i;c.GPR.r[i].UD[1]=0xabcdef0000000000ULL+i;}
    c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;c.fpu_acc=17;c.fcr31=23;c.sa=19;
    for(unsigned i=0;i<32;++i)c.fpr[i]=i*0x10203;
    c.cp0.cause=0x800;c.cp0.epc=0x1234;c.cp0.error_epc=0x5678;c.cp0.bad_vaddr=0x9abc;
    auto expected=regs(c);c.run(1);
    for(unsigned i=1;i<32;++i){c.GPR.r[i].UD[0]=100+i;c.GPR.r[i].UD[1]=200+i;}
    c.GPR.r[31].UD[0]=BootstrapKernel::interrupt_return_pc;c.HI={};c.LO={};for(auto& f:c.fpr)f=0;
    c.fpu_acc=c.fcr31=c.sa=0;c.cp0={};c.run(3);
    check("Interrupt return restores every register lane including v0, HI/LO, COP1 and CP0",regs(c)==expected&&c.pc==entry+4&&!s.kernel()->interrupt_active());
    fresh();install(callback);program(c,callback,{0x03e00008,0});program(c,entry+4,{0x10000002,0x2408002a,0x24080007,13});
    c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;c.run(1);c.stop=Stop::Running;c.cp0.status=0x10401;c.write(Cpu::intc_mask_address,4,1u<<12);c.request_intc(12);
    c.run(1);c.run(3);
    ok=c.pc==entry+8&&c.next_pc==entry+16&&c.delay_slot;c.run(10);
    check("Interrupt before a delay slot restores its exact target and executes it once",ok&&c.stop==Stop::Break&&c.GPR.r[8].UD[0]==42&&c.fault_pc==entry+16);
    fresh();install(callback);program(c,callback,{0x03e00008,0});arm();c.request_intc(9);c.run(1);
    check("Acknowledgement clears only delivered INTC12 and keeps masked pending bits",c.pc==callback&&c.intc_status()==(1u<<9));
    fresh();install(callback);arm();c.write(Cpu::intc_mask_address,4,1u<<9);c.request_intc(9);c.run(1);
    check("Mixed enabled sources use native exception without consuming either latch",c.stop==Stop::Exception&&c.cp0.cause==0x400&&c.intc_status()==((1u<<12)|(1u<<9))&&!s.kernel()->interrupts());
    fresh();arm();c.run(1);
    check("An unregistered source keeps the native exception contract",c.stop==Stop::Exception&&!s.kernel()->interrupts()&&c.intc_status()==(1u<<12));
    ok=true;for(u32 status:{0x10400u,0x10001u,0x401u,0x10403u,0x10405u}){fresh();install(callback);arm();c.cp0.status=status;program(c,entry+4,{0});const auto before=c.instructions;c.run(1);ok &= !s.kernel()->interrupts()&&c.instructions==before+1&&c.intc_status()==(1u<<12);}
    check("IE, EIE, IM2, EXL and ERL remain live entry guards",ok);
    fresh();install(callback);arm();c.exception_mode=ExceptionMode::Vector;c.run(1);
    check("Vector mode uses the ordinary CP0 vector and no HLE callback",c.pc==0x80000200&&c.exception.dispatched&&!s.kernel()->interrupts());
    fresh();install(callback);program(c,callback,{0x2403007f,12,0x03e00008,0});program(c,entry+4,{13});enter();finish();
    check("Interrupt handlers may call selected native HLE services",c.stop==Stop::Break&&s.kernel()->interrupt_returns()==1&&c.GPR.r[2].UD[0]==0&&!c.exception_count);
    fresh();install(second,90);install(callback);program(c,callback,{0x2403005a,12,0x03e00008,0});program(c,second,{0x2402002a,0x03e00008,0});program(c,entry+4,{13});enter();finish();
    check("Nested custom syscalls finish before the interrupted context returns",c.stop==Stop::Break&&s.kernel()->dispatches()==1&&s.kernel()->returns()==1&&s.kernel()->interrupt_returns()==1&&!s.kernel()->depth());
    fresh();install(second,90);install(callback);program(c,second,{0x2402002a,0x03e00008,0});program(c,callback,{0x03e00008,0});service(90);program(c,entry+4,{13});c.cp0.status=0x10401;c.write(Cpu::intc_mask_address,4,1u<<12);c.request_intc(12);c.stop=Stop::Running;finish();
    check("An IRQ can interrupt and resume an outstanding syscall capsule",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==42&&s.kernel()->returns()==1&&s.kernel()->interrupt_returns()==1&&!s.kernel()->depth());
    fresh();install(second,90);install(callback);service(90);c.cp0.status=0x10401;c.write(Cpu::intc_mask_address,4,1u<<12);c.request_intc(12);c.stop=Stop::Running;c.run(1);c.pc=BootstrapKernel::return_pc;c.next_pc=c.pc+4;c.run(1);
    check("IRQ cannot pop the interrupted syscall through its return gate",c.stop==Stop::Exception&&s.kernel()->depth()==1&&!s.kernel()->returns()&&s.kernel()->interrupt_active());
    fresh();install(second,90);install(callback);program(c,callback,{0x2403005a,12});enter();c.run(2);c.pc=BootstrapKernel::interrupt_return_pc;c.next_pc=c.pc+4;c.run(1);
    check("IRQ return cannot bypass an outstanding nested syscall",c.stop==Stop::Exception&&s.kernel()->depth()==1&&!s.kernel()->interrupt_returns());
    fresh();install(callback);program(c,callback,{0x24030074,0x2404012c,0x00002825,12,0x03e00008,0});program(c,entry+4,{13});enter();finish();
    check("Unregistration during a handler persists after its active return",c.stop==Stop::Break&&!s.kernel()->intc12_handler()&&s.kernel()->interrupt_returns()==1&&s.kernel()->interrupt_updates()==2);
    fresh();u64 value=0;u32 op=0;
    ok=c.read(BootstrapKernel::interrupt_return_pc,4,value)&&value==BootstrapKernel::interrupt_return_opcode&&c.instruction_word(BootstrapKernel::interrupt_return_pc,op)&&op==value;
    ok &= !c.write(BootstrapKernel::interrupt_return_pc,4,0)&&!c.zero_ram(BootstrapKernel::interrupt_return_pc,4)&&!c.mapped(BootstrapKernel::interrupt_return_pc+4,4);
    check("IRQ gate is immutable, observable and isolated from adjacent bytes",ok);
    c.pc=BootstrapKernel::interrupt_return_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);
    check("Unarmed IRQ gate raises a normal syscall exception",c.stop==Stop::Exception&&!s.kernel()->interrupt_returns());
    fresh();install(callback);program(c,callback,{0x2403ffff,BootstrapKernel::interrupt_return_opcode});enter();c.run(2);
    check("Copied IRQ gate opcode cannot forge an interrupt return",c.stop==Stop::Exception&&s.kernel()->interrupt_active()&&!s.kernel()->interrupt_returns());
    fresh();install(callback);enter();c.pc=BootstrapKernel::interrupt_return_pc;c.next_pc=c.pc+4;c.delay_slot=true;c.run(1);
    check("Delay-slot IRQ return preserves the capsule and raises BD",c.stop==Stop::Exception&&c.cp0.cause==0x80000020&&s.kernel()->interrupt_active());
    fresh();install(callback);program(c,callback,{0x2403ffff,12});enter();c.run(2);c.pc=BootstrapKernel::interrupt_return_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);
    check("Return cannot erase a new handler exception",c.exception_count==2&&s.kernel()->interrupt_active()&&!s.kernel()->interrupt_returns());
    fresh();install(callback);program(c,callback,{0x48000000});enter();c.run(1);
    check("Unsupported instructions retain their real handler PC",c.stop==Stop::Unsupported&&c.fault_pc==callback&&s.kernel()->interrupt_active());
    fresh();install(callback);enter();c.request_intc(12);c.cp0.status=0x10401;c.run(1);
    check("Re-enabled nested IRQ falls back instead of overwriting the active capsule",c.stop==Stop::Exception&&s.kernel()->interrupts()==1&&s.kernel()->interrupt_active());
    fresh();install(callback);program(c,callback,{0x1000ffff,0});enter();c.run(17);auto snapshot=state(c);c.stop=Stop::Cancelled;ok=!c.step()&&c.run(100)==Stop::Cancelled&&state(c)==snapshot;
    check("Budgets and cancellation preserve an active IRQ",ok&&s.kernel()->interrupt_active());
    auto prepare=[&]{fresh();install(callback);program(c,callback,{0x3c080030,0x2409002a,0xad090000,0x03e00008,0});program(c,entry+4,{0,0,13});arm();};
    prepare();finish();auto final=state(c);ok=c.stop==Stop::Break;
    for(u32 budget:{1u,2u,3u,7u}){prepare();while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);ok &= state(c)==final;}
    prepare();while(c.step()){};ok &= state(c)==final;
    check("Run, step and small budgets agree across IRQ entry and return",ok);
    fresh();install(callback);program(c,callback,{0x03e00008,0});program(c,entry+4,std::vector<u32>(20,0));c.write(entry+84,4,13);
    c.write(0x10001800,4,0);c.write(0x10001820,4,3);c.write(0x10001810,4,0x180);c.write(Cpu::intc_mask_address,4,1u<<12);c.cp0.status=0x10401;c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;finish();
    check("Real instruction-clock timer3 compare delivers one callback and resumes",c.stop==Stop::Break&&c.timers()->irq_events()==1&&s.kernel()->interrupts()==1&&s.kernel()->interrupt_returns()==1&&c.timers()->cycles()==c.instructions&&!c.exception_count);
    fresh();install(callback);enter();auto held=s.kernel();auto before=state(c);
    check("Rejected reload keeps active interrupt ownership",!s.load_file("",ExceptionMode::Stop,error,true)&&s.kernel()==held&&state(c)==before);
    check("Accepted reload creates a clean interrupt registry",s.load_file(argv[1],ExceptionMode::Stop,error,true)&&s.kernel()!=held&&!s.kernel()->intc12_handler()&&!s.kernel()->interrupt_active()&&held->interrupt_active());
    install(callback);c.reset();op=123;
    check("Reset detaches both protected gates and the callback registry",!c.bootstrap()&&!c.instruction_word(BootstrapKernel::interrupt_return_pc,op)&&op==123);
    s.load_file(argv[1],ExceptionMode::Stop,error);arm();c.run(1);
    check("Raw execution still raises native INTC without the HLE dispatcher",c.stop==Stop::Exception&&c.cp0.cause==0x400&&!c.bootstrap());
    std::printf("INTC12 DISPATCH %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

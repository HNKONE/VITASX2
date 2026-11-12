// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <algorithm>
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,callback=entry+0x80,second=entry+0xc0,marker=0x300000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> regs(const Cpu& c){
    std::vector<u64> r;for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(const auto* g:{&c.HI,&c.LO}){r.push_back(g->UD[0]);r.push_back(g->UD[1]);}
    for(auto f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.error_epc,c.cp0.bad_vaddr,c.cp0_config()})r.push_back(v);
    return r;
}
std::vector<u64> table(const BootstrapKernel& k){
    std::vector<u64> r{ k.intc_updates(),k.intc_size() };
    for(unsigned n=0;n<k.intc_size();++n){const auto h=k.intc_handler(k.intc_order()[n]);for(u32 v:{h->id,h->cause,h->address,h->arg,h->gp})r.push_back(v);}
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=regs(c);auto k=c.bootstrap();auto t=table(*k);r.insert(r.end(),t.begin(),t.end());
    for(u64 v:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),c.instructions,c.exception_count,u64(c.intc_status()),u64(c.intc_mask()),c.timers()->cycles(),k->list_interrupts(),k->list_returns(),k->list_callbacks(),k->list_callback_returns(),k->dispatches(),k->returns()})r.push_back(v);
    for(unsigned i=0;i<12;++i)r.push_back(word(c,marker+i*4));
    return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s INTC-LIST %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id){c.write(entry,4,12);c.GPR.r[3].UD[0]=id;c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        c.zero_ram(marker,4096);
        if(!root)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[4].UD[0]=0x200000;c.GPR.r[5].UD[0]=~u64(0);c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=callback;
        if(!args||!service(60))return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];return true;
    };
    auto add=[&](u32 cause=11,u32 address=callback,u32 next=0xffffffffu,u32 arg=0){c.GPR.r[4].UD[0]=cause;c.GPR.r[5].UD[0]=address;c.GPR.r[6].UD[0]=next;c.GPR.r[7].UD[0]=arg;service(16);return s32(c.GPR.r[2].UL[0]);};
    auto remove=[&](u32 cause,u32 id){c.GPR.r[4].UD[0]=cause;c.GPR.r[5].UD[0]=id;service(17);return s32(c.GPR.r[2].UL[0]);};
    auto mask=[&](u32 cause,u32 id=20){c.GPR.r[4].UD[0]=cause;service(id);return s32(c.GPR.r[2].UL[0]);};
    auto arm=[&](unsigned cause=11){c.write(Cpu::intc_mask_address,4,(1u<<cause)^c.intc_mask());c.request_intc(cause);c.cp0.status=0x10401;c.pc=entry+4;c.next_pc=entry+8;c.delay_slot=false;c.stop=Stop::Running;};
    auto finish=[&]{unsigned rounds=0;while((c.stop==Stop::Running||c.stop==Stop::Budget)&&++rounds<1000)c.run(100);};
    auto logger=[&]{program(c,callback,{0x3c080030,0x8d090000,0x00095080,0x01485021,0xad450004,0x25290001,0xad090000,0x00001025,0x03e00008,0});program(c,entry+4,{13});};
    fresh();check("New root has an empty bounded handler list",!s.kernel()->intc_size()&&!s.kernel()->intc_updates()&&!s.kernel()->list_interrupts());
    fresh(false);add();check("Handler registration before SetupThread retains native syscall failure",c.stop==Stop::Exception&&c.cp0.cause==0x20&&!s.kernel()->intc_size());
    fresh();c.GPR.r[28].UD[0]=0x80023450;c.GPR.r[2].UD[1]=0xaabbccdd11223344ULL;const u32 first=u32(add(11,callback,0,0xfedcba98));const auto h=s.kernel()->intc_handler(first);
    check("Registration returns a positive handle and captures callback, argument and GP",h&&first==1&&h->cause==11&&h->address==callback&&h->arg==0xfedcba98&&h->gp==0x80023450&&c.GPR.r[2].UD[1]==0xaabbccdd11223344ULL);
    auto before=table(*s.kernel());bool ok=true;for(u32 cause:{12u,15u,31u,32u,0xffffffffu})ok &= add(cause)==-1&&table(*s.kernel())==before;
    check("Reserved timer3 and invalid causes return minus one transactionally",ok&&c.GPR.r[2].UD[0]==~u64(0));
    ok=true;for(u32 address:{0u,callback+1,0x101000u,0x200000u,0x90000u,Cpu::scratch_base,Cpu::rom_base,BootstrapKernel::interrupt_return_pc})ok &= add(11,address)==-1&&table(*s.kernel())==before;
    check("Invalid code pointers cannot allocate or link a handler",ok);
    ok=true;for(u32 anchor:{2u,32u,0x80000000u})ok &= add(11,callback,anchor)==-1&&table(*s.kernel())==before;
    check("Unknown insertion anchors leave the queue and allocator untouched",ok&&add()==2);
    fresh();const u32 a=u32(add(11,callback,0xffffffffu,1)),b=u32(add(11,callback,0,2)),d=u32(add(11,callback,a,3));
    check("Front, back and before-ID insertion retain specified order",s.kernel()->intc_order()[0]==b&&s.kernel()->intc_order()[1]==d&&s.kernel()->intc_order()[2]==a);
    const u32 other=u32(add(9,callback,d,9));
    check("Global insertion anchors may belong to another cause",s.kernel()->intc_order()[1]==other&&s.kernel()->intc_order()[2]==d);
    before=table(*s.kernel());check("Wrong-cause and stale removal do not unlink unrelated handlers",remove(10,a)==-1&&remove(11,999)==-1&&table(*s.kernel())==before);
    check("Removal reports remaining callbacks of its cause",remove(11,d)==2&&remove(11,b)==1&&remove(11,a)==0&&s.kernel()->intc_size()==1&&s.kernel()->intc_order()[0]==other);
    check("Retired handles do not repeat when a storage slot is reused",add()==5&&remove(11,a)==-1);
    fresh();ok=true;for(unsigned i=1;i<=BootstrapKernel::intc_slots;++i)ok &= add(11,callback,0xffffffffu,i)==s32(i);
    before=table(*s.kernel());ok &= add()==-1&&table(*s.kernel())==before&&remove(11,1)==31&&add()==33;
    check("All32 slots fill, reject overflow and recover without recycling stale handles",ok);
    fresh();ok=true;for(unsigned cause=0;cause<15;++cause)if(cause!=12){const auto id=u32(add(cause,callback+0x80000000u));ok &= id&&s.kernel()->intc_handler(id)->cause==cause;}
    check("All selected INTC causes and executable KSEG aliases register independently",ok&&s.kernel()->intc_size()==14);
    fresh();ok=mask(11)==1&&mask(11)==0&&mask(11,21)==1&&mask(11,21)==0;
    check("Enable and DisableIntc are idempotent toggle-bus operations",ok&&!c.intc_mask()&&s.kernel()->intc_mask_changes()==2);
    ok=mask(9,u32(-26))==1&&mask(9,u32(-26))==0&&mask(9,u32(-27))==1;
    check("Pinned SDK negative interrupt-safe mask syscalls are selected explicitly",ok&&!c.intc_mask());
    c.request_intc(11);mask(9);const auto pending=c.intc_status();const auto changes=s.kernel()->intc_mask_changes();ok=true;
    for(u32 cause:{15u,31u,32u,0xffffffffu})ok &= mask(cause)==-1&&c.intc_mask()==(1u<<9)&&c.intc_status()==pending&&s.kernel()->intc_mask_changes()==changes;
    check("Invalid mask causes cannot shift or consume pending state",ok);
    fresh();logger();add(11,callback,0xffffffffu,1);add(11,callback,0,2);add(9,callback,0,9);add(11,callback,1,3);arm();const auto n=c.instructions;c.run(1);
    check("A known single source enters without counting an instruction or clock tick",c.pc==callback&&c.instructions==n&&s.kernel()->list_active()&&s.kernel()->list_interrupts()==1&&!c.intc_status()&&!c.exception_count);
    finish();check("Matching callbacks run in queue order and other causes are filtered",c.stop==Stop::Break&&word(c,marker)==3&&word(c,marker+4)==2&&word(c,marker+8)==3&&word(c,marker+12)==1&&s.kernel()->list_returns()==1&&s.kernel()->list_callbacks()==3&&s.kernel()->list_callback_returns()==3);
    fresh();add(11,callback,0,0x80000055);c.GPR.r[28].UD[0]=0x80012340;remove(11,1);add(11,callback,0,0x80000055);
    program(c,callback,{0x3c080030,0xad040000,0xad050004,0xad060008,0xad1c000c,0x00001025,0x03e00008,0});program(c,entry+4,{13});arm();finish();
    check("Selected callback ABI supplies cause, signed32 arg/GP and null native-frame pointer",c.stop==Stop::Break&&word(c,marker)==11&&word(c,marker+4)==0x80000055&&word(c,marker+8)==0&&word(c,marker+12)==0x80012340);
    fresh();add(11,callback);add(11,second);program(c,callback,{0x2402ffff,0x03e00008,0});program(c,second,{0x48000000});program(c,entry+4,{13});arm();finish();
    check("Negative signed32 return terminates the handler chain",c.stop==Stop::Break&&s.kernel()->list_callbacks()==1&&s.kernel()->list_returns()==1);
    fresh();add();add(11,second);program(c,callback,{0x24080077,0x00001025,0x03e00008,0});program(c,second,{0x3c090030,0xad280000,0x00001025,0x03e00008,0});program(c,entry+4,{13});arm();c.GPR.r[8].UD[0]=42;finish();
    check("Each callback starts from the saved interrupted register context",c.stop==Stop::Break&&word(c,marker)==42&&c.GPR.r[8].UD[0]==42);
    fresh();add();program(c,callback,{0x24030011,0x2404000b,0x24050002,12,0x00001025,0x03e00008,0});add(11,second);program(c,second,{0x48000000});program(c,entry+4,{13});arm();finish();
    check("A queued callback removed by guest code is skipped in the active snapshot",c.stop==Stop::Break&&s.kernel()->list_callbacks()==1&&!s.kernel()->intc_handler(2)&&s.kernel()->list_returns()==1);
    fresh();add();program(c,callback,{0x24030011,0x2404000b,0x24050001,12,0x00001025,0x03e00008,0});program(c,entry+4,{13});arm();finish();
    check("A running callback may remove itself and still return safely",c.stop==Stop::Break&&!s.kernel()->intc_size()&&s.kernel()->list_returns()==1);
    fresh();add();program(c,callback,{0x24030010,0x2404000b,0x3c050010,0x34a500c0,0x2406ffff,0x2407002a,12,0x00001025,0x03e00008,0});program(c,second,{0x48000000});program(c,entry+4,{13});arm();finish();
    check("Handlers added during dispatch wait until the next interrupt",c.stop==Stop::Break&&s.kernel()->intc_size()==2&&s.kernel()->list_callbacks()==1);
    fresh();add();add(11,second);program(c,callback,{0x24030011,0x2404000b,0x24050002,12,0x24030010,0x3c050010,0x34a500c0,0x2406ffff,12,0x00001025,0x03e00008,0});program(c,second,{0x48000000});program(c,entry+4,{13});arm();finish();
    check("Remove/reallocate cannot resurrect a stale pending handle",c.stop==Stop::Break&&!s.kernel()->intc_handler(2)&&s.kernel()->intc_handler(3)&&s.kernel()->list_callbacks()==1);
    fresh();add();program(c,callback,{0x2403007f,12,0x00001025,0x03e00008,0});program(c,entry+4,{13});arm();finish();
    check("List callbacks can call native bootstrap services",c.stop==Stop::Break&&!c.exception_count&&s.kernel()->list_returns()==1);
    fresh();add();c.GPR.r[4].UD[0]=90;c.GPR.r[5].UD[0]=second;service(116);program(c,callback,{0x2403005a,12,0x00001025,0x03e00008,0});program(c,second,{0x24020007,0x03e00008,0});program(c,entry+4,{13});arm();finish();
    check("Nested guest syscall return ownership is preserved inside a list callback",c.stop==Stop::Break&&s.kernel()->dispatches()==1&&s.kernel()->returns()==1&&s.kernel()->list_returns()==1&&!s.kernel()->depth());
    fresh();add();logger();arm();c.request_intc(9);finish();
    check("Acknowledgement retains masked pending sources",c.stop==Stop::Break&&c.intc_status()==(1u<<9));
    fresh();add();logger();arm();c.request_intc(9);c.write(Cpu::intc_mask_address,4,1u<<9);c.run(1);
    check("Mixed enabled sources keep native traps and both pending latches",c.stop==Stop::Exception&&c.intc_status()==((1u<<9)|(1u<<11))&&!s.kernel()->list_interrupts());
    fresh();arm();c.run(1);check("Unregistered sources do not acknowledge or invent callbacks",c.stop==Stop::Exception&&c.intc_status()==(1u<<11)&&!s.kernel()->list_interrupts());
    fresh();add();logger();arm();c.exception_mode=ExceptionMode::Vector;c.run(1);
    check("Vector mode retains ordinary CP0 dispatch",c.exception.dispatched&&c.pc==0x80000200&&!s.kernel()->list_interrupts());
    fresh();add();logger();arm();c.cp0.status=0x10403;const auto start=c.instructions;c.run(1);
    check("Existing EXL blocks list entry",c.instructions==start+1&&!s.kernel()->list_interrupts()&&c.intc_status()==(1u<<11));
    fresh();add();program(c,callback,{0x2403ffff,12});arm();c.run(3);c.pc=BootstrapKernel::interrupt_return_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);
    check("Return cannot hide a new callback exception",c.exception_count==2&&s.kernel()->list_active()&&!s.kernel()->list_returns());
    fresh();add();program(c,callback,{0x48000000});arm();finish();
    check("Unsupported callback instructions preserve the actual stop",c.stop==Stop::Unsupported&&c.fault_pc==callback&&s.kernel()->list_active());
    fresh();add();program(c,callback,{0x03e00008,0});program(c,entry+4,{0x10000002,0x2408002a,0x24080007,13});c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;c.run(1);c.stop=Stop::Running;c.cp0.status=0x10401;c.write(Cpu::intc_mask_address,4,1u<<11);c.request_intc(11);finish();
    check("The interrupted delay slot resumes its exact branch target",c.stop==Stop::Break&&c.GPR.r[8].UD[0]==42&&c.fault_pc==entry+16);
    fresh();add();program(c,callback,{0x03e00008,0});arm();for(unsigned i=1;i<32;++i){c.GPR.r[i].UD[0]=0x123400000000ULL+i;c.GPR.r[i].UD[1]=0xabcdef0000000000ULL+i;}c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;c.fpu_acc=17;c.fcr31=23;c.sa=19;for(unsigned i=0;i<32;++i)c.fpr[i]=i*0x10203;auto expected=regs(c);c.run(1);
    for(unsigned i=1;i<32;++i)c.GPR.r[i]={};
    c.GPR.r[31].UD[0]=BootstrapKernel::interrupt_return_pc;c.HI={};c.LO={};for(auto& f:c.fpr)f=0;c.fpu_acc=c.fcr31=c.sa=0;c.cp0={};c.run(3);
    check("Final return restores every128-bit lane, v0, COP1, HI/LO, SA and CP0",regs(c)==expected&&!s.kernel()->list_active()&&s.kernel()->list_returns()==1);
    fresh();add();logger();program(c,entry+4,std::vector<u32>(20,0));c.write(entry+84,4,13);c.write(0x10001000,4,0);c.write(0x10001020,4,3);c.write(0x10001010,4,0x180);c.write(Cpu::intc_mask_address,4,1u<<11);c.cp0.status=0x10401;c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;finish();
    check("Live timer2 compare invokes the registered list and returns",c.stop==Stop::Break&&c.timers()->irq_events()==1&&s.kernel()->list_interrupts()==1&&s.kernel()->list_returns()==1&&c.timers()->cycles()==c.instructions);
    fresh();add();program(c,callback,{0x3c080030,0xad100000,0x00001025,0x03e00008,0});program(c,entry,{0x24030014,0x2404000b,12,0x26100001,13});c.attach_timers({});c.request_intc(11);c.cp0.status=0x10401;c.GPR.r[16].UD[0]=0;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(100);
    check("HLE mask activation yields the fast loop before the next instruction",c.stop==Stop::Break&&word(c,marker)==0&&c.GPR.r[16].UD[0]==1&&s.kernel()->list_returns()==1);
    auto prepare=[&]{fresh();logger();add(11,callback,0xffffffffu,1);add(11,callback,0,2);arm();};prepare();finish();const auto final=state(c);ok=c.stop==Stop::Break;
    for(u32 budget:{1u,2u,3u,7u}){prepare();unsigned rounds=0;while((c.stop==Stop::Running||c.stop==Stop::Budget)&&++rounds<1000)c.run(budget);ok &= state(c)==final;}
    prepare();while(c.step()){};ok &= state(c)==final;
    check("Full run, public step and small budgets agree across callback chains",ok);
    fresh();add();program(c,callback,{0x1000ffff,0});arm();c.run(17);auto snapshot=state(c);c.stop=Stop::Cancelled;ok=!c.step()&&c.run(100)==Stop::Cancelled&&state(c)==snapshot;
    check("Cancellation preserves the pending queue and outstanding capsule",ok&&s.kernel()->list_active());
    auto held=s.kernel();before=table(*held);check("Rejected reload preserves the registry and active IRQ",!s.load_file("",ExceptionMode::Stop,error,true)&&s.kernel()==held&&held->list_active()&&table(*held)==before);
    check("Accepted reload resets handles, queue and counters",s.load_file(argv[1],ExceptionMode::Stop,error,true)&&s.kernel()!=held&&!s.kernel()->intc_size()&&!s.kernel()->list_active()&&!s.kernel()->intc_updates()&&held->list_active());
    c.reset();check("CPU reset detaches list ownership",!c.bootstrap());
    s.load_file(argv[1],ExceptionMode::Stop,error);c.GPR.r[4].UD[0]=11;service(16);check("Raw ELF retains native AddIntcHandler syscall exceptions",c.stop==Stop::Exception&&c.cp0.cause==0x20&&!c.bootstrap());
    std::printf("INTC HANDLERS %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

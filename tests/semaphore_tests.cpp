// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,callback=entry+0x80,input=0x300000,output=0x300100;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> table(const BootstrapKernel& k){
    std::vector<u64> r{k.semaphore_updates(),k.semaphore_queries()};
    for(const auto& s:k.semaphores())for(u32 v:{s.id,s.count,s.maximum,s.initial,s.option})r.push_back(v);
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=table(*c.bootstrap());for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(u64 v:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),c.instructions,c.exception_count,u64(c.cp0.status),u64(c.cp0.cause),u64(c.intc_status()),u64(c.intc_mask()),c.timers()->cycles(),c.bootstrap()->handled_calls(),c.bootstrap()->list_interrupts(),c.bootstrap()->list_returns()})r.push_back(v);
    for(unsigned i=0;i<6;++i)r.push_back(word(c,output+i*4));
    return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SEMAPHORE %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 a0=0,u32 a1=0){c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a0;c.GPR.r[5].UD[0]=a1;c.write(entry,4,12);c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        c.zero_ram(input,1024);if(!root)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=callback;
        if(!args||!service(60,0x200000,0xffffffffu))return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];return true;
    };
    auto descriptor=[&](u32 at,u32 maximum,u32 initial,u32 option=0xfedcba98){program(c,at,{0xdeadbeef,maximum,initial,0x87654321,0xabcdef01,option});};
    auto create=[&](u32 maximum=3,u32 initial=0,u32 at=input){descriptor(at,maximum,initial);service(64,at);return s32(c.GPR.r[2].UL[0]);};
    auto call=[&](u32 id,u32 handle,u32 at=0){service(id,handle,at);return s32(c.GPR.r[2].UL[0]);};
    auto finish=[&]{unsigned rounds=0;while((c.stop==Stop::Running||c.stop==Stop::Budget)&&++rounds<1000)c.run(100);};
    auto arm=[&]{c.write(Cpu::intc_mask_address,4,1u<<11);c.request_intc(11);c.cp0.status=0x10401;c.pc=entry+4;c.next_pc=entry+8;c.delay_slot=false;c.stop=Stop::Running;};
    auto register_irq=[&](u32 handle,const std::vector<u32>& code){program(c,callback,code);c.GPR.r[6].UD[0]=0xffffffffu;c.GPR.r[7].UD[0]=handle;service(16,11,callback);program(c,entry+4,{13});};
    fresh();check("New root has an empty semaphore table",s.kernel()->semaphore_updates()==0&&s.kernel()->semaphore_queries()==0&&!s.kernel()->semaphore(1));
    bool ok=true;for(u32 id:{64u,65u,66u,68u,69u,71u,u32(-67),u32(-70),u32(-72),u32(-73)}){fresh(false);ok &= !service(id,input,output)&&c.cp0.cause==0x20&&s.kernel()->semaphore_updates()==0;}
    check("Every selected semaphore service requires SetupThread",ok);
    fresh();descriptor(input,3,2);std::vector<u32> original;for(unsigned i=0;i<6;++i)original.push_back(word(c,input+i*4));c.GPR.r[2].UD[1]=0x12345678abcdef00ULL;service(64,input);const auto h=s.kernel()->semaphore(1);
    check("Create reads selected input fields and preserves the independent upper return lane",h&&h->count==2&&h->maximum==3&&h->initial==2&&h->option==0xfedcba98&&c.GPR.r[2].UD[0]==1&&c.GPR.r[2].UD[1]==0x12345678abcdef00ULL);
    ok=true;for(unsigned i=0;i<6;++i)ok &= word(c,input+i*4)==original[i];
    check("Create does not rewrite input or use uninitialized count, wait_threads and attr",ok);
    auto before=table(*s.kernel());ok=true;for(auto pair:{std::array<u32,2>{0,0},{0xffffffffu,0},{3,4},{3,0xffffffffu},{0x80000000u,0}})ok &= create(pair[0],pair[1])==-1&&table(*s.kernel())==before;
    check("Invalid signed count ranges reject without allocating a handle",ok&&create()==2);
    before=table(*s.kernel());const auto reads=c.timers()->reads();ok=true;
    for(u32 at:{0u,input+1,Cpu::ram_size-20,0xffffffffu,Cpu::scratch_base,Cpu::rom_base,0x10001810u,BootstrapKernel::interrupt_return_pc})ok &= call(64,at)==-1&&table(*s.kernel())==before;
    check("Create preflights aligned complete main RAM and never probes MMIO",ok&&c.timers()->reads()==reads);
    fresh();ok=create(2,1,Cpu::ram_size-24)==1;
    check("Exactly24 input bytes at the RAM upper boundary are accepted",ok&&s.kernel()->semaphore(1)->count==1);
    fresh();check("KSEG0 and KSEG1 input aliases use the same main RAM contract",create(2,1,input+0x80000000u)==1&&create(3,2,input+0xa0000000u)==2);
    fresh();create(0x7fffffffu,0x7fffffffu);before=table(*s.kernel());ok=call(66,1)==-1&&table(*s.kernel())==before;
    ok &= call(69,1)==1&&s.kernel()->semaphore(1)->count==0x7ffffffe&&call(66,1)==1&&s.kernel()->semaphore(1)->count==0x7fffffff;
    check("INT32_MAX count saturates safely without overflow",ok);
    fresh();ok=true;for(unsigned i=1;i<=BootstrapKernel::semaphore_slots;++i)ok &= create(1)==s32(i);
    before=table(*s.kernel());ok &= create(1)==-1&&table(*s.kernel())==before&&call(65,1)==1&&create(1)==33&&call(66,1)==-1;
    check("All32 slots fill, reject overflow and reuse storage with a fresh handle",ok);
    fresh();create();before=table(*s.kernel());ok=true;
    for(u32 id:{0u,2u,0x7fffffffu,0x80000000u,0xffffffffu})for(u32 op:{65u,66u,68u,69u,71u,u32(-67),u32(-70),u32(-72),u32(-73)})ok &= call(op,id,output)==-1&&table(*s.kernel())==before;
    check("Invalid and stale handles return sign-extended errors without mutation",ok&&c.GPR.r[2].UD[0]==~u64(0));
    fresh();create(2);check("Signal increments a real semaphore",call(66,1)==1&&s.kernel()->semaphore(1)->count==1);
    ok=call(u32(-67),1)==1&&s.kernel()->semaphore(1)->count==2;before=table(*s.kernel());ok &= call(66,1)==-1&&table(*s.kernel())==before;
    check("Normal and interrupt-safe signal share the maximum bound",ok);
    check("Poll consumes one count and returns its handle",call(69,1)==1&&s.kernel()->semaphore(1)->count==1&&call(u32(-70),1)==1&&s.kernel()->semaphore(1)->count==0);
    before=table(*s.kernel());check("Empty normal and interrupt-safe polls fail without underflow",call(69,1)==-1&&call(u32(-70),1)==-1&&table(*s.kernel())==before);
    fresh();create(3,2);check("An immediately satisfied Wait consumes exactly one count",call(68,1)==1&&s.kernel()->semaphore(1)->count==1);
    call(68,1);before=table(*s.kernel());const auto handled=s.kernel()->handled_calls();c.GPR.r[2].UD[0]=0x12345678;const bool waited=service(68,1);
    check("Empty Wait blocks the only runnable root without fabricating an exception",!waited&&c.stop==Stop::Blocked&&!c.exception_count&&s.kernel()->handled_calls()==handled+1&&s.kernel()->semaphore(1)->count==0&&s.kernel()->semaphore_waiters(1)==1&&s.kernel()->current_thread()==0);
    fresh();create(3,2);program(c,output-4,{0x11223344,0xaaaa0000,0xaaaa0001,0xaaaa0002,0xaaaa0003,0xaaaa0004,0xaaaa0005,0x55667788});ok=call(71,1,output)==1;
    check("Refer writes count, maximum, zero wait_threads and opaque option",ok&&word(c,output)==2&&word(c,output+4)==3&&word(c,output+12)==0&&word(c,output+20)==0xfedcba98);
    check("Refer preserves init_count, attr and both neighboring guard words",word(c,output+8)==0xaaaa0002&&word(c,output+16)==0xaaaa0004&&word(c,output-4)==0x11223344&&word(c,output+24)==0x55667788);
    before=table(*s.kernel());ok=true;for(u32 at:{0u,output+1,Cpu::ram_size-20,0xfffffff0u,Cpu::scratch_base,Cpu::rom_base,0x10001810u,BootstrapKernel::return_pc})ok &= call(71,1,at)==-1&&table(*s.kernel())==before;
    check("Invalid status destinations cannot write a prefix or alter query counters",ok&&word(c,output)==2&&c.timers()->reads()==0);
    descriptor(Cpu::ram_size-24,99,77);ok=call(u32(-72),1,Cpu::ram_size-24)==1;
    check("A complete status record may end exactly at RAM size",ok&&word(c,Cpu::ram_size-24)==2&&word(c,Cpu::ram_size-16)==77);
    descriptor(output,99,77);check("Status output accepts KSEG aliases and preserves ignored fields",call(71,1,output+0x80000000u)==1&&call(u32(-72),1,output+0xa0000000u)==1&&word(c,output+8)==77);
    descriptor(input,3,2);check("Input and output descriptors may alias after creation",call(71,1,input)==1&&word(c,input)==2&&word(c,input+8)==2&&word(c,input+16)==0xabcdef01);
    fresh();create();check("Delete removes only its live record and returns its handle",call(65,1)==1&&!s.kernel()->semaphore(1)&&s.kernel()->semaphore_updates()==2&&call(65,1)==-1);
    check("Interrupt-safe delete uses its explicit negative syscall ID",create()==2&&call(u32(-73),2)==2&&!s.kernel()->semaphore(2));
    fresh();create();create(2,1);check("Success values are resource IDs rather than zero or the count",call(66,2)==2&&call(69,2)==2&&call(68,2)==2&&call(71,2,output)==2&&call(65,2)==2);
    fresh();create();before=table(*s.kernel());ok=true;for(u32 op:{67u,70u,72u,73u,u32(-64),u32(-68)}){c.cp0.status=0;ok &= !service(op,1,output)&&c.stop==Stop::Exception&&table(*s.kernel())==before;}
    check("Unselected positive or negative variants are not silently normalized",ok);
    fresh();create();service(116,64,callback);program(c,callback,{0x2402002a,0x03e00008,0});service(64,input);program(c,entry+4,{13});finish();
    check("Registered guest syscall overrides retain precedence over CreateSema",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==42&&s.kernel()->semaphore_updates()==1&&s.kernel()->returns()==1);
    service(116,64,0);check("Removing a syscall override restores native semaphore lookup",create()==2);
    fresh();create(3,1);register_irq(1,{0x00a02025,0x2403ffbd,12,0x00001025,0x03e00008,0});arm();finish();
    check("Actual INTC callback can signal through the interrupt-safe API",c.stop==Stop::Break&&s.kernel()->semaphore(1)->count==2&&s.kernel()->list_returns()==1&&!c.exception_count);
    fresh();create(3,1);register_irq(1,{0x00a02025,0x2403ffba,12,0x00001025,0x03e00008,0});arm();finish();
    check("Actual INTC callback can poll without blocking",c.stop==Stop::Break&&s.kernel()->semaphore(1)->count==0&&s.kernel()->list_returns()==1);
    fresh();create(3,1);register_irq(1,{0x00a02025,0x3c050030,0x34a50100,0x2403ffb8,12,0x00001025,0x03e00008,0});arm();finish();
    check("Interrupt-safe Refer writes real status from a running callback",c.stop==Stop::Break&&word(c,output)==1&&word(c,output+20)==0xfedcba98&&s.kernel()->semaphore_queries()==1);
    fresh();create();register_irq(1,{0x00a02025,0x2403ffb7,12,0x00001025,0x03e00008,0});arm();finish();
    check("Interrupt-safe Delete persists after restoring the interrupted context",c.stop==Stop::Break&&!s.kernel()->semaphore(1)&&s.kernel()->list_returns()==1);
    ok=true;for(u32 op:{64u,65u,66u,68u,69u,71u}){fresh();create(2,1);register_irq(1,{0x00a02025,0x24030000|op,12});arm();finish();ok &= c.stop==Stop::Exception&&s.kernel()->semaphore(1)&&s.kernel()->semaphore(1)->count==1&&s.kernel()->semaphore_updates()==1&&s.kernel()->list_active();}
    check("Non-interrupt-safe semaphore calls cannot mutate state inside an IRQ",ok);
    fresh();create();program(c,callback,{0x24040001,0x24030044,12});service(116,90,callback);service(90);finish();
    check("Empty Wait in a custom syscall remains a real exception",c.stop==Stop::Exception&&s.kernel()->depth()==1&&s.kernel()->returns()==0&&s.kernel()->semaphore(1)->count==0);
    fresh();create(1,1);before=table(*s.kernel());c.GPR.r[3].UD[0]=69;c.GPR.r[4].UD[0]=1;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=true;c.run(1);
    check("Delay-slot semaphore calls preserve BD and do not acquire",c.stop==Stop::Exception&&c.cp0.cause==0x80000020&&table(*s.kernel())==before);
    fresh();create(1,1);before=table(*s.kernel());c.exception_mode=ExceptionMode::Vector;service(69,1);
    check("Vector mode uses native syscall exception dispatch",c.exception.dispatched&&table(*s.kernel())==before);
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){fresh();create(1,1);before=table(*s.kernel());c.cp0.status=status;ok &= !service(69,1)&&table(*s.kernel())==before;}
    check("Existing EXL and ERL prevent semaphore interception",ok);
    auto prepare=[&]{fresh();descriptor(input,3,1);program(c,entry,{0x3c040030,0x24030040,12,0x00402025,0x24030042,12,0x24030045,12,0x3c050030,0x34a50100,0x24030047,12,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;};
    prepare();finish();const auto expected=state(c);ok=c.stop==Stop::Break&&s.kernel()->semaphore(1)->count==1;
    for(u32 budget:{1u,2u,3u,7u}){prepare();unsigned rounds=0;while((c.stop==Stop::Running||c.stop==Stop::Budget)&&++rounds<1000)c.run(budget);ok &= state(c)==expected;}
    prepare();while(c.step()){};ok &= state(c)==expected;
    check("Run, step and small budgets agree over real semaphore guest instructions",ok);
    fresh();create(3,1);auto snapshot=state(c);c.stop=Stop::Cancelled;ok=!c.step()&&c.run(100)==Stop::Cancelled&&state(c)==snapshot;
    check("Cancelled CPUs cannot modify resource state",ok);
    auto held=s.kernel();before=table(*held);check("Rejected reload retains existing semaphore ownership",!s.load_file("",ExceptionMode::Stop,error,true)&&s.kernel()==held&&table(*held)==before);
    check("Accepted reload clears semaphores and allocator diagnostics",s.load_file(argv[1],ExceptionMode::Stop,error,true)&&s.kernel()!=held&&!s.kernel()->semaphore(1)&&s.kernel()->semaphore_updates()==0&&held->semaphore(1));
    fresh();create();held=s.kernel();c.reset();check("CPU reset detaches process resources without mutating held snapshots",!c.bootstrap()&&held->semaphore(1));
    s.load_file(argv[1],ExceptionMode::Stop,error);service(64,input);check("Raw ELF execution still raises a native CreateSema syscall",c.stop==Stop::Exception&&!c.bootstrap()&&c.cp0.cause==0x20);
    std::printf("SEMAPHORES %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

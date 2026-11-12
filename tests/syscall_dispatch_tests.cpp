// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,callback=entry+0x80,second=entry+0xc0;
std::vector<u64> registers(const Cpu& c){
    std::vector<u64> v;
    for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}
    for(const auto* r:{&c.HI,&c.LO}){v.push_back(r->UD[0]);v.push_back(r->UD[1]);}
    for(auto x:c.fpr)v.push_back(x);
    for(u32 x:{c.fpu_acc,c.fcr31,c.sa,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.cp0_config()})v.push_back(x);
    return v;
}
std::vector<u64> state(const Cpu& c){
    auto v=registers(c);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.stop),u64(c.fault_pc),c.instructions,c.exception_count,u64(c.delay_slot),u64(c.intc_status()),u64(c.intc_mask())})v.push_back(x);
    const auto k=c.bootstrap();for(u64 x:{k->handled_calls(),k->table_updates(),k->dispatches(),k->returns(),u64(k->depth()),u64(k->peak_depth()),u64(k->last_pc()),u64(k->last_service())})v.push_back(x);
    for(unsigned n=0;n<256;++n)v.push_back(k->handler(n));
    v.push_back(c.timers()->cycles());v.push_back(c.timers()->reads());v.push_back(c.timers()->writes());
    return v;
}
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 word:words){c.write(at,4,word);at+=4;}}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;if(!c.ready())return 2;GraphicsElfSession s(c);std::string error;
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SYSCALL-DISPATCH %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id){c.write(entry,4,12);c.GPR.r[3].UD[0]=id;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true)||c.pc!=entry)return false;
        if(!root)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[4].UD[0]=0x200000;c.GPR.r[5].UD[0]=~u64(0);c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=callback;
        if(!args||!service(60))return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];return true;
    };
    auto install=[&](u32 id,u32 target){c.GPR.r[4].UD[0]=id;c.GPR.r[5].UD[0]=target;return service(116);};
    auto finish=[&]{while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(1000);};
    bool ok=fresh();for(unsigned n=0;n<256;++n)ok &= !s.kernel()->handler(n);
    check("New root has an empty syscall registry and no active call",ok&&!s.kernel()->depth()&&!s.kernel()->dispatches());
    fresh(false);check("SetSyscall before root creation remains a CPU syscall exception",!install(90,callback)&&c.cp0.cause==0x20&&!s.kernel()->table_updates());
    fresh();c.GPR.r[2].UD[1]=0xabcdef1234567890ULL;
    check("SetSyscall installs a file-backed function and preserves return upper lane",install(90,callback)&&s.kernel()->handler(90)==callback&&s.kernel()->table_updates()==1&&c.GPR.r[2].UD[0]==0&&c.GPR.r[2].UD[1]==0xabcdef1234567890ULL);
    check("Replacing and unregistering a handler update the table explicitly",install(90,second)&&s.kernel()->handler(90)==second&&install(90,0)&&!s.kernel()->handler(90)&&s.kernel()->table_updates()==3);
    ok=true;for(u32 id:{256u,300u,116u,0xffffffffu}){fresh();ok &= !install(id,callback)&&c.stop==Stop::Exception&&!s.kernel()->table_updates()&&!s.kernel()->depth();}
    check("Bounds, protected SetSyscall and special INTC12 ID reject without table changes",ok);
    ok=true;for(u32 target:{callback+1,0x101000u,0x200000u,0x90000u,0x10000000u,Cpu::scratch_base,Cpu::rom_base,BootstrapKernel::return_pc}){fresh();ok &= !install(90,target)&&!s.kernel()->handler(90)&&!s.kernel()->table_updates();}
    check("Misaligned, data/BSS, ordinary RAM, MMIO, scratch and ROM callbacks reject",ok);
    fresh();ok=install(255,callback+0x80000000u)&&s.kernel()->handler(255)==callback+0x80000000u;ok &= install(254,callback+0xa0000000u);
    check("The 256-slot table accepts validated KSEG callback aliases",ok);
    fresh();check("The SDK work window accepts aligned lower/upper boundary callbacks",install(90,0x80070000)&&install(91,0x8008fffc));
    fresh();program(c,callback,{0x2402002a,0x25080007,0x03e00008,0});install(90,callback);
    c.GPR.r[8].UD[0]=100;c.GPR.r[8].UD[1]=0xfedcba9876543210ULL;c.GPR.r[2].UD[1]=0xaabbccddeeff0011ULL;
    ok=service(90);check("Dispatch enters guest code with a protected return address",ok&&c.pc==callback&&c.GPR.r[31].UD[0]==BootstrapKernel::return_pc&&s.kernel()->depth()==1&&s.kernel()->dispatches()==1);
    c.write(entry+4,4,13);finish();
    check("Guest JR/slot/return gate resumes caller with scalar result and restored registers",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==42&&c.GPR.r[2].UD[1]==0xaabbccddeeff0011ULL&&c.GPR.r[8].UD[0]==100&&c.GPR.r[8].UD[1]==0xfedcba9876543210ULL&&!s.kernel()->depth()&&s.kernel()->returns()==1&&!c.exception_count);
    fresh();install(90,callback);program(c,callback,{0x03e00008,0});
    for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x100000000ULL+n;c.GPR.r[n].UD[1]=0xabcdef0000000000ULL+n;}
    c.GPR.r[3].UD[0]=90;c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;c.sa=17;c.fpu_acc=0x12345678;c.fcr31=0x800000;
    for(unsigned n=0;n<32;++n)c.fpr[n]=n*0x10203;
    auto expected_regs=registers(c);expected_regs[4]=0xfedcba9876543210ULL;
    service(90);for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=n+100;c.GPR.r[n].UD[1]=n+200;}c.GPR.r[31].UD[0]=BootstrapKernel::return_pc;c.GPR.r[2].UD[0]=expected_regs[4];
    c.HI.UD[0]=91;c.HI.UD[1]=92;c.LO.UD[0]=93;c.LO.UD[1]=94;c.sa=1;c.fpu_acc=0;c.fcr31=0;for(auto& x:c.fpr)x=0;
    c.cp0.status=4;c.cp0.cause=0x100;c.cp0.epc=0x1234;c.cp0.bad_vaddr=0x5678;c.cp0.error_epc=0x9abc;
    c.run(3);
    check("Return restores full 128-bit register, HI/LO, COP1, SA and CP0 capsule",registers(c)==expected_regs&&c.pc==entry+4&&!s.kernel()->depth());
    fresh();install(90,callback);program(c,callback,{0x40888000,0x24020009,0x03e00008,0});c.GPR.r[8].UD[0]=0x12345678;service(90);c.write(entry+4,4,13);finish();
    check("Privileged Config edits in a handler are scoped to the saved context",c.cp0_config()==0x440&&c.GPR.r[2].UD[0]==9&&!s.kernel()->depth());
    fresh();u64 value=0;u32 instruction=0;ok=c.read(BootstrapKernel::return_pc,4,value)&&value==BootstrapKernel::return_opcode&&c.instruction_word(BootstrapKernel::return_pc,instruction)&&instruction==value;
    ok &= !c.has_rom()&&c.mapped(BootstrapKernel::return_pc,4)&&!c.writable_mapped(BootstrapKernel::return_pc,4)&&!c.write(BootstrapKernel::return_pc,4,0)&&!c.zero_ram(BootstrapKernel::return_pc,4);
    check("Return gate is one immutable instruction, not a RAM patch or BIOS image",ok);
    value=0x1234;instruction=0x1234;ok=!c.read(BootstrapKernel::return_pc+4,4,value)&&value==0x1234&&!c.instruction_word(BootstrapKernel::return_pc+4,instruction)&&instruction==0x1234;
    check("Adjacent gate bytes and non-instruction ports remain unmapped",ok);
    c.pc=BootstrapKernel::return_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);
    check("An unarmed return gate causes a real SYSCALL exception",c.stop==Stop::Exception&&c.cp0.cause==0x20&&!s.kernel()->returns()&&!s.kernel()->depth());
    fresh();install(90,callback);service(90);c.GPR.r[3].UD[0]=0xffff;program(c,callback,{BootstrapKernel::return_opcode});c.run(1);
    check("Copied gate opcode at an ordinary guest PC cannot pop the saved context",c.stop==Stop::Exception&&s.kernel()->depth()==1&&!s.kernel()->returns());
    fresh();install(90,callback);service(90);c.pc=BootstrapKernel::return_pc;c.next_pc=c.pc+4;c.delay_slot=true;c.run(1);
    check("Return in a delay slot rejects with BD and retains active context",c.stop==Stop::Exception&&c.cp0.cause==0x80000020&&s.kernel()->depth()==1&&!s.kernel()->returns());
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){fresh();install(90,callback);c.cp0.status=status;ok &= !service(90)&&!s.kernel()->dispatches()&&!s.kernel()->depth();}
    check("Existing EXL and ERL block ordinary custom dispatch",ok);
    fresh();install(90,callback);c.exception_mode=ExceptionMode::Vector;service(90);
    check("Vector mode retains native CPU exception dispatch",c.exception.dispatched&&!s.kernel()->depth()&&!s.kernel()->dispatches());
    fresh();install(90,callback);program(c,callback,{0x2403005a,12,13});service(90);c.run(100);
    check("Recursive custom calls stop at the fixed four-frame bound",c.stop==Stop::Exception&&s.kernel()->depth()==BootstrapKernel::max_depth&&s.kernel()->dispatches()==4&&!s.kernel()->returns());
    fresh();install(90,callback);install(91,second);program(c,callback,{0x2403005b,12,0x24420001,0x03e00008,0});program(c,second,{0x24020029,0x03e00008,0});service(90);c.write(entry+4,4,13);finish();
    check("Nested guest handlers return through both saved continuations",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==42&&s.kernel()->peak_depth()==2&&s.kernel()->dispatches()==2&&s.kernel()->returns()==2&&!s.kernel()->depth());
    fresh();install(90,callback);program(c,callback,{0x2403007f,12,0x03e00008,0});service(90);c.write(entry+4,4,13);finish();
    check("A custom handler may invoke a selected native HLE service",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==Cpu::ram_size&&!c.exception_count&&s.kernel()->returns()==1);
    fresh();program(c,callback,{0x24020007,0x03e00008,0});install(127,callback);service(127);c.write(entry+4,4,13);finish();ok=c.GPR.r[2].UD[0]==7;install(127,0);ok &= service(127)&&c.GPR.r[2].UD[0]==Cpu::ram_size;
    check("Explicit overrides take precedence; removal restores native service lookup",ok);
    fresh();install(90,callback);program(c,callback,{0x24030074,0x2404005a,0x00002825,12,0x24020005,0x03e00008,0});service(90);c.write(entry+4,4,13);finish();
    check("A handler can unregister itself and still complete its active invocation",c.stop==Stop::Break&&!s.kernel()->handler(90)&&s.kernel()->returns()==1&&c.GPR.r[2].UD[0]==5);
    check("Unregistered subsequent invocation returns to ordinary syscall failure",!service(90)&&c.stop==Stop::Exception&&s.kernel()->returns()==1);
    fresh();install(90,callback);program(c,callback,{0x48000000});service(90);c.run(1);
    check("Unsupported handler instructions stop at the guest PC without implicit return",c.stop==Stop::Unsupported&&c.fault_pc==callback&&s.kernel()->depth()==1&&!s.kernel()->returns());
    fresh();install(90,callback);program(c,callback,{0x2403ffff,12});service(90);c.run(2);const auto events=c.exception_count;c.pc=BootstrapKernel::return_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);
    check("A return gate cannot hide a new exception raised inside the handler",events==1&&c.exception_count==2&&s.kernel()->depth()==1&&!s.kernel()->returns());
    fresh();install(90,callback);program(c,callback,{0x1000ffff,0});service(90);c.run(31);auto before=state(c);c.stop=Stop::Cancelled;before=state(c);ok=!c.step()&&c.run(100)==Stop::Cancelled&&state(c)==before;
    check("Budget and cancellation preserve an outstanding bounded invocation",ok&&s.kernel()->depth()==1&&!s.kernel()->returns());
    auto prepare=[&]{fresh();program(c,callback,{0x2402002a,0x03e00008,0});program(c,entry,{0x24030074,0x2404005a,0x3c050010,0x34a50080,12,0x2403005a,12,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;};
    prepare();c.run(1000);const auto expected=state(c);ok=c.stop==Stop::Break&&c.GPR.r[2].UD[0]==42&&s.kernel()->returns()==1;
    for(u32 budget:{1u,2u,3u,7u}){prepare();while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);ok &= state(c)==expected;}
    prepare();while(c.step()){};ok &= state(c)==expected;
    check("Full run, public step and small budgets agree across dispatch/gate boundaries",ok);
    fresh();program(c,callback,{0x8ca80000,0xac880000,0x24a50004,0x24840004,0x24c6fffc,0x1cc0fffa,0,0x00001025,0x03e00008,0});install(90,callback);
    const std::vector<u32> code={0x24020025,0x03e00008,0,0};program(c,0x200000,code);c.GPR.r[4].UD[0]=0x80076000;c.GPR.r[5].UD[0]=0x200000;c.GPR.r[6].UD[0]=16;service(90);c.write(entry+4,4,13);finish();ok=c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0;
    for(unsigned n=0;n<code.size();++n){u64 word=0;ok &= c.read(0x76000+n*4,4,word)&&word==code[n];}
    check("Actual guest handler instructions copy data to the SDK kernel work window",ok);
    install(91,0x80076000);service(91);c.write(entry+4,4,13);finish();
    check("A function copied into work RAM executes and returns through the same ABI",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==37&&s.kernel()->returns()==2&&!s.kernel()->depth());
    auto held=s.kernel();before=state(c);check("Rejected reload preserves installed functions and captured diagnostics",!s.load_file("",ExceptionMode::Stop,error,true)&&s.kernel()==held&&state(c)==before);
    check("Accepted bootstrap reload clears the registry and return depth",s.load_file(argv[1],ExceptionMode::Stop,error,true)&&s.kernel()!=held&&!s.kernel()->handler(90)&&!s.kernel()->depth()&&!s.kernel()->returns());
    held=s.kernel();c.reset();instruction=0x1234;check("Reset detaches the gate and process while leaving held snapshots unchanged",!c.bootstrap()&&!c.instruction_word(BootstrapKernel::return_pc,instruction)&&instruction==0x1234&&!held->depth());
    check("Raw ELF session retains unmapped gate and unsupported SetSyscall",s.load_file(argv[1],ExceptionMode::Stop,error)&&!c.bootstrap()&&!c.mapped(BootstrapKernel::return_pc,4)&&!service(116)&&c.cp0.cause==0x20);
    std::printf("SYSCALL DISPATCH %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

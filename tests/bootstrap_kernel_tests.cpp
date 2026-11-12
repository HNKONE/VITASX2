// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
#include <fstream>
#include <functional>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,data=0x110000,args_at=data+32,image_end=data+1024;
constexpr u32 top=Cpu::ram_size-4096,size=128*1024,sp=top-BootstrapKernel::context_bytes;
void put(std::vector<u8>& b,unsigned at,u32 value,unsigned count=4){for(unsigned n=0;n<count;++n)b[at+n]=u8(value>>(n*8));}
std::vector<u8> fixture(){
    std::vector<u8> b(512);b[0]=0x7f;b[1]='E';b[2]='L';b[3]='F';b[4]=b[5]=b[6]=1;
    put(b,16,2,2);put(b,18,8,2);put(b,20,1);put(b,24,entry);put(b,28,52);put(b,36,0x10001001);
    put(b,40,52,2);put(b,42,32,2);put(b,44,2,2);
    for(unsigned n=0;n<2;++n){unsigned p=52+n*32;put(b,p,1);put(b,p+4,n?480:256);put(b,p+8,n?data:entry);put(b,p+12,n?data:entry);put(b,p+16,n?16:128);put(b,p+20,n?1024:256);put(b,p+24,n?6:5);put(b,p+28,16);}
    put(b,256,12);put(b,260,13);return b;
}
bool file(const char* p,const std::vector<u8>& b){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());return bool(f);}
u64 read(const Cpu& c,u32 at,unsigned n=4){u64 v=~u64(0);return c.read(at,n,v)?v:~u64(0);}
std::vector<u64> snapshot(const Cpu& c,const BootstrapKernel& k){
    std::vector<u64> v={c.pc,c.next_pc,c.instructions,u64(c.stop),c.cp0.status,c.cp0.cause,c.cp0.epc,c.exception_count,k.handled_calls(),k.cache_syncs(),k.last_service(),k.last_pc(),k.root().active,k.root().stack_base,k.heap().active,k.heap().begin,k.heap().end};
    for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}
    for(u32 at=args_at;at<args_at+324;at+=4)v.push_back(read(c,at));
    for(u32 at=sp-16;at<top+16;at+=4)v.push_back(read(c,at));
    return v;
}
}
int main(int argc,char** argv){
    if(argc!=3||!file(argv[1],fixture()))return 2;
    Cpu c;if(!c.ready())return 2;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s BOOTSTRAP %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto start=[&](const std::vector<std::string>& args=std::vector<std::string>{}){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true,args))return false;
        c.GPR.r[4].UD[0]=data;c.GPR.r[5].UD[0]=~u64(0);c.GPR.r[6].UD[0]=size;c.GPR.r[7].UD[0]=args_at;c.GPR.r[8].UD[0]=entry+4;return true;
    };
    auto service=[&](u32 id){c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;c.GPR.r[3].UD[0]=id;return c.run(1)==Stop::Budget;};
    check("Explicit profile records validated ELF extents",start()&&c.bootstrap()==s.kernel()&&s.kernel()->image().entry==entry&&s.kernel()->image().end==image_end&&s.kernel()->image().ranges.size()==2);
    start({"test.elf","hello",""});for(u32 at=sp-16;at<top+16;at+=8)c.write(at,8,~u64(0));
    c.GPR.r[2].UD[1]=0x123456789abcdef0ULL;c.GPR.r[29].UD[0]=0x1234;
    bool ok=service(60);const auto r=s.kernel()->root();
    check("Root records automatic stack, GP, exit callback and reserved SP",ok&&r.active&&r.id==1&&r.priority==0&&r.gp==data&&r.stack_base==top-size&&r.stack_size==size&&r.stack_top==top&&r.initial_sp==sp&&r.args==args_at&&r.exit==entry+4&&c.GPR.r[2].UD[0]==sp);
    check("Only low return lane changes; guest installs SP itself",c.GPR.r[2].UD[1]==0x123456789abcdef0ULL&&c.GPR.r[29].UD[0]==0x1234&&c.GPR.r[4].UD[0]==data&&!c.exception_count&&!c.cp0.status&&!c.cp0.cause);
    ok=read(c,sp-8,8)==~u64(0)&&read(c,top,8)==~u64(0);for(u32 at=sp;at<top;at+=8)ok &= read(c,at,8)==0;
    check("Context reservation is zeroed without changing surrounding stack guards",ok);
    ok=read(c,args_at)==3&&read(c,args_at+4)==args_at+68&&read(c,args_at+8)==args_at+77&&read(c,args_at+12)==args_at+83&&read(c,args_at+16)==0;
    const std::string payload("test.elf\0hello\0\0",16);for(unsigned n=0;n<payload.size();++n)ok &= read(c,args_at+68+n,1)==u8(payload[n]);
    check("SDK argc/argv, empty argument and null sentinel match guest memory",ok&&s.kernel()->argc()==3);
    check("Arguments become immutable after SetupThread",!s.kernel()->set_arguments({"late"},error)&&!error.empty()&&s.kernel()->argc()==3);
    check("Thread query returns existing root ID",service(47)&&c.GPR.r[2].UD[0]==1);
    c.GPR.r[4].UD[0]=image_end;c.GPR.r[5].UD[0]=~u64(0);
    check("Default heap ends below reserved stack",service(61)&&s.kernel()->heap().active&&s.kernel()->heap().begin==image_end&&s.kernel()->heap().end==top-size&&c.GPR.r[2].UD[0]==top-size);
    check("Heap query and memory size return actual profile limits",service(62)&&c.GPR.r[2].UD[0]==top-size&&service(127)&&c.GPR.r[2].UD[0]==Cpu::ram_size);
    c.GPR.r[4].UD[0]=image_end;c.GPR.r[5].UD[0]=4096;ok=service(61)&&s.kernel()->heap().end==image_end+4096;c.GPR.r[5].UD[0]=0;
    check("Finite and empty explicit heaps remain bounded",ok&&service(61)&&s.kernel()->heap().end==image_end);
    c.GPR.r[4].UD[0]=0;c.GPR.r[2].UD[0]=0x12345678;c.GPR.r[2].UD[1]=0xabcdef;
    ok=service(100)&&c.GPR.r[2].UD[0]==0x12345678&&c.GPR.r[2].UD[1]==0xabcdef;c.GPR.r[4].UD[0]=2;ok &= service(100);
    c.write(entry+16,4,0x2409002a);c.pc=entry+16;c.next_pc=entry+20;c.stop=Stop::Running;c.run(1);
    check("Cache sync preserves void return and coherent RAM instruction visibility",ok&&s.kernel()->cache_syncs()==2&&c.GPR.r[9].UD[0]==42);
    start();c.GPR.r[5].UD[0]=0x1e00000;c.GPR.r[6].UD[0]=0x4000;
    check("Explicit stack base and size produce bounded context",service(60)&&s.kernel()->root().stack_base==0x1e00000&&s.kernel()->root().stack_top==0x1e04000&&c.GPR.r[2].UD[0]==0x1e03d60);
    start(std::vector<std::string>(15,""));ok=service(60)&&read(c,args_at)==15&&read(c,args_at+64)==0;start({std::string(255,'x')});ok &= service(60)&&read(c,args_at+323,1)==0;
    check("Maximum argc and 256-byte payload fit with terminators",ok);
    auto held=s.kernel();auto before=snapshot(c,*held);ok=!s.load_file(argv[1],ExceptionMode::Stop,error,true,std::vector<std::string>(16,""))&&c.bootstrap()==held&&snapshot(c,*held)==before;
    ok &= !s.load_file(argv[1],ExceptionMode::Stop,error,true,{std::string(256,'x')})&&snapshot(c,*held)==before;
    ok &= !s.load_file(argv[1],ExceptionMode::Stop,error,true,{std::string("x\0y",3)})&&snapshot(c,*held)==before;
    check("Excess argc/payload and embedded NUL reject transactionally",ok);
    auto reject=[&](u32 id,const std::function<void()>& change,bool root=false){
        if(!start()||(root&&!service(60)))return false;
        change();c.GPR.r[3].UD[0]=id;const auto b=snapshot(c,*s.kernel());
        if(s.kernel()->call(c,entry,false)||snapshot(c,*s.kernel())!=b)return false;
        return !service(id)&&c.stop==Stop::Exception&&c.cp0.cause==0x20&&c.cp0.epc==entry&&c.exception_count==1;
    };
    ok=true;for(u32 n:{0u,16u,0x2a0u,0x2b1u,0x80000000u,0xffffffffu})ok &= reject(60,[&]{c.GPR.r[6].UD[0]=n;});
    check("Invalid stack sizes produce real exceptions without partial writes",ok);
    ok=true;for(u32 n:{0x100001u,0x100000u,0x1fffff0u,0xfffffff0u,0x70000000u,0x80000000u})ok &= reject(60,[&]{c.GPR.r[5].UD[0]=n;});
    check("Image overlap, stack overflow, scratchpad and alias stacks reject",ok);
    ok=true;for(u32 n:{data+1,Cpu::ram_size,Cpu::rom_base})ok &= reject(60,[&]{c.GPR.r[4].UD[0]=n;});
    check("Invalid GP does not create root or write memory",ok);
    ok=true;for(u32 n:{entry,entry+2,entry+128,data,args_at+1,0x10000000u,Cpu::ram_size-16})ok &= reject(60,[&]{c.GPR.r[7].UD[0]=n;});
    check("Argument object must fit aligned writable BSS",ok);
    ok=true;for(u32 n:{entry+2,entry+128,data,0x10000000u,Cpu::rom_base})ok &= reject(60,[&]{c.GPR.r[8].UD[0]=n;});
    check("Callback requires aligned file-backed executable memory",ok);
    check("Second SetupThread leaves original root intact",reject(60,[]{},true));
    ok=true;for(u32 id:{47u,61u,62u,100u,0xffffu})ok &= reject(id,[]{});
    check("Missing root and unknown services retain syscall exceptions",ok);
    ok=reject(62,[]{},true);for(u32 mode:{1u,3u,4u,0xffffffffu})ok &= reject(100,[&]{c.GPR.r[4].UD[0]=mode;},true);
    check("Uninitialized heap and unsupported cache modes reject",ok);
    ok=true;for(auto pair:std::vector<std::pair<u32,u32>>{{entry,4096},{top-size+16,0},{image_end,0x80000000},{0xfffffff0u,64},{image_end,top-size-image_end+1}})ok &= reject(61,[&]{c.GPR.r[4].UD[0]=pair.first;c.GPR.r[5].UD[0]=pair.second;},true);
    check("Heap overlap, negative size and wraparound reject without state changes",ok);
    start();c.write(entry,4,0x10000001);c.write(entry+4,4,12);c.GPR.r[3].UD[0]=60;c.run(4);
    check("Delay-slot syscall preserves branch EPC/BD without HLE effects",c.stop==Stop::Exception&&c.cp0.cause==0x80000020&&c.cp0.epc==entry&&!s.kernel()->handled_calls()&&!s.kernel()->root().active);
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){start();c.cp0.status=status;ok &= !service(60)&&!s.kernel()->root().active&&!s.kernel()->handled_calls();}
    check("EXL and ERL prevent HLE interception",ok);
    start();held=s.kernel();before=snapshot(c,*held);
    check("Vector profile and arguments in raw mode reject before loading",!s.load_file(argv[1],ExceptionMode::Vector,error,true)&&snapshot(c,*held)==before&&!s.load_file(argv[1],ExceptionMode::Stop,error,false,{"x"})&&snapshot(c,*held)==before);
    c.exception_mode=ExceptionMode::Vector;c.GPR.r[3].UD[0]=60;c.run(1);
    check("Changing to Vector mode uses CPU exception dispatch",c.exception.dispatched&&!held->handled_calls()&&!held->root().active);
    start();service(60);held=s.kernel();before=snapshot(c,*held);
    check("Rejected reload preserves kernel and memory",!s.load_file("",ExceptionMode::Stop,error,true)&&c.bootstrap()==held&&snapshot(c,*held)==before);
    check("Accepted reload creates fresh process state",start()&&c.bootstrap()!=held&&!s.kernel()->root().active&&!s.kernel()->handled_calls()&&held->root().active);
    c.reset();check("CPU reset detaches process state",!c.bootstrap());
    check("Raw path keeps the original SetupThread exception",s.load_file(argv[1],ExceptionMode::Stop,error)&&!c.bootstrap()&&!s.kernel()&&!service(60)&&c.cp0.cause==0x20);
    auto b=fixture();const std::vector<u32> program={0x2403003c,12,0x0040e825,0x2403002f,12,0x2403007f,12,0x24090055,13};
    for(unsigned n=0;n<program.size();++n)put(b,256+n*4,program[n]);
    file(argv[1],b);
    start();c.run(100);const auto expected=snapshot(c,*s.kernel());ok=c.stop==Stop::Break&&c.GPR.r[29].UD[0]==sp&&s.kernel()->handled_calls()==3;
    for(u32 budget:{1u,2u,3u,7u}){start();while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);ok &= snapshot(c,*s.kernel())==expected;}
    start();while(c.step()){};ok &= snapshot(c,*s.kernel())==expected;
    check("Whole run, small budgets and step agree across successful guest calls",ok);
    ElfImage metadata;metadata.entry=0x1234;metadata.end=0x5678;metadata.ranges.push_back({1,2,3,4});b[0]=0;
    check("Rejected ELF leaves output metadata unchanged",!load_elf(c,b,error,&metadata)&&metadata.entry==0x1234&&metadata.end==0x5678&&metadata.ranges.size()==1&&metadata.ranges[0].flags==4);
    check("Compiled graphics remains identical with zero HLE calls",s.load_file(argv[2],ExceptionMode::Stop,error,true)&&c.run(1000000)==Stop::Break&&verify_compiled_homebrew(c,*s.gs(),*s.dma())&&!s.kernel()->handled_calls());
    {GraphicsElfSession inner(c);inner.load_file(argv[2],ExceptionMode::Stop,error,true);}check("Session destruction detaches process state",!c.bootstrap());
    std::remove(argv[1]);std::printf("BOOTSTRAP KERNEL %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

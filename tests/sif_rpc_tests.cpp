// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/qualification.hpp"
#include "sif_cmd_lab_peer.hpp"
#include <cstdio>
#include <cstring>
using namespace vitasx2;
namespace {
u32 word(const Cpu& c,u32 a){u64 v=0;c.read(a,4,v);return u32(v);}
u32 word(const IopCpu& i,u32 a){u32 v=0;i.read(a,4,v);return v;}
std::vector<u64> state(const Cpu& c){
    std::vector<u64> v={c.pc,c.next_pc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.instructions,u64(c.stop),c.exception_count,c.gif_dma()->control(),c.gif_dma()->status()};
    v.push_back(c.cp0.bad_vaddr);v.push_back(c.cp0.error_epc);
    for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;
}
int unit(const char* file){
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SIF RPC %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto load=[&](bool b,BootstrapProfile p=BootstrapProfile::Diagnostic){return s.load_file(file,ExceptionMode::Stop,error,b,{},p);};
    check("Raw entry retains zero Status and DMAE without kernel",load(false)&&!s.kernel()&&!c.cp0.status&&!s.dma()->control());
    check("Diagnostic bootstrap retains its original cold state",load(true)&&!s.kernel()->kernel_entry()&&!c.cp0.status&&!s.dma()->control());
    check("Explicit kernel entry sets only selected initial Status and DMAE",load(true,BootstrapProfile::KernelEntry)&&s.kernel()->kernel_entry()&&c.cp0.status==0x30c01&&s.dma()->control()==1&&!s.dma()->status()&&!c.instructions&&!c.exception_count&&!s.kernel()->handled_calls()&&!s.kernel()->root().active);
    const auto held=s.kernel();const auto dma=s.dma();const auto before=state(c);
    bool ok=!load(false,BootstrapProfile::KernelEntry)&&!error.empty()&&state(c)==before&&s.kernel()==held&&s.dma()==dma;
    ok &= !load(true,static_cast<BootstrapProfile>(99))&&state(c)==before&&s.kernel()==held&&s.dma()==dma;
    ok &= !s.load_file(file,ExceptionMode::Vector,error,true,{},BootstrapProfile::KernelEntry)&&state(c)==before&&s.kernel()==held;
    check("Invalid profile combinations reject before touching existing session",ok);
    ok=!s.load_file("",ExceptionMode::Stop,error,true,{},BootstrapProfile::KernelEntry)&&state(c)==before&&s.kernel()==held;
    check("Missing ELF retains entry profile and devices transactionally",ok);
    // Original instruction fixture, independent of the unchanged SDK executable.
    u32 at=c.pc;for(u32 op:{0x3c080003u,0x35080c11u,0x40886000u,0x42000039u,0x40026000u,0x42000038u,0x40036000u,13u}){c.write(at,4,op);at+=4;}
    check("Guest user-mode DI/EI control EIE without host intervention",c.run(100)==Stop::Break&&c.GPR.r[2].UL[0]==0x20c11&&c.GPR.r[3].UL[0]==0x30c11&&c.cp0.status==0x30c11);
    check("Guest may clear DMAE without profile forcing it back",c.write(GifDma::ctrl_address,4,0)&&c.run(1)==Stop::Break&&!s.dma()->control());
    check("Reload restores fresh selected entry state",load(true,BootstrapProfile::KernelEntry)&&s.kernel()!=held&&c.cp0.status==0x30c01&&s.dma()->control()==1&&!c.instructions);
    check("Reload into diagnostic profile clears previous entry assumptions",load(true)&&!s.kernel()->kernel_entry()&&!c.cp0.status&&!s.dma()->control());
    IopCpu i;auto bridge=std::make_shared<SifRegisters>();
    auto fresh=[&](){i.reset();i.attach_sif(bridge);return sif_cmd_lab::install(i)&&sif_cmd_lab::resume(i);};
    auto request=[&](std::vector<u32> words){for(unsigned n=0;n<words.size();++n)i.write(sif_cmd_lab::request+n*4,4,words[n]);};
    auto response=[&](){std::vector<u32> out;for(unsigned n=0;n<12;++n)out.push_back(word(i,sif_cmd_lab::reply+n*4));return out;};
    auto first=[&](u32 dest=0x20124000){request({20,0,0x80000002,0,dest,0,1,0});return sif_cmd_lab::resume(i)&&word(i,sif_cmd_lab::state+4)==1;};
    auto second=[&](){request({16,0,0x80000002,1});return sif_cmd_lab::resume(i)&&word(i,sif_cmd_lab::state+4)==2;};
    check("Decoded IOP stores advertise receive address and CMDINIT",fresh()&&bridge->smcom()==sif_cmd_lab::request&&bridge->smflg()==0x20000&&!i.exception_count);
    check("INIT_CMD learns advertised EE buffer without creating a response",first()&&word(i,sif_cmd_lab::state)==0x124000&&response()==std::vector<u32>(12,0));
    check("Second INIT_CMD builds exact SET_SREG(0,1) chain using IOP instructions",second()&&response()==std::vector<u32>({0x70000002,0x124000,0,0,24,0,0x80000001,0,0,1,0,0})&&i.r[2]==0&&i.instructions==124);
    const auto reply=response();check("Further resume cannot acknowledge a duplicate request",sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&word(i,sif_cmd_lab::state+4)==2&&response()==reply&&!sif_cmd_lab::install(i));
    ok=true;for(unsigned n=0;n<4;++n){ok &= fresh();std::vector<u32> p={20,0,0x80000002,0,0x20124000};p[n]^=1;request(p);
        ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&!word(i,sif_cmd_lab::state+4)&&response()==std::vector<u32>(12,0);}
    check("Malformed first header rejects without state or response writes",ok);
    ok=true;for(u32 dest:{0u,0x20000000u,0x20124001u,0x22000000u,0x21fffff0u,0x10124000u,0x30124000u}){ok &= fresh();request({20,0,0x80000002,0,dest});ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&!word(i,sif_cmd_lab::state+4)&&response()==std::vector<u32>(12,0);}
    check("Zero, unaligned, out-of-range and unselected EE buffers reject",ok);
    ok=true;for(unsigned n=0;n<4;++n){ok &= fresh()&&first();std::vector<u32> p={16,0,0x80000002,1};p[n]^=1;request(p);
        ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&word(i,sif_cmd_lab::state+4)==1&&response()==std::vector<u32>(12,0);}
    check("Malformed RPC-init header retains learned state without response",ok);
    check("Last full payload in EE RAM is accepted without overflow",fresh()&&first(0x21ffffe0)&&second()&&word(i,sif_cmd_lab::reply+4)==0x1ffffe0);
    std::printf("SIF RPC SELFTEST %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}
int sdk(const char* file,const char* output,bool absent_bind=false){
    Cpu c;GraphicsElfSession s(c);std::string error;
    if(!s.load_file(file,ExceptionMode::Stop,error,true,{},BootstrapProfile::KernelEntry))return 2;
    if(c.run(50000)!=Stop::Budget||c.cp0.status!=0x30c11)return 1;
    IopCpu i;i.attach_sif(c.sif());i.attach_sif1_dma(c.sif1_dma());
    if(!sif_cmd_lab::install(i,absent_bind)||!sif_cmd_lab::resume(i))return 2;
    auto q=qualify_elf(c,10122);
    auto report=[&](const char* suffix){return write_qualification(c,*s.gs(),*s.dma(),q,(std::string(output)+suffix).c_str(),error);};
    const u32 sregs=word(c,0x124f5c);
    if(c.stop!=Stop::Budget||c.instructions!=60122||c.pc!=0x107e50||c.cp0.status!=0x30c11||c.sif1_dma()->queued()!=2||word(c,sregs)||s.kernel()->sif_system()[2]||!report(".waiting.json"))return 1;
    Sif1Dma::Receipt receipt;
    for(unsigned n=0;n<2;++n){
        if(!c.sif1_dma()->receive(c,i,receipt)||receipt.id!=n+1||receipt.payload_bytes!=(n?16:32)||receipt.interrupt_requests!=1||!sif_cmd_lab::resume(i)||i.r[2]||word(i,sif_cmd_lab::state+4)!=n+1)return 1;
    }
    if(word(i,sif_cmd_lab::state+4)!=2||i.r[2])return 1;
    std::vector<Sif0Dma::Qword> stream;
    for(unsigned n=0;n<3;++n){const u32 a=sif_cmd_lab::reply+n*16;stream.push_back({u64(word(i,a))|(u64(word(i,a+4))<<32),u64(word(i,a+8))|(u64(word(i,a+12))<<32)});}
    std::printf("SDK_RPC_REPLY {\"iop_instructions\":%llu,\"iop_exceptions\":%llu,\"learned_buffer\":\"%08x\",\"sregs\":\"%08x\",\"wire_words\":[",(unsigned long long)i.instructions,(unsigned long long)i.exception_count,word(i,sif_cmd_lab::state),sregs);
    for(unsigned n=0;n<12;++n)std::printf("%s\"%08x\"",n?",":"",word(i,sif_cmd_lab::reply+n*4));
    std::puts("]}");
    if(stream[0].low!=(u64(0x125200)<<32|0x70000002)||stream[0].high||stream[1].low!=24||stream[1].high!=0x80000001||stream[2].low!=(u64(1)<<32)||stream[2].high||i.instructions!=124)return 1;
    const auto before=state(c);
    if(!c.sif0_dma()->receive(c,stream))return 1;
    auto after=state(c);after[9]=before[9];
    if(after!=before||word(c,sregs)||s.kernel()->sif_system()[2]||s.dma()->status()!=0x200020||!report(".delivered.json"))return 1;
    q=qualify_elf(c,1);
    if(c.instructions!=60122||!s.kernel()->dmac_active()||s.kernel()->dmac_interrupts()!=1||c.pc!=0x1087e0||word(c,sregs)||!report(".interrupt.json"))return 1;
    unsigned flag_writes=0;
    for(unsigned n=0;n<1024&&!s.kernel()->dmac_returns()&&c.stop==Stop::Budget;++n){
        const u32 old=word(c,sregs),at=c.pc;u32 opcode=0;c.instruction_word(at,opcode);
        q=qualify_elf(c,1);
        if(word(c,sregs)!=old){
            ++flag_writes;
            std::printf("SDK_RPC_FLAG {\"pc\":\"%08x\",\"opcode\":\"%08x\",\"before\":%u,\"after\":%u,\"rpcinit\":%u,\"in_callback\":%s}\n",at,opcode,old,word(c,sregs),s.kernel()->sif_system()[2],s.kernel()->dmac_active()?"true":"false");
            if(old||word(c,sregs)!=1||!s.kernel()->dmac_active()||!report(".flag.json"))return 1;
        }
    }
    after=state(c);after[5]=before[5];after[9]=before[9];
    if(after!=before||flag_writes!=1||word(c,sregs)!=1||s.kernel()->sif_system()[2]||s.kernel()->dmac_returns()!=1||s.kernel()->dmac_active()||!report(".ready.json"))return 1;
    // Execute the former failing SW as part of the unmodified instruction
    // stream. Keep its counted trace and then observe the complete DMA reset.
    q=qualify_elf(c,31);
    if(!report(""))return 2;
    std::printf("SDK_RPC_RESULT {\"stop\":\"%s\",\"pc\":\"%08x\",\"instructions\":%llu,\"sreg0\":%u,\"rpcinit\":%u,\"irqs\":%llu,\"returns\":%llu}\n",qualification_stop(c),c.fault_pc,(unsigned long long)c.instructions,word(c,sregs),s.kernel()->sif_system()[2],(unsigned long long)s.kernel()->dmac_interrupts(),(unsigned long long)s.kernel()->dmac_returns());
    if(c.stop!=Stop::Budget||c.fault_pc!=0x100f6c||c.code!=0xac400000||c.fault_address||c.instructions!=60242||c.exception_count||word(c,sregs)!=1||s.kernel()->sif_system()[2]!=1||s.kernel()->dmac_interrupts()!=1||s.kernel()->dmac_returns()!=1||!c.sif0_dma()->armed()||c.sif1_dma()->queued()||s.dma()->dmac()->initialization_writes()!=1)return 1;
    q=qualify_elf(c,17);
    if(!report(".reset.json"))return 2;
    if(c.stop!=Stop::Budget||c.pc!=0x100fb0||c.instructions!=60259||s.dma()->dmac()->initialization_writes()!=5||s.dma()->control()!=1||s.dma()->status()!=0x200000||!c.sif0_dma()->armed()||s.kernel()->dmac_returns()!=1)return 1;
    q=qualify_elf(c,2);
    if(c.stop!=Stop::Budget||c.pc!=0x107028||c.instructions!=60261||!report(".rom-query.json"))return 1;
    q=qualify_elf(c,20000);
    if(!report(".fio-wait.json"))return 2;
    const auto bind=c.sif1_dma()->transfer(0,0);
    if(c.stop!=Stop::Blocked||c.pc!=0x1058b8||c.instructions!=60519||c.exception_count||c.fault_address||s.kernel()->current_thread()||!bind||bind->bytes!=64||bind->destination!=0x18000||bind->attributes!=0x44||c.sif1_dma()->queued()!=1||c.sif1_dma()->summary(0).id!=3)return 1;
    std::printf("SDK_FIO_BIND {\"source\":\"%08x\",\"words\":[",bind->source);
    for(unsigned n=0;n<16;++n)std::printf("%s\"%08x\"",n?",":"",word(c,bind->source+n*4));
    std::printf("],\"reset_writes\":%llu,\"instructions\":%llu,\"wait_semaphore\":%u}\n",(unsigned long long)s.dma()->dmac()->initialization_writes(),(unsigned long long)c.instructions,s.kernel()->thread(1)->wait_semaphore);
    const auto stalled=state(c);
    if(c.run(1000)!=Stop::Blocked||state(c)!=stalled||c.sif1_dma()->queued()!=1||c.sif1_dma()->completions()!=2)return 1;
    if(absent_bind){
        const u32 client=word(c,bind->source+28),packet=word(c,bind->source+20);
        if(word(c,client)!=packet||word(c,client+8)!=19||word(c,client+36)||!(word(c,packet+16)&1))return 1;
        if(!c.sif1_dma()->receive(c,i,receipt)||receipt.id!=3||!sif_cmd_lab::resume(i)||word(i,sif_cmd_lab::state+4)!=3||i.r[2])return 1;
        stream.clear();for(unsigned n=0;n<5;++n){const u32 a=sif_cmd_lab::reply+n*16;stream.push_back({u64(word(i,a))|(u64(word(i,a+4))<<32),u64(word(i,a+8))|(u64(word(i,a+12))<<32)});}
        std::printf("SDK_BIND_END {\"iop_instructions\":%llu,\"iop_exceptions\":%llu,\"client\":\"%08x\",\"packet\":\"%08x\",\"words\":[",(unsigned long long)i.instructions,(unsigned long long)i.exception_count,client,packet);
        for(unsigned n=0;n<20;++n)std::printf("%s\"%08x\"",n?",":"",word(i,sif_cmd_lab::reply+n*4));
        std::puts("]}");
        if(!c.sif0_dma()->receive(c,stream)||c.stop!=Stop::Blocked||c.instructions!=60519||s.kernel()->thread_wakes()||s.kernel()->current_thread()||!report(".bind-delivered.json"))return 1;
        q=qualify_elf(c,1);
        if(c.stop!=Stop::Budget||c.instructions!=60519||c.pc!=0x1087e0||!s.kernel()->dmac_active()||s.kernel()->dmac_interrupts()!=2||s.kernel()->current_thread()||!report(".idle-irq.json"))return 1;
        unsigned signals=0;
        for(unsigned n=0;n<1024&&s.kernel()->dmac_returns()<2&&c.stop==Stop::Budget;++n){
            const u64 wakes=s.kernel()->thread_wakes();const u32 at=c.pc,service=c.GPR.r[3].UL[0];u32 opcode=0;c.instruction_word(at,opcode);
            q=qualify_elf(c,1);
            if(s.kernel()->thread_wakes()!=wakes){
                ++signals;
                std::printf("SDK_BIND_WAKE {\"pc\":\"%08x\",\"opcode\":\"%08x\",\"service\":%u,\"instructions\":%llu,\"current_thread\":%u,\"root_state\":%u}\n",at,opcode,service,(unsigned long long)c.instructions,s.kernel()->current_thread(),u32(s.kernel()->thread(1)->state));
                if(wakes||s.kernel()->thread_wakes()!=1||!s.kernel()->dmac_active()||s.kernel()->current_thread()||s.kernel()->thread(1)->state!=BootstrapKernel::ThreadState::Ready||!report(".bind-wake.json"))return 1;
            }
        }
        auto restored=state(c);restored[5]=stalled[5];restored[6]=stalled[6];
        if(restored!=stalled||signals!=1||s.kernel()->dmac_returns()!=2||s.kernel()->dmac_active()||s.kernel()->current_thread()!=1||word(c,client)||word(c,client+36)||(word(c,packet+16)&1)||!c.sif0_dma()->armed()||!report(".bind-return.json"))return 1;
        for(unsigned n=0;n<512&&c.pc!=0x108190&&c.stop==Stop::Budget;++n)q=qualify_elf(c,1);
        if(c.pc!=0x108190||c.GPR.r[2].UL[0]!=0x100001||c.sif1_dma()->queued()||!report(".bind-delay.json"))return 1;
        // Retire every original instruction in nopdelay, including all branch
        // delay slots. The host never shortens the loop or changes its counter.
        q=qualify_elf(c,8388616);
        if(c.pc!=0x1081b0||c.GPR.r[2].UL[0]||c.sif1_dma()->queued()||!report(".bind-delay-end.json"))return 1;
        q=qualify_elf(c,1000);if(!report(".bind-retry.json"))return 2;
        if(c.stop!=Stop::Blocked||c.instructions!=8449484||c.pc!=0x1058b8||c.exception_count||c.sif1_dma()->queued()!=1||c.sif1_dma()->summary(0).id!=4||s.kernel()->thread(1)->wait_semaphore!=20||word(c,client+36))return 1;
        const auto retry=c.sif1_dma()->transfer(0,0);
        std::printf("SDK_BIND_RETRY {\"instructions\":%llu,\"wakes\":%llu,\"wait_semaphore\":%u,\"client_server\":%u,\"words\":[",(unsigned long long)c.instructions,(unsigned long long)s.kernel()->thread_wakes(),s.kernel()->thread(1)->wait_semaphore,word(c,client+36));
        for(unsigned n=0;n<16;++n)std::printf("%s\"%08x\"",n?",":"",word(c,retry->source+n*4));
        std::puts("]}");
        const auto waiting=state(c);
        if(c.run(1000)!=Stop::Blocked||state(c)!=waiting||qualify_elf(c,1000).attempts||state(c)!=waiting)return 1;
    }
    return 0;
}
}
int main(int argc,char** argv){if(argc==4&&(!std::strcmp(argv[1],"--sdk-rpc")||!std::strcmp(argv[1],"--sdk-absent-bind")))return sdk(argv[2],argv[3],!std::strcmp(argv[1],"--sdk-absent-bind"));if(argc==2)return unit(argv[1]);return 2;}

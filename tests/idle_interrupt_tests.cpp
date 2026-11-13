// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/qualification.hpp"
#include "sif_cmd_lab_peer.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x100,descriptor=0x300000,marker=0x400000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 a){u64 v=0;c.read(a,4,v);return u32(v);}
u32 word(const IopCpu& c,u32 a){u32 v=0;c.read(a,4,v);return v;}
std::vector<u64> state(const Cpu& c){
    const auto k=c.bootstrap();std::vector<u64> r={c.pc,c.next_pc,c.instructions,c.exception_count,u64(c.stop),c.code,c.fault_pc,c.fault_address,c.delay_slot,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.timers()?c.timers()->cycles():0,c.gif_dma()->control(),c.gif_dma()->status(),k->dmac_interrupts(),k->dmac_returns(),k->dmac_active(),k->current_thread(),k->context_switches(),k->thread_wakes(),k->thread_blocks(),k->blocked_stops(),k->handled_calls(),word(c,marker)};
    for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(const auto& t:k->threads())for(u64 v:{u64(t.id),u64(t.state),u64(t.wait_semaphore),t.runs,t.blocks,u64(k->thread_saved_pc(t.id)),u64(k->thread_saved_sp(t.id))})r.push_back(v);
    for(const auto& s:k->semaphores())for(u32 v:{s.id,s.count,s.maximum,s.initial,s.option})r.push_back(v);
    return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession session(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s IDLE IRQ %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 a0=0,u32 a1=0,u32 a2=0,u32 a3=0){program(c,entry,{12});c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a0;c.GPR.r[5].UD[0]=a1;c.GPR.r[6].UD[0]=a2;c.GPR.r[7].UD[0]=a3;c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto park=[&](bool signal=true,bool registered=true,u32 channel=5,bool exit_root=false){
        if(!session.load_file(argv[1],ExceptionMode::Stop,error,true,{},BootstrapProfile::KernelEntry))return false;
        u32 args=0;for(const auto& r:session.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;
        if(!args||!service(60,0x200000,0xffffffffu,0x20000,args))return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];
        program(c,descriptor,{0,1,0,0,0,0});if(!service(64,descriptor))return false;
        program(c,handler,signal?std::vector<u32>{0x24040001,0x2403ffbd,12,0x00001025,0x03e00008,0}:std::vector<u32>{0x00001025,0x03e00008,0});
        if(registered&&!service(18,channel,handler,0xffffffffu))return false;
        if(!service(22,channel)||!service(120))return false;
        program(c,entry,exit_root?std::vector<u32>{0x24030023,12,13}:std::vector<u32>{0x24030044,0x24040001,12,0xad020000,13});
        c.GPR.r[8].UD[0]=marker;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        return c.run(100)==Stop::Blocked&&session.kernel()->thread(1)->state==(exit_root?BootstrapKernel::ThreadState::Dormant:BootstrapKernel::ThreadState::Waiting);
    };
    auto deliver=[&](){return c.sif0_dma()->receive(c,{{(u64(0x500000)<<32)|0x70000001u,0},{0x55667788,0xabcdef}});};
    bool ok=park();auto before=state(c);
    check("All-waiting process parks without executing its saved continuation",ok&&c.pc==entry+12&&!session.kernel()->current_thread()&&!word(c,marker));
    ok=!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before;
    const auto quiet=qualify_elf(c,100);ok &= !quiet.attempts&&!quiet.count&&state(c)==before;
    check("No pending event consumes no instructions, trace entries or clock ticks",ok);
    const auto count=c.instructions,cycles=c.timers()->cycles();ok=deliver();before=state(c);
    check("Real packet data commits while root remains blocked",ok&&c.stop==Stop::Blocked&&c.instructions==count&&word(c,0x500000)==0x55667788&&session.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Waiting&&c.dmac_pending()==0x20);
    check("Zero budget cannot consume a pending idle interrupt",c.run(0)==Stop::Blocked&&state(c)==before&&qualify_elf(c,0).attempts==0&&state(c)==before);
    check("Step enters owned DMAC callback without a counted instruction",c.step()&&c.stop==Stop::Running&&c.pc==handler&&c.instructions==count&&c.timers()->cycles()==cycles&&session.kernel()->dmac_active()&&!session.kernel()->current_thread()&&!c.dmac_pending());
    c.run(3);
    check("Guest interrupt signal makes waiter ready while callback retains CPU",session.kernel()->thread_wakes()==1&&session.kernel()->thread(1)->state==BootstrapKernel::ThreadState::Ready&&!session.kernel()->current_thread()&&session.kernel()->dmac_active()&&!word(c,marker));
    c.run(100);
    check("Return selects the woken saved frame before executing continuation",c.stop==Stop::Break&&word(c,marker)==1&&session.kernel()->current_thread()==1&&session.kernel()->thread(1)->runs==2&&session.kernel()->dmac_returns()==1&&!session.kernel()->dmac_active()&&!c.exception_count);
    park(false);deliver();c.run(100);before=state(c);
    check("Callback without a wake reparks without running waiting continuation",c.stop==Stop::Blocked&&session.kernel()->thread_wakes()==0&&session.kernel()->dmac_returns()==1&&session.kernel()->blocked_stops()==2&&!word(c,marker)&&!session.kernel()->current_thread());
    check("Acknowledged idle event cannot repeat or consume more budget",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before&&qualify_elf(c,100).attempts==0&&state(c)==before);
    ok=true;for(u32 status:{0u,1u,0x10800u,0x10001u,0x10801u|Cpu::status_exl,0x10801u|Cpu::status_erl,0x10401u}){park();deliver();c.cp0.status=status;before=state(c);ok &= !c.step()&&c.run(100)==Stop::Blocked&&state(c)==before;}
    check("Live IE, EIE, IM3, EXL and ERL guard idle event acceptance",ok);
    park();deliver();c.write(GifDma::ctrl_address,4,0);before=state(c);
    check("DMAE clear retains completion without resuming a waiter",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();deliver();c.write(GifDma::stat_address,4,0x200000);before=state(c);
    check("Disabled channel mask retains completion and blocked state",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park(true,false);deliver();before=state(c);
    check("Unregistered pending source stays blocked without native trap or ack",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();deliver();c.gif_dma()->dmac()->write_status(0x40000);c.gif_dma()->dmac()->complete_gif();before=state(c);
    check("Multiple DMAC sources cannot select an arbitrary idle callback",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();deliver();c.request_intc(11);c.write(Cpu::intc_mask_address,4,1u<<11);before=state(c);
    check("Mixed INTC and DMAC sources remain untouched while idle",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();deliver();c.exception_mode=ExceptionMode::Vector;before=state(c);
    check("Native vector mode cannot enter the HLE idle callback",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();deliver();++c.exception_count;before=state(c);
    check("Prior native exception epoch cannot be hidden by idle resume",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();deliver();c.delay_slot=true;before=state(c);
    check("Corrupt parked delay-slot state cannot enter an idle callback",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park(true,true,5,true);deliver();before=state(c);
    check("An exited process with no waiter cannot be revived by DMA",!c.step()&&c.run(100)==Stop::Blocked&&state(c)==before);
    park();program(c,handler,{0x48000000});deliver();c.run(100);before=state(c);
    check("A callback fault preserves its stop and cannot run a waiting frame",c.stop==Stop::Unsupported&&session.kernel()->dmac_active()&&!session.kernel()->thread_wakes()&&!word(c,marker)&&c.run(100)==Stop::Unsupported&&state(c)==before);
    ok=true;for(auto reason:{Stop::Break,Stop::Cancelled,Stop::Exception,Stop::AddressError,Stop::Unsupported}){park();deliver();c.stop=reason;before=state(c);ok &= !c.step()&&c.run(100)==reason&&state(c)==before;}
    check("Terminal stops keep their existing behavior despite pending DMA",ok);
    park();deliver();c.attach_timers({});c.run(100);
    check("Idle wake and return do not require an instruction-clock timer",c.stop==Stop::Break&&word(c,marker)==1&&session.kernel()->thread_wakes()==1&&!c.exception_count);
    park(true,true,2);c.gif_dma()->dmac()->complete_gif();c.run(100);
    check("Owned GIF completion uses the same bounded idle wake route",c.stop==Stop::Break&&word(c,marker)==1&&session.kernel()->dmac_returns()==1&&session.kernel()->thread_wakes()==1&&!c.sif0_dma()->packets());
    park();deliver();const auto q=qualify_elf(c,1);
    check("Qualification counts idle IRQ as one uncounted event boundary",q.attempts==1&&q.count==1&&!q.trace[0].counted&&q.trace[0].pc==entry+12&&c.pc==handler&&c.stop==Stop::Budget);
    auto finish=[&](unsigned chunk,bool step){if(step){while(c.step()){}}else for(unsigned n=0;n<1000&&(c.stop==Stop::Running||c.stop==Stop::Budget||c.stop==Stop::Blocked);++n){c.run(chunk);if(c.stop==Stop::Blocked)break;}return state(c);};
    park();deliver();const auto expected=finish(100,false);ok=c.stop==Stop::Break;
    for(unsigned chunk:{1u,2u,3u,7u}){park();deliver();ok &= finish(chunk,false)==expected;}
    park();deliver();ok &= finish(1,true)==expected;
    check("Whole run, small budgets and public step agree through idle wake",ok);
    IopCpu i;auto bridge=std::make_shared<SifRegisters>();
    auto request=[&](const std::vector<u32>& words){for(unsigned n=0;n<words.size();++n)i.write(sif_cmd_lab::request+n*4,4,words[n]);};
    auto response=[&](){std::vector<u32> out;for(unsigned n=0;n<20;++n)out.push_back(word(i,sif_cmd_lab::reply+n*4));return out;};
    auto peer=[&](u32 buffer=0x20125200){i.reset();i.attach_sif(bridge);if(!sif_cmd_lab::install(i,true)||!sif_cmd_lab::resume(i))return false;request({20,0,0x80000002,0,buffer});if(!sif_cmd_lab::resume(i))return false;request({16,0,0x80000002,1});return sif_cmd_lab::resume(i)&&word(i,sif_cmd_lab::state+4)==2;};
    const std::vector<u32> bind={64,0,0x80000009,0,5,0x20123f00,2,0x125b40,0x80000001,0,0,0,0,0,0,0};
    ok=peer();request(bind);ok &= sif_cmd_lab::resume(i);
    check("Decoded IOP builds missing-server END from actual bind pointers",ok&&word(i,sif_cmd_lab::state+4)==3&&i.r[2]==0&&response()==std::vector<u32>({0x70000004,0x125200,0,0,64,0,0x80000008,0,0,0x20123f00,0,0x125b40,0x80000009,0,0,0,0,0,0,0}));
    const auto complete=response();check("Extra peer resume cannot fabricate another bind response",sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&word(i,sif_cmd_lab::state+4)==3&&response()==complete);
    ok=true;for(unsigned n=0;n<4;++n){ok &= peer();const auto saved=response();auto bad=bind;bad[n]^=1;request(bad);ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&word(i,sif_cmd_lab::state+4)==2&&response()==saved;}
    check("Malformed BIND header cannot partially replace prior response",ok);
    ok=true;for(u32 pointer:{0u,0x123f00u,0x20123f10u,0x22000000u,0x21ffffe0u}){ok &= peer();const auto saved=response();auto bad=bind;bad[5]=pointer;request(bad);ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&response()==saved;}
    check("Packet pointers require bounded aligned selected EE RAM alias",ok);
    ok=true;for(u32 pointer:{0u,0x125b41u,0x1ffffdcu,0x80125b40u}){ok &= peer();const auto saved=response();auto bad=bind;bad[7]=pointer;request(bad);ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&response()==saved;}
    check("Client pointers require aligned physical RAM with full structure",ok);
    ok=true;for(u32 id:{0u,0x80000000u,0xffffffffu}){ok &= peer();const auto saved=response();auto bad=bind;bad[6]=id;request(bad);ok &= sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&response()==saved;}
    check("Zero or negative RPC IDs cannot commit a response",ok);
    ok=peer();auto bad=bind;bad[4]=4;const auto saved=response();request(bad);
    check("A nonbusy packet cannot be acknowledged",ok&&sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&response()==saved);
    ok=peer(0x21ffffe0);const auto short_buffer=response();request(bind);
    check("Advertised buffer must fit the complete64-byte END payload",ok&&sif_cmd_lab::resume(i)&&i.r[2]==0xffffffff&&response()==short_buffer);
    ok=peer(0x21ffffc0);auto edge=bind;edge[5]=0x21ffffc0;edge[7]=Cpu::ram_size-40;edge[8]=0x12345678;request(edge);
    check("Exact RAM ends and unknown server retain truthful NULL-server response",ok&&sif_cmd_lab::resume(i)&&!i.r[2]&&word(i,sif_cmd_lab::reply+4)==0x1ffffc0&&word(i,sif_cmd_lab::reply+36)==edge[5]&&word(i,sif_cmd_lab::reply+44)==edge[7]&&!word(i,sif_cmd_lab::reply+52));
    std::printf("IDLE IRQ SELFTEST %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
#include <limits>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x100,descriptor=0x300000,marker=0x400000,base=EeTimers::base+0x1000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 a){u64 v=0;c.read(a,4,v);return u32(v);}
std::vector<u64> timer_state(const EeTimers& t){std::vector<u64> v{t.cycles(),t.reads(),t.writes(),t.irq_events()};for(const auto& c:t.counters()){v.push_back(c.count);v.push_back(c.mode);v.push_back(c.target);}return v;}
std::vector<u64> state(const Cpu& c){auto v=timer_state(*c.timers());for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}for(u64 x:{u64(c.pc),u64(c.next_pc),c.instructions,c.exception_count,u64(c.stop),u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),u64(c.intc_status()),u64(c.intc_mask()),u64(word(c,marker)),u64(c.bootstrap()->current_thread()),c.bootstrap()->thread_wakes(),c.bootstrap()->list_returns(),c.bootstrap()->idle_cycles(),c.bootstrap()->idle_advances()})v.push_back(x);return v;}
// Independent per-tick oracle; avoids iterating 512 EE cycles per tick.
u32 next_scalar(const EeTimers& timer,u32 mask,u64& distance){u32 result=0;u64 best=0;for(unsigned i=0;i<4;++i){auto c=timer.counters()[i];if(!(mask&(1u<<(9+i)))||!(c.mode&0x80))continue;const unsigned div=(c.mode&3)==0?2:(c.mode&3)==1?32:512;for(u32 tick=1;tick<=65536;++tick){c.count=u16(c.count+1);const bool ov=!c.count&&(c.mode&0x200)&&!(c.mode&0x800);const bool eq=c.count==c.target&&(c.mode&0x100)&&!(c.mode&0x400);if(ov||eq){const u64 delta=u64(tick)*div-timer.cycles()%div;if(!result||delta<best){best=delta;result=1u<<(9+i);}else if(delta==best)result|=1u<<(9+i);break;}if(c.count==c.target&&(c.mode&0x40))c.count=0;}}
    if(result)distance=best;
    return result;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    unsigned passed=0,total=0;auto check=[&](const char* text,bool ok){++total;passed+=ok;std::printf("%s IDLE CLOCK %02u %s\n",ok?"PASS":"FAIL",total,text);};
    EeTimers t;u64 delta=17;auto held=timer_state(t);check("Disabled/empty event query preserves output and every observer",!t.next_irq(0x1e00,delta)&&delta==17&&timer_state(t)==held);
    u32 seed=0x12345678;auto random=[&]{seed=seed*1664525+1013904223;return seed;};bool ok=true;
    for(unsigned n=0;n<160;++n){EeTimers bank;bank.advance(random()%1024);for(unsigned i=0;i<4;++i){const u32 a=EeTimers::base+i*0x800;u32 mode=0x80|random()%3;if(random()&1)mode|=0x100;if(random()&1)mode|=0x200;if((mode&0x100)&&(random()&1))mode|=0x40;bank.write(a,4,random());bank.write(a+0x20,4,n%9?random():0);bank.write(a+0x10,4,mode);}if(n%3==0)bank.advance(40000000);const auto before=timer_state(bank);u64 actual=91,expected=91;const u32 mask=random()&0x1e00;const u32 ref=next_scalar(bank,mask,expected),pred=bank.next_irq(mask,actual);ok &= pred==ref&&actual==expected&&timer_state(bank)==before;if(pred){EeTimers a=bank;ok &= !(a.advance(actual-1)&mask);ok &= (a.advance(1)&mask)==pred;}}
    check("Next edge matches per-tick oracle and delta-1/delta across 160 varied banks",ok);
    t=EeTimers{};t.write(EeTimers::base+0x20,4,3);t.write(EeTimers::base+0x10,4,0x180);t.write(EeTimers::base+0x820,4,3);t.write(EeTimers::base+0x810,4,0x180);
    check("Simultaneous timer sources are preserved rather than arbitrarily selected",t.next_irq(0x1e00,delta)==0x600&&delta==6&&t.next_irq(0x400,delta)==0x400);
    t=EeTimers{};t.write(EeTimers::base+0x20,4,3);t.write(EeTimers::base+0x10,4,0x3c0);t.advance(6);held=timer_state(t);delta=7;
    check("Latched compare with nonzero zero-return target cannot overflow later",!t.next_irq(0x200,delta)&&delta==7&&timer_state(t)==held);
    t=EeTimers{};t.advance(std::numeric_limits<u64>::max()-20);t.write(EeTimers::base+0x10,4,0x180);t.write(EeTimers::base+0x20,4,31);const auto ref=t.next_irq(0x200,delta);EeTimers split=t;ok=ref==0x200&&split.advance(delta-1)==0&&split.advance(1)==ref;
    check("64-bit clock rollover preserves divider phase and the predicted edge",ok);
    Cpu c;GraphicsElfSession s(c);std::string error;
    auto call=[&](u32 id,u32 a=0,u32 b=0,u32 d=0){program(c,entry,{12});c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a;c.GPR.r[5].UD[0]=b;c.GPR.r[6].UD[0]=d;c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto park=[&](bool enabled=true,bool wake=true,bool registered=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,true,{},BootstrapProfile::KernelEntry))return false;
        s.kernel()->set_idle_timers(enabled);
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;if(!args||!call(60,0x200000,0xffffffff,0x20000))return false;
        program(c,descriptor,{0,1,0,0,0,0});if(!call(64,descriptor))return false;
        program(c,handler,wake?std::vector<u32>{0xae110000,0x24040001,0x2403ffbd,12,0x00001025,0x03e00008,0}:std::vector<u32>{0xae110000,0x00001025,0x03e00008,0});
        if(registered&&!call(16,11,handler,0xffffffff))return false;
        if(!call(20,11))return false;
        program(c,entry,{0x24030044,0x24040001,12,0xae420000,13});c.GPR.r[16].UD[0]=base+0x10;c.GPR.r[17].UD[0]=0x400;c.GPR.r[18].UD[0]=marker;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.cp0.status=0x10401;
        if(c.run(100)!=Stop::Blocked)return false;
        c.write(base,4,0);c.write(base+0x20,4,3);c.write(base+0x10,4,0x180);return true;
    };
    ok=park(false);auto before=state(c);delta=123;check("Legacy parked profile never advances timer time",ok&&!s.kernel()->advance_idle(c,~u64(0),delta)&&delta==123&&state(c)==before);
    c.request_intc(11);before=state(c);check("Legacy idle INTC behavior is retained even with an existing pending source",c.run(10)==Stop::Blocked&&state(c)==before);
    park();before=state(c);delta=123;check("Zero idle allowance preserves all CPU/timer/waiter state",!s.kernel()->advance_idle(c,0,delta)&&delta==123&&state(c)==before);
    u64 prediction=0;c.timers()->next_irq(c.intc_mask(),prediction);const auto instructions=c.instructions;const auto pc=c.pc;const auto status=c.cp0.status;
    ok=s.kernel()->advance_idle(c,~u64(0),delta);check("Idle jump reaches a real compare edge without executing or waking the waiter",ok&&delta==prediction&&c.instructions==instructions&&c.pc==pc&&c.cp0.status==status&&c.stop==Stop::Blocked&&(c.intc_status()&c.intc_mask())==0x800&&c.timers()->irq_events()==1&&!s.kernel()->thread_wakes()&&s.kernel()->idle_cycles()==delta);
    before=state(c);check("An already pending IRQ cannot be skipped by another idle jump",!s.kernel()->advance_idle(c,99999,delta)&&state(c)==before);
    check("Idle IRQ dispatch consumes a boundary but no counted instruction",c.step()&&c.pc==handler&&c.instructions==instructions&&s.kernel()->interrupt_active()&&!s.kernel()->current_thread());
    c.run(100);check("Guest iSignalSema plus IRQ return restores the actual waiting continuation",c.stop==Stop::Break&&word(c,marker)==1&&s.kernel()->thread_wakes()==1&&s.kernel()->list_returns()==1&&!c.exception_count);
    park(true,false);s.kernel()->advance_idle(c,~u64(0),delta);c.run(100);before=state(c);check("Non-waking handler reparks and does not execute waiting code",c.stop==Stop::Blocked&&!s.kernel()->thread_wakes()&&!word(c,marker)&&s.kernel()->list_returns()==1&&!s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before);
    park();prediction=0;c.timers()->next_irq(c.intc_mask(),prediction);const auto parked_instructions=c.instructions;
    ok=s.kernel()->advance_idle(c,1,delta)&&delta==1&&!c.intc_pending();
    ok &= s.kernel()->advance_idle(c,prediction-2,delta)&&delta==prediction-2&&!c.intc_pending();
    ok &= s.kernel()->advance_idle(c,1,delta)&&delta==1&&c.intc_pending()&&c.instructions==parked_instructions&&s.kernel()->idle_cycles()==prediction&&s.kernel()->idle_advances()==3;
    check("Partial idle allowances preserve phase and stop exactly at the same edge",ok);
    ok=true;for(u32 cp:{0u,1u,0x10001u,0x10401u|Cpu::status_exl,0x10401u|Cpu::status_erl}){park();c.cp0.status=cp;before=state(c);ok &= !s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before;}
    check("IE/EIE/IM2/EXL/ERL guard time advancement before any side effects",ok);
    park();c.write(Cpu::intc_mask_address,4,1u<<11);before=state(c);check("Closed INTC mask leaves idle time unchanged",!s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before);
    park(true,true,false);before=state(c);check("Unowned next event cannot silently advance the process",!s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before);
    ok=true;for(unsigned kind=0;kind<3;++kind){park();if(kind==0)c.exception_mode=ExceptionMode::Vector;if(kind==1)c.delay_slot=true;if(kind==2)++c.exception_count;before=state(c);ok &= !s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before;}
    check("Vector mode, delay slots and prior exception epochs reject unchanged",ok);
    park();auto timer=c.timers();c.attach_timers({});delta=17;ok=!s.kernel()->advance_idle(c,~u64(0),delta)&&delta==17;c.attach_timers(timer);check("Missing timer bank cannot advance time",ok);
    park();c.write(EeTimers::base,4,0);c.write(EeTimers::base+0x20,4,3);c.write(EeTimers::base+0x10,4,0x180);c.write(Cpu::intc_mask_address,4,1u<<9);before=state(c);check("Tied mixed INTC events remain explicit and untouched",!s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before);
    park();c.write(EeTimers::base,4,0);c.write(EeTimers::base+0x20,4,1);c.write(EeTimers::base+0x10,4,0x180);c.write(Cpu::intc_mask_address,4,1u<<9);before=state(c);check("Earlier enabled unowned source is not skipped to reach an owned timer",!s.kernel()->advance_idle(c,~u64(0),delta)&&state(c)==before);
    park();c.write(EeTimers::base,4,0);c.write(EeTimers::base+0x20,4,1);c.write(EeTimers::base+0x10,4,0x180);ok=s.kernel()->advance_idle(c,~u64(0),delta);check("Masked earlier timer still counts/latches while the owned event is reached",ok&&c.intc_status()==0xa00&&(c.intc_status()&c.intc_mask())==0x800&&c.timers()->irq_events()==2);
    auto finish=[&](u64 chunk){for(unsigned n=0;n<100&&(c.stop==Stop::Blocked||c.stop==Stop::Budget||c.stop==Stop::Running);++n){c.run(chunk);if(c.stop==Stop::Blocked)break;}return state(c);};
    park();s.kernel()->advance_idle(c,~u64(0),delta);const auto expected=finish(100);ok=c.stop==Stop::Break;for(u64 chunk:{1u,2u,3u,7u}){park();s.kernel()->advance_idle(c,~u64(0),delta);ok &= finish(chunk)==expected;}
    check("Split execution agrees through IRQ entry, signal, return and resumed root",ok);
    std::printf("IDLE CLOCK %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

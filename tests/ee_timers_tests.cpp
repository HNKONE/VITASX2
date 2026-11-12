// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
#include <limits>
using namespace vitasx2;
namespace {
constexpr u32 base=EeTimers::base,entry=0x100000;
std::vector<u64> state(const EeTimers& t){
    std::vector<u64> v={t.cycles(),t.reads(),t.writes(),t.irq_events()};
    for(const auto& c:t.counters()){v.push_back(c.count);v.push_back(c.mode);v.push_back(c.target);}
    return v;
}
std::vector<u64> state(const Cpu& c){
    auto v=state(*c.timers());for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}
    for(u64 x:{u64(c.pc),u64(c.next_pc),c.instructions,u64(c.stop),u64(c.fault_pc),u64(c.delay_slot),u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),c.exception_count,u64(c.intc_status()),u64(c.intc_mask())})v.push_back(x);
    return v;
}
u32 address(unsigned i,unsigned r){return base+i*0x800+r;}
bool write(EeTimers& t,unsigned i,unsigned r,u32 value){return t.write(address(i,r),4,value);}
u32 read(EeTimers& t,unsigned i,unsigned r){u32 v=0xdeadbeef;t.read(address(i,r),4,v);return v;}
// Independent scalar oracle: consume individual cycles and compare transitions.
struct Scalar {
    std::array<EeTimers::Counter,4> counters;u64 cycles,events;
    explicit Scalar(const EeTimers& t):counters(t.counters()),cycles(t.cycles()),events(t.irq_events()){}
    u32 advance(unsigned n){u32 irq=0;while(n--){++cycles;for(unsigned i=0;i<4;++i){auto& c=counters[i];const unsigned div=(c.mode&3)==0?2:(c.mode&3)==1?32:512;
        if(!(c.mode&0x80)||cycles%div)continue;
        c.count=u16(c.count+1);
        if(c.count==0&&(c.mode&0x200)&&!(c.mode&0x800)){c.mode|=0x800;irq|=u32(1)<<(9+i);++events;}
        if(c.count==c.target&&(c.mode&0x100)){
            if(!(c.mode&0x400)){c.mode|=0x400;irq|=u32(1)<<(9+i);++events;}
            if(c.mode&0x40)c.count=0;
        }
    }}return irq;}
    bool matches(const EeTimers& t) const {if(cycles!=t.cycles()||events!=t.irq_events())return false;for(unsigned i=0;i<4;++i){const auto& a=counters[i];const auto& b=t.counters()[i];if(a.count!=b.count||a.mode!=b.mode||a.target!=b.target)return false;}return true;}
};
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s EE-TIMERS %02u %s\n",ok?"PASS":"FAIL",total,name);};
    EeTimers t;bool ok=!t.cycles()&&!t.reads()&&!t.writes()&&!t.irq_events();for(const auto& c:t.counters())ok &= !c.count&&!c.mode&&c.target==0xffff;
    check("Selected reset has four disabled counters and FFFF targets",ok);
    ok=true;for(unsigned i=0;i<4;++i)for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned r:{0u,0x10u,0x20u})ok &= EeTimers::mapped(address(i,r)+alias,4);
    check("COUNT/MODE/TARGET decode all four banks and KSEG aliases",ok);
    auto before=state(t);u32 output=0x12345678;ok=true;
    for(u32 a:{base+1,base+4,base+0x30,base+0x830,base+0x1030,base+0x1830,base+0x2000,0xf0001810u})ok &= !EeTimers::mapped(a,4)&&!t.read(a,4,output)&&!t.write(a,4,0);
    for(unsigned width:{0u,1u,2u,3u,8u,16u})ok &= !t.read(base,width,output)&&!t.write(base,width,0)&&!EeTimers::mapped(base,width);
    check("Holes, HOLD, invalid widths and alignment reject without any bus effects",ok&&output==0x12345678&&state(t)==before);
    write(t,3,0,0xabcdef12);write(t,3,0x20,0x12345678);
    check("COUNT and TARGET writes truncate to 16 bits; read upper lanes are zero",read(t,3,0)==0xef12&&read(t,3,0x20)==0x5678);
    before=state(t);ok=true;for(u32 mode:{3u,4u,0x40u,0x80u|0x40u,0x1000u,0xffffffffu})ok &= !write(t,3,0x10,mode)&&state(t)==before;
    check("External clocks, gates, reserved modes and unselected ZRET combination reject atomically",ok);
    t=EeTimers{};t.advance(999999);check("Disabled counters remain stopped while the external clock advances",t.cycles()==999999&&!t.counters()[0].count&&!t.irq_events());
    ok=true;for(unsigned clock=0;clock<3;++clock){EeTimers a;const unsigned divisor=clock==0?2:clock==1?32:512;write(a,0,0x10,0x80|clock);a.advance(divisor-1);ok &= a.counters()[0].count==0;a.advance(1);ok &= a.counters()[0].count==1;}
    check("BUSCLK, BUSCLK/16 and BUSCLK/256 divide EE cycles by 2/32/512",ok);
    t=EeTimers{};t.advance(31);write(t,0,0x10,0x81);t.advance(1);ok=t.counters()[0].count==1;write(t,0,0x10,0);t.advance(31);write(t,0,0x10,0x80);t.advance(1);
    check("Mode changes and pause/resume retain global divider phase",ok&&t.counters()[0].count==2);
    t=EeTimers{};write(t,0,0x10,0x80);t.advance(1);write(t,0,0,7);t.advance(1);
    check("COUNT writes preserve the current clock phase",t.counters()[0].count==8);
    ok=true;for(unsigned i=0;i<4;++i){EeTimers a;write(a,i,0x20,2);write(a,i,0x10,0x180);ok &= a.advance(3)==0&&a.advance(1)==(u32(1)<<(9+i))&&a.counters()[i].mode==0x580&&a.counters()[i].count==2;}
    check("Compare hits latch EQUF and route each timer to INTC bits 9..12",ok);
    t=EeTimers{};write(t,0,0x20,1);write(t,0,0x10,0x80);t.advance(2);ok=t.counters()[0].mode==0x80;write(t,0,0,0xffff);t.advance(2);
    check("Disabled compare/overflow IRQs do not set their event flags",ok&&t.counters()[0].mode==0x80);
    t=EeTimers{};write(t,0,0x20,1);write(t,0,0x10,0x180);t.advance(2);before=state(t);u32 v=read(t,0,0x10);ok=v==0x580;before[1]++;
    check("Reading MODE leaves event flags latched",ok&&state(t)==before);
    check("A latched compare flag suppresses additional IRQ edges",t.advance(2*65536)==0&&t.irq_events()==1);
    write(t,0,0x10,0x580);ok=t.counters()[0].mode==0x180;
    check("MODE W1C rearms compare at the next match without immediate firing",ok&&t.advance(2*65536)==0x200&&t.irq_events()==2);
    t=EeTimers{};write(t,3,0,0xffff);write(t,3,0x10,0x280);
    check("FFFF-to-zero transition latches OVFF and raises timer 3 IRQ",t.advance(2)==0x1000&&t.counters()[3].count==0&&t.counters()[3].mode==0xa80);
    t=EeTimers{};write(t,0,0x20,2);write(t,0,0,3);write(t,0,0x10,0x180);ok=t.advance(2*(65536-3+1))==0;
    check("A target behind COUNT waits through overflow before comparison",ok&&t.advance(2)==0x200&&t.counters()[0].count==2);
    t=EeTimers{};write(t,0,0,7);write(t,0,0x20,7);write(t,0,0x10,0x180);
    check("A newly written equal target waits a full counter revolution",t.advance(2*65535)==0&&t.advance(2)==0x200);
    t=EeTimers{};write(t,0,0x20,0xffff);write(t,0,0,0xfffe);write(t,0,0x10,0x380);ok=t.advance(2)==0x200&&t.counters()[0].mode==0x780;ok &= t.advance(2)==0x200&&t.counters()[0].mode==0xf80;
    check("Compare FFFF and following overflow are distinct sticky events",ok&&t.irq_events()==2);
    write(t,0,0x10,0x780);ok=t.counters()[0].mode==0xb80;write(t,0,0x10,0x380);ok &= t.counters()[0].mode==0xb80;write(t,0,0x10,0xc00);
    check("W1C clears only selected flags; control fields are replaced independently",ok&&t.counters()[0].mode==0);
    t=EeTimers{};write(t,0,0x20,3);write(t,0,0x10,0x1c0);ok=t.advance(18)==0x200&&t.counters()[0].count==0;ok &= t.advance(20)==0&&t.counters()[0].count==1;
    check("Zero return repeats counting even while its compare flag remains set",ok&&t.irq_events()==1);
    t=EeTimers{};write(t,0,0x20,0);write(t,0,0x10,0x3c0);
    check("Target zero coincides with wrap and latches both enabled events",t.advance(2*65536)==0x200&&t.counters()[0].count==0&&t.counters()[0].mode==0xfc0&&t.irq_events()==2);
    u32 seed=0x12345678;auto random=[&]{seed=seed*1664525u+1013904223u;return seed;};ok=true;
    for(unsigned n=0;n<96;++n){EeTimers a;a.advance(random()%513);for(unsigned i=0;i<4;++i){u32 mode=0x80|(random()%3);if(random()&1)mode|=0x100;if(random()&1)mode|=0x200;if((mode&0x100)&&(random()&1))mode|=0x40;
        write(a,i,0,random());write(a,i,0x20,n%8==0?0:random());write(a,i,0x10,mode);}
        Scalar ref(a);for(unsigned delta:{1u,31u,513u,131079u}){const auto expected=ref.advance(delta);ok &= a.advance(delta)==expected&&ref.matches(a);}
    }
    check("Bulk counter arithmetic agrees with independent per-cycle oracle across 96 configurations",ok);
    EeTimers a,b;for(unsigned i=0;i<4;++i){write(a,i,0,17);write(a,i,0x20,i?0:7);write(a,i,0x10,0x380|(i%3));write(b,i,0,17);write(b,i,0x20,i?0:7);write(b,i,0x10,0x380|(i%3));}a.advance(1);b.advance(1);const u64 huge=std::numeric_limits<u64>::max();u32 irq=a.advance(huge);u32 split=b.advance(huge-1)|b.advance(1);
    check("Maximum 64-bit deltas and clock wrap are bounded and partition-independent",irq==split&&state(a)==state(b));
    Cpu c;if(!c.ready())return 2;
    auto fresh=[&]{c.reset();auto timer=std::make_shared<EeTimers>();c.attach_timers(timer);return timer;};
    auto timer=fresh();c.write(base+0x1800,4,0xabcdef12);u64 lane=~u64(0);ok=c.read(0xb0001800,4,lane)&&lane==0xef12&&c.mapped(base+0x1810,4)&&c.writable_mapped(base+0x1820,4);
    check("CPU bus uses word registers and zero-extended KSEG reads",ok&&!c.mapped(base+0x1800,2)&&!c.writable_mapped(base+0x1830,4));
    c.reset();lane=0x1122;check("Unattached raw CPU keeps timer MMIO unsupported",!c.timers()&&!c.read(base+0x1810,4,lane)&&lane==0x1122&&!c.write(base+0x1810,4,0));
    timer=fresh();write(*timer,3,0x10,0x80);c.run(20);
    check("Instruction-clock run advances only the attached timer profile",c.instructions==20&&timer->cycles()==20&&timer->counters()[3].count==10);
    before=state(c);c.run(0);ok=state(c)==before;c.stop=Stop::Cancelled;before=state(c);ok &= !c.step()&&c.run(100)==Stop::Cancelled&&state(c)==before;
    check("Zero budget, cancellation and stopped execution do not advance time",ok);
    timer=fresh();c.pc=entry+1;c.next_pc=entry+5;c.step();ok=!c.instructions&&!timer->cycles();timer=fresh();c.pc=0x10000000;c.next_pc=c.pc+4;c.step();
    check("Misaligned and unmapped instruction fetches consume no timer cycle",ok&&!c.instructions&&!timer->cycles());
    ok=true;for(u32 op:{0x48000000u,12u,13u,0x8d090000u}){timer=fresh();c.GPR.r[8].UD[0]=0x10002000;c.write(entry,4,op);c.step();ok &= c.stop!=Stop::Running&&c.instructions==1&&timer->cycles()==1;}
    check("Counted unsupported, syscall, BREAK and memory attempts each consume one lab cycle",ok);
    timer=fresh();write(*timer,3,0x20,1);write(*timer,3,0x10,0x1c0);c.run(2);
    check("Timer event latches INTC even when its mask is closed",c.instructions==2&&c.intc_status()==0x1000&&!c.intc_pending()&&timer->counters()[3].mode==0x5c0);
    c.write(Cpu::intc_mask_address,4,0x1000);c.cp0.status=0x10401;const auto counted=c.instructions,cycles=timer->cycles();c.run(1);
    check("Unmasking a pending timer IRQ delivers CP0 before another instruction or cycle",c.stop==Stop::Exception&&c.cp0.cause==0x400&&c.cp0.epc==entry+8&&c.instructions==counted&&timer->cycles()==cycles&&c.exception_count==1);
    c.write(Cpu::intc_stat_address,4,0x1000);ok=!c.intc_status();c.stop=Stop::Running;c.cp0.status=0;c.run(8);
    check("INTC acknowledgement alone does not rearm a latched timer event flag",ok&&!c.intc_status()&&timer->irq_events()==1);
    c.write(base+0x1810,4,0x5c0);c.run(2);
    check("Clearing EQUF permits the next periodic event to reassert INTC",c.intc_status()==0x1000&&timer->irq_events()==2);
    timer=fresh();write(*timer,3,0x20,1);write(*timer,3,0x10,0x180);c.write(Cpu::intc_mask_address,4,0x1000);c.cp0.status=0x10401;c.exception_mode=ExceptionMode::Vector;
    c.GPR.r[16].UD[0]=base+0x1810;c.GPR.r[17].UD[0]=0x400;c.GPR.r[18].UD[0]=Cpu::intc_stat_address;c.GPR.r[19].UD[0]=0x1000;
    c.write(0x200,4,0xae110000);c.write(0x204,4,0xae530000);c.write(0x208,4,0x42000018);c.run(2);c.stop=Stop::Running;c.step();ok=c.pc==0x80000200&&c.exception.dispatched&&timer->cycles()==2;
    c.step();c.step();c.step();
    check("Guest IRQ handler can acknowledge timer/INTC and ERET to interrupted code",ok&&c.pc==entry+8&&timer->cycles()==5&&!(c.cp0.status&2)&&!c.intc_status()&&timer->counters()[3].mode==0);
    timer=fresh();write(*timer,3,0x20,1);write(*timer,3,0x10,0x180);timer->advance(1);c.write(entry,4,0x10000001);c.write(Cpu::intc_mask_address,4,0x1000);c.cp0.status=0x10401;c.step();c.step();
    check("Timer IRQ at a branch delay boundary retains BD and branch EPC",c.cp0.cause==0x80000400&&c.cp0.epc==entry&&c.instructions==1&&timer->cycles()==2);
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl,0u}){timer=fresh();write(*timer,3,0x20,1);write(*timer,3,0x10,0x180);c.write(Cpu::intc_mask_address,4,0x1000);c.cp0.status=0x10401|status;if(!status)c.cp0.status=0;c.run(5);ok &= c.instructions==5&&!c.exception_count&&c.intc_pending()&&timer->cycles()==5;}
    check("EXL, ERL and disabled IE defer interrupts while counters continue",ok);
    ok=true;for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du}){timer=fresh();c.GPR.r[8].UD[0]=base+0x1810;c.write(entry,4,(op<<26)|(8<<21)|(9<<16)|1);c.step();ok &= c.stop==Stop::AddressError&&!timer->reads()&&!timer->writes();}
    check("Merge loads/stores do not apply RAM read-modify-write semantics to timer ports",ok);
    const std::vector<u32> program={0x3c081000,0x35081800,0x24090003,0xad090020,0x240901c0,0xad090010,0x240a0011,0x254affff,0x1540fffe,0,13};
    auto prepare=[&]{timer=fresh();for(unsigned n=0;n<program.size();++n)c.write(entry+n*4,4,program[n]);};
    prepare();c.run(1000);const auto expected=state(c);ok=c.stop==Stop::Break&&c.intc_status()==0x1000&&timer->irq_events()==1;
    for(u32 budget:{1u,2u,3u,7u,32u}){prepare();while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);ok &= state(c)==expected;}
    prepare();while(c.step()){};ok &= state(c)==expected;
    check("Guest register writes, loops and timer IRQ state agree for run/step/small budgets",ok);
    timer=fresh();c.run(3);auto held=timer;before=state(*timer);c.reset();
    check("CPU reset detaches timer process state without mutating held diagnostics",!c.timers()&&state(*held)==before);
    std::string error;
    {GraphicsElfSession s(c);ok=s.load_file(argv[1],ExceptionMode::Stop,error,true)&&bool(c.timers());c.run(5);held=c.timers();before=state(*held);
        ok &= !s.load_file("",ExceptionMode::Stop,error,true)&&c.timers()==held&&state(*held)==before;
        check("Rejected graphics ELF load preserves the current timer attachment and time",ok);
        check("Accepted bootstrap reload installs a fresh stopped timer bank",s.load_file(argv[1],ExceptionMode::Stop,error,true)&&c.timers()!=held&&!c.timers()->cycles()&&!c.timers()->counters()[3].mode);
        check("Accepted raw reload detaches bootstrap timers",s.load_file(argv[1],ExceptionMode::Stop,error)&&!c.timers());
        s.load_file(argv[1],ExceptionMode::Stop,error,true);
    }
    check("Loaded session destruction detaches its timer clock",!c.timers());
    std::printf("EE TIMERS %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x200;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
std::vector<u64> registers(const Cpu& c){
    std::vector<u64> r;for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto g:{c.HI,c.LO}){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(u32 f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.cp0_config()})r.push_back(v);
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=registers(c);const auto k=c.bootstrap();const auto g=c.gs_control();
    for(u64 x:{u64(c.pc),u64(c.next_pc),c.instructions,c.exception_count,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),k?k->handled_calls():0,k?u64(k->last_service()):0,k?u64(k->last_pc()):0,g?u64(g->imr()):0,g?g->writes():0,g?g->soft_resets():0,g?g->imr_gets():0,g?g->imr_puts():0,c.timers()?c.timers()->cycles():0})r.push_back(x);
    return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;unsigned passed=0,total=0;
    std::shared_ptr<GsControl> control;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s GS IMR %02u %s\n",ok?"PASS":"FAIL",total,label);};
    auto service=[&](u32 id,u64 value=0){
        program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;
        c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=value;return c.run(1)==Stop::Budget;
    };
    auto fresh=[&](bool root=true,GsControl::Profile profile=GsControl::Profile::KernelImr,bool bootstrap=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,bootstrap))return false;
        control=std::make_shared<GsControl>(profile);c.attach_gs_control(control);
        if(!root||!bootstrap)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[5].UD[0]=0xffffffff;c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;
        return args&&service(60,0x200000);
    };
    if(!fresh())return 2;
    check("Explicit kernel profile starts masked with zero ABI counters",control->kernel_imr_enabled()&&control->imr()==0x7f00&&!control->imr_gets()&&!control->imr_puts());
    check("Get returns retained mask rather than CSR MMIO mirror",service(112)&&c.GPR.r[2].UD[0]==0x7f00&&control->imr_gets()==1&&!control->writes());
    check("Put returns previous mask and commits normalized argument",service(113,0xffffffffffff0000ULL)&&c.GPR.r[2].UD[0]==0x7f00&&control->imr()==0x6000&&control->writes()==1&&control->imr_puts()==1);
    check("A second put returns the replaced value, not its own input",service(113,0x5500)&&c.GPR.r[2].UD[0]==0x6000&&control->imr()==0x7500);
    bool ok=true;
    for(u32 id:{112u,113u,u32(-112),u32(-113)}){
        fresh();for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x1234000000000000ULL+n;c.GPR.r[n].UD[1]=0x8877665500000000ULL+n;}
        for(unsigned n=0;n<32;++n)c.fpr[n]=0x3f800000+n;
        c.HI.UD[0]=7;c.HI.UD[1]=8;c.LO.UD[0]=9;c.LO.UD[1]=10;c.fcr31=0x800000;c.fpu_acc=0x41200000;c.sa=17;
        c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=0xfedcba9876541200ULL;auto expected=registers(c);expected[4]=0x7f00;
        ok &= service(id,c.GPR.r[4].UD[0])&&registers(c)==expected&&!c.exception_count;
    }
    check("All four IDs preserve CPU data and upper V0 lane except low return value",ok);
    fresh();u32 previous=0x7f00;ok=true;
    for(u32 bits=0;bits<65536;++bits){
        const u32 value=(bits&0x1f00)|0x6000;
        ok &= service(113,0xdeadbeef00000000ULL|bits)&&c.GPR.r[2].UD[0]==previous&&control->imr()==value;
        ok &= service(112,~u64(0))&&c.GPR.r[2].UD[0]==value;
        const u32 other=((~bits)&0x1f00)|0x6000;
        ok &= service(u32(-113),0xfedcba9800000000ULL|u32(~bits))&&c.GPR.r[2].UD[0]==value&&control->imr()==other;
        ok &= service(u32(-112),Cpu::rom_base)&&c.GPR.r[2].UD[0]==other;
        previous=other;
    }
    check("Entire 16-bit space passes normal/interrupt exchange and get round trips",ok&&control->imr_gets()==131072&&control->imr_puts()==131072&&control->writes()==131072);
    fresh();c.write(GsControl::imr_address,8,0x1100);ok=service(112)&&c.GPR.r[2].UD[0]==0x7100;
    ok &= service(113,0x200)&&c.GPR.r[2].UD[0]==0x7100;
    u64 mirrored=0;c.read(GsControl::imr_address,8,mirrored);
    check("MMIO writes and kernel calls share one mask while MMIO reads stay CSR",ok&&control->imr()==0x6200&&mirrored==GsControl::initial_csr&&control->writes()==2);
    c.write(GsControl::csr_address,8,0x200);ok=control->imr()==0x7f00&&control->imr_gets()==1&&control->imr_puts()==1&&control->soft_resets()==1;
    check("CSR reset restores hardware mask without erasing ABI observations",ok&&service(112)&&c.GPR.r[2].UD[0]==0x7f00);
    auto reject=[&](u32 id,bool root,GsControl::Profile profile,bool bank=true){
        if(!fresh(root,profile))return false;
        if(!bank)c.attach_gs_control({});
        c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=0x200;c.code=12;auto saved=state(c);
        if(s.kernel()->call(c,entry,false)||state(c)!=saved)return false;
        return !service(id,0x200)&&c.stop==Stop::Exception&&c.exception_count==1&&c.cp0.cause==0x20&&c.cp0.epc==entry&&!control->imr_gets()&&!control->imr_puts()&&!control->writes();
    };
    ok=true;for(u32 id:{112u,113u,u32(-112),u32(-113)})ok &= reject(id,true,GsControl::Profile::Registers);
    check("Earlier register-only selection retains native syscall stops transactionally",ok);
    ok=true;for(u32 id:{112u,113u,u32(-112),u32(-113)})ok &= reject(id,false,GsControl::Profile::KernelImr);
    check("All IMR calls require an established process root",ok);
    ok=true;for(u32 id:{112u,113u,u32(-112),u32(-113)})ok &= reject(id,true,GsControl::Profile::KernelImr,false);
    check("All IMR calls require the explicitly attached device",ok);
    ok=true;for(u32 id:{0x170u,0x171u,0xffff0070u,0xffff0071u,0xffffff70u,0xffffff71u})ok &= reject(id,true,GsControl::Profile::KernelImr);
    check("Nearby or truncated service IDs cannot alias the selected ABI",ok);
    GsControl plain;u64 result=0x123456789abcdef0ULL;
    check("Register-only direct API rejects with result and bank untouched",!plain.get_imr(result)&&!plain.put_imr(0,result)&&result==0x123456789abcdef0ULL&&plain.imr()==0x7f00&&!plain.writes());
    fresh();program(c,entry,{0x10000001,12,13});c.GPR.r[3].UD[0]=113;c.GPR.r[4].UD[0]=0;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(5);
    check("Delay-slot request retains native BD/EPC before mask effects",c.stop==Stop::Exception&&c.cp0.cause==0x80000020u&&c.cp0.epc==entry&&!control->writes()&&!control->imr_puts());
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){fresh();c.cp0.status=status;ok &= !service(113)&&!control->writes()&&!control->imr_puts();}
    check("EXL/ERL retain normal CPU exception handling",ok);
    fresh();c.exception_mode=ExceptionMode::Vector;service(113);ok=c.exception_count==1&&c.exception.dispatched&&!control->writes()&&!control->imr_puts();
    check("Vector exception mode does not enter the HLE IMR ABI",ok);
    fresh(true,GsControl::Profile::KernelImr,false);ok=!service(113)&&!c.bootstrap()&&!control->writes();
    check("Raw ELF execution retains its native syscall exception",ok&&c.cp0.cause==0x20);
    fresh();program(c,handler,{0x24021234,0x03e00008,0});c.GPR.r[5].UD[0]=handler;service(116,113);service(113);c.run(4);
    check("Guest syscall override takes precedence over native IMR handling",c.GPR.r[2].UD[0]==0x1234&&!control->imr_puts()&&!control->writes()&&s.kernel()->returns()==1);
    ok=true;
    for(u32 id:{112u,113u,u32(-112),u32(-113)}){
        fresh();const auto before_count=c.instructions;
        program(c,entry,{0x0c000000u|(handler>>2),0x24041200,13});
        // Exact four-instruction wrappers verified from pinned libkernel.a.
        program(c,handler,{0x24030000u|u16(id),12,0x03e00008,0});
        c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(20);
        const bool put=id==113||id==u32(-113);
        ok &= c.stop==Stop::Break&&!c.exception_count&&c.instructions==before_count+7&&c.GPR.r[31].UD[0]==entry+8&&c.GPR.r[2].UD[0]==0x7f00&&control->imr()==(put?0x7200u:0x7f00u)&&control->imr_gets()==(put?0u:1u)&&control->imr_puts()==(put?1u:0u);
    }
    check("All four SDK wrapper encodings execute JAL, syscall, JR and both slots",ok);
    // Normal syscall capsule can use the selected ABI and carry its result back.
    fresh();program(c,handler,{0x24041200,0x24030071,12,0x03e00008,0});c.GPR.r[5].UD[0]=handler;service(116,8);service(8);c.run(6);
    check("Nested ordinary syscall capsule exchanges shared mask and restores caller",control->imr()==0x7200&&control->imr_puts()==1&&c.GPR.r[2].UD[0]==0x7f00&&!s.kernel()->depth()&&s.kernel()->returns()==1);
    // Synthetic INTC delivery enters real guest instructions; the ABI itself
    // neither requests an interrupt nor alters the callback's return state.
    for(u32 id:{112u,113u,u32(-112),u32(-113)}){
        fresh();program(c,handler,{0x24030000u|u16(id),0x24041200,12,0x3c080030,0xad020000,0x00001025,0x03e00008,0});
        c.GPR.r[5].UD[0]=handler;c.GPR.r[6].UD[0]=0xffffffff;service(16,11);service(20,11);
        program(c,entry+0x80,{13});c.pc=entry+0x80;c.next_pc=c.pc+4;c.stop=Stop::Running;c.cp0.status=0x10401;c.request_intc(11);c.run(20);
        u64 observed=0;c.read(0x300000,4,observed);
        const bool irq=s32(id)<0;
        ok=irq?(c.stop==Stop::Break&&!c.exception_count&&observed==0x7f00&&s.kernel()->list_returns()==1&&!s.kernel()->interrupt_active()):(c.stop==Stop::Exception&&c.cp0.epc==handler+8&&s.kernel()->interrupt_active());
        ok &= control->imr_gets()==(id==u32(-112)?1u:0u)&&control->imr_puts()==(id==u32(-113)?1u:0u)&&control->imr()==(id==u32(-113)?0x7200u:0x7f00u);
        check(irq?"Interrupt variant executes and callback returns naturally":"Ordinary variant rejects inside an interrupt callback before effects",ok);
    }
    fresh();const auto pixels=s.gs()->pixels(),depth=s.gs()->depth(),texture=s.gs()->texture();c.write(0x300000,8,0x123456789abcdef0ULL);
    service(113,0);service(112);u64 ram=0;c.read(0x300000,8,ram);
    check("Mask calls do not draw, touch RAM, reset DMA or request GS IRQs",s.gs()->pixels()==pixels&&s.gs()->depth()==depth&&s.gs()->texture()==texture&&!s.gs()->qwords()&&!s.dma()->transfers()&&!c.intc_status()&&ram==0x123456789abcdef0ULL&&!control->soft_resets());
    auto old=control;auto before=state(c);ok=!s.load_file("",ExceptionMode::Stop,error,true)&&state(c)==before&&c.gs_control()==old;
    check("Rejected load preserves the selected bank and process state",ok);
    ok=s.load_file(argv[1],ExceptionMode::Stop,error,true)&&!c.gs_control()&&old->imr()==0x6000;
    check("Accepted reload detaches the bank without mutating held instance",ok);
    old->reset();check("Explicit reset retains ABI selection and clears bank/counters",old->kernel_imr_enabled()&&old->imr()==0x7f00&&!old->imr_gets()&&!old->imr_puts()&&!old->writes());
    auto execute=[&](u64 chunk,bool step,bool timed){
        fresh();if(timed)c.attach_timers(std::make_shared<EeTimers>());
        // Get, put(0), save old mask, iGet, put(saved mask), get, BREAK.
        program(c,entry,{0x24030070,12,0x00404825,0x24040000,0x24030071,12,0x00405025,0x2403ff90,12,0x01402025,0x2403ff8f,12,0x24030070,12,13});
        c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);
        return state(c);
    };
    ok=true;for(bool timed:{false,true}){auto expected=execute(100,false,timed);ok &= c.stop==Stop::Break&&!c.exception_count&&c.GPR.r[2].UD[0]==0x7f00&&c.GPR.r[9].UD[0]==0x7f00&&c.GPR.r[10].UD[0]==0x7f00&&control->imr_gets()==3&&control->imr_puts()==2;for(u64 chunk:{1u,2u,3u,7u})ok &= execute(chunk,false,timed)==expected;ok &= execute(1,true,timed)==expected;}
    check("Step, timed/fast execution and split budgets agree on guest results",ok);
    std::printf("GS IMR SYSCALLS %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

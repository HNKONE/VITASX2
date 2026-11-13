// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x200,buffer=0x300000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
std::vector<u64> bank(const GsControl& g){
    const auto& s=g.crt();std::vector<u64> v{g.imr(),g.writes(),g.soft_resets(),g.imr_gets(),g.imr_puts(),g.crt_sets(),g.crt_writes(),s.configured,s.interlace,s.mode,s.field,s.component};
    v.insert(v.end(),s.registers.begin(),s.registers.end());return v;
}
std::vector<u64> registers(const Cpu& c){
    std::vector<u64> r;for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto g:{c.HI,c.LO}){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}for(u32 f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.cp0_config()})r.push_back(v);
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=registers(c);if(const auto g=c.gs_control()){auto b=bank(*g);r.insert(r.end(),b.begin(),b.end());}
    const auto k=c.bootstrap();for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.stop),c.instructions,c.exception_count,u64(c.delay_slot),k?k->handled_calls():0,k?u64(k->last_service()):0,k?u64(k->last_pc()):0,c.timers()?c.timers()->cycles():0})r.push_back(x);return r;
}
std::array<u64,6> reference(unsigned i,unsigned mode,unsigned f,bool component){
    // Independent field packing from the published TV timing parameters.
    const u64 smode1=4|(u64(32)<<3)|(u64(1)<<10)|(u64(mode)<<13)|(u64(4)<<21)|(u64(component)<<25)|(u64(1)<<30)|(u64(1)<<32)|(u64(1)<<33)|(u64(1)<<34);
    const bool ntsc=mode==2;
    const u64 h1=(u64(254)<<43)|(u64(ntsc?1462:1474)<<32)|(u64(ntsc?124:127)<<22)|(u64(ntsc?222:262)<<11)|(ntsc?64:48);
    const u64 h2=(u64(ntsc?1652:1680)<<11)|(ntsc?1240:1212);
    const u64 v=(u64(ntsc?6:5)<<53)|(u64(ntsc?480:576)<<42)|(u64(ntsc?6:5)<<32)|(u64(ntsc?26:33)<<20)|(u64(ntsc?6:5)<<10)|(i?1:ntsc?2:4);
    return {smode1,i|(u64(f)<<1),8,h1,h2,v};
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession s(c);std::string error;std::shared_ptr<GsControl> control;unsigned passed=0,total=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s GS CRT %02u %s\n",ok?"PASS":"FAIL",total,label);};
    auto service=[&](u32 id,u64 a0=0,u64 a1=0,u64 a2=0){program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a0;c.GPR.r[5].UD[0]=a1;c.GPR.r[6].UD[0]=a2;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true,GsControl::Profile profile=GsControl::Profile::KernelCrt,bool bootstrap=true){
        if(!s.load_file(argv[1],ExceptionMode::Stop,error,bootstrap))return false;
        control=std::make_shared<GsControl>(profile);c.attach_gs_control(control);if(!root||!bootstrap)return true;
        u32 args=0;for(const auto& r:s.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;return args&&service(60,0x200000,0xffffffff,0x20000);
    };
    if(!fresh())return 2;
    check("Explicit CRT selection inherits IMR ABI and starts unconfigured",control->kernel_crt_enabled()&&control->kernel_imr_enabled()&&!control->crt().configured&&!control->crt_sets()&&!control->crt_writes()&&control->crt().registers==std::array<u64,6>{});
    bool ok=true;
    for(unsigned i=0;i<2;++i)for(unsigned mode:{2u,3u})for(unsigned f=0;f<2;++f)for(unsigned component=0;component<2;++component){
        c.write(buffer,4,component?8:0);ok &= service(74,buffer)&&service(2,i,mode,f);
        const auto& crt=control->crt();ok &= crt.configured&&crt.interlace==i&&crt.mode==mode&&crt.field==f&&crt.component==component&&crt.registers==reference(i,mode,f,component)&&!c.exception_count;
    }
    check("All 16 TV/interlace/FIELD-FRAME/color combinations match independent fields",ok&&control->crt_sets()==16&&!control->crt_writes());
    fresh();ok=true;
    for(unsigned bit=0;bit<32;++bit){c.write(buffer,4,u32(1)<<bit);ok &= service(74,buffer)&&service(2,1,2,0)&&control->crt().component==(bit==3)&&control->crt().registers==reference(1,2,0,bit==3);}
    check("Only OSD videoOutput bit affects GCONT and it is sampled on each call",ok);
    fresh();for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x1234000000000000ULL+n;c.GPR.r[n].UD[1]=0x8877665500000000ULL+n;}for(unsigned n=0;n<32;++n)c.fpr[n]=0x3f800000+n;
    c.HI.UD[0]=11;c.HI.UD[1]=12;c.LO.UD[0]=13;c.LO.UD[1]=14;c.fpu_acc=0x41200000;c.fcr31=0x800000;c.sa=27;
    c.GPR.r[3].UD[0]=2;c.GPR.r[4].UD[0]=1;c.GPR.r[5].UD[0]=2;c.GPR.r[6].UD[0]=0;auto expected=registers(c);
    check("Void ABI preserves all 128-bit GPR/FPU/control data including V0",service(2,1,2,0)&&registers(c)==expected&&control->crt_sets()==1);
    fresh();check("ABI selects lower32-bit arguments while preserving full register data",service(2,0xdeadbeef00000001ULL,0x1234567800000002ULL,0xfedcba9800000000ULL)&&control->crt().registers==reference(1,2,0,true));
    fresh();control->set_crt(1,2,0,true);const auto saved=bank(*control);ok=true;
    for(u32 v=0;v<65536;++v){if(v>1)ok &= !control->set_crt(v,2,0,false)&&!control->set_crt(1,2,v,false);if(v!=2&&v!=3)ok &= !control->set_crt(1,v,0,false);}
    check("Entire 16-bit argument space rejects unselected tuples before effects",ok&&bank(*control)==saved);
    auto reject=[&](u32 id,u32 a,u32 b,u32 d,bool root=true,GsControl::Profile profile=GsControl::Profile::KernelCrt,bool attach=true){
        if(!fresh(root,profile))return false;
        if(!attach)c.attach_gs_control({});
        c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a;c.GPR.r[5].UD[0]=b;c.GPR.r[6].UD[0]=d;c.code=12;const auto before=state(c);if(s.kernel()->call(c,entry,false)||state(c)!=before)return false;
        return !service(id,a,b,d)&&c.stop==Stop::Exception&&c.cp0.cause==0x20&&c.cp0.epc==entry&&c.exception_count==1&&!control->crt_sets();
    };
    ok=true;for(u32 v:{2u,0x10001u,0x80000000u,0xffffffffu})ok &= reject(2,v,2,0)&&reject(2,1,2,v);for(u32 v:{0u,1u,4u,0x1au,0x50u,0x72u,0x10002u,0xffffffffu})ok &= reject(2,1,v,0);
    check("Invalid flags, alias values and other display modes retain native traps",ok);
    check("CRT operation requires a process root and an attached selected bank",reject(2,1,2,0,false)&&reject(2,1,2,0,true,GsControl::Profile::KernelCrt,false));
    check("Registers and KernelImr profiles retain their earlier SetGsCrt stop",reject(2,1,2,0,true,GsControl::Profile::Registers)&&reject(2,1,2,0,true,GsControl::Profile::KernelImr));
    check("Negative and truncated service IDs cannot alias SetGsCrt",reject(u32(-2),1,2,0)&&reject(0x10002,1,2,0)&&reject(0xffff0002,1,2,0));
    fresh();program(c,entry,{0x10000001,12,13});c.GPR.r[3].UD[0]=2;c.GPR.r[4].UD[0]=1;c.GPR.r[5].UD[0]=2;c.GPR.r[6].UD[0]=0;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(5);
    check("Delay-slot syscall preserves native BD/EPC with no timing changes",c.stop==Stop::Exception&&c.cp0.cause==0x80000020u&&c.cp0.epc==entry&&!control->crt_sets());
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){fresh();c.cp0.status=status;ok &= !service(2,1,2,0)&&!control->crt_sets();}fresh();c.exception_mode=ExceptionMode::Vector;service(2,1,2,0);ok &= c.exception_count==1&&c.exception.dispatched&&!control->crt_sets();
    check("EXL/ERL and vector mode retain normal CPU exception handling",ok);
    fresh(true,GsControl::Profile::KernelCrt,false);ok=!service(2,1,2,0)&&!c.bootstrap()&&!control->crt_sets();check("Raw ELF loading does not acquire native CRT HLE",ok&&c.cp0.cause==0x20);
    fresh();program(c,handler,{0x24021234,0x03e00008,0});service(116,2,handler);service(2,1,2,0);c.run(4);
    check("Guest syscall override takes precedence over native CRT validation",c.GPR.r[2].UD[0]==0x1234&&!control->crt_sets()&&s.kernel()->returns()==1);
    fresh();program(c,handler,{0x24030002,0x24040001,0x24050002,0x24060000,12,0x03e00008,0});service(116,8,handler);c.GPR.r[2].UD[0]=0x12345678;service(8);c.run(8);
    check("Nested ordinary syscall capsule can configure CRT and preserve void result",control->crt_sets()==1&&control->crt().configured&&c.GPR.r[2].UD[0]==0x12345678&&!s.kernel()->depth()&&s.kernel()->returns()==1);
    fresh();program(c,handler,{0x24030002,0x24040001,0x24050002,0x24060000,12,0x03e00008,0});c.GPR.r[7].UD[0]=0;service(16,11,handler,0xffffffff);service(20,11);program(c,entry+0x80,{13});c.pc=entry+0x80;c.next_pc=c.pc+4;c.stop=Stop::Running;c.cp0.status=0x10401;c.request_intc(11);c.run(12);
    check("IRQ callback rejects SetGsCrt before any register programming",c.stop==Stop::Exception&&c.cp0.epc==handler+16&&s.kernel()->interrupt_active()&&!control->crt_sets());
    fresh();const auto before_count=c.instructions;program(c,entry,{0x0c000000u|(handler>>2),0,13});program(c,handler,{0x24030002,12,0x03e00008,0});c.GPR.r[4].UD[0]=1;c.GPR.r[5].UD[0]=2;c.GPR.r[6].UD[0]=0;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(20);
    check("Pinned SDK wrapper encoding returns through original JR and delay slots",c.stop==Stop::Break&&!c.exception_count&&c.instructions==before_count+7&&c.GPR.r[31].UD[0]==entry+8&&control->crt_sets()==1);
    fresh();service(113,0);const auto mask=control->imr();auto g=s.gs();g->push((u64(1)<<60)|0x8002,0xe);g->push(0x80abcdef,1);const auto pixels=g->pixels(),depth=g->depth(),texture=g->texture();const auto regs=g->registers();const auto qwords=g->qwords();c.write(buffer,8,0x123456789abcdef0ULL);s.dma()->write(GifDma::madr_address,4,buffer,c);s.dma()->write(GifDma::qwc_address,4,7,c);
    ok=service(2,1,2,0);u64 ram=0;c.read(buffer,8,ram);
    check("CRT programming preserves IMR, partial GIF, all targets, RAM, DMA and IRQ state",ok&&control->imr()==mask&&g->packet_open()&&g->remaining()==1&&g->qwords()==qwords&&g->registers()==regs&&g->pixels()==pixels&&g->depth()==depth&&g->texture()==texture&&ram==0x123456789abcdef0ULL&&s.dma()->madr()==buffer&&s.dma()->qwc()==7&&!s.dma()->transfers()&&!c.intc_status());
    ok=true;
    for(unsigned n=0;n<6;++n)for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned width:{4u,8u}){u32 a=(0x12000010+n*16)|alias;u64 v=0;ok &= c.mapped(a,width)&&c.writable_mapped(a,width)&&c.read(a,width,v)&&v==GsControl::initial_csr;}
    check("Six timing registers expose selected scalar aliases and CSR read mirrors",ok);
    ok=true;for(unsigned n=0;n<6;++n){u32 a=0x12000010+n*16;ok &= c.write(a,8,0xfedcba9876543210ULL)&&c.write(a,4,0x12345678)&&control->crt().registers[n]==0xfedcba9812345678ULL;}
    check("64-bit MMIO retains all data; 32-bit writes preserve upper lanes and invalidate mode",ok&&!control->crt().configured&&control->crt_writes()==12&&g->packet_open()&&g->qwords()==qwords);
    ok=true;const auto held=bank(*control);
    for(unsigned n=0;n<6;++n)for(unsigned width:{0u,1u,2u,3u,16u}){u64 v=9;u32 a=0x12000010+n*16;ok &= !c.mapped(a,width)&&!c.writable_mapped(a,width)&&!c.read(a,width,v)&&v==9&&!c.write(a,width,0x200);}
    for(u32 a:{0x12000000u,0x12000014u,0x12000018u,0x12000070u,0x12000080u,0x120000a0u,0x32000010u,0xd2000010u}){u64 v=9;ok &= !c.read(a,8,v)&&v==9&&!c.write(a,8,0x200);}
    check("Unsupported lanes, widths, display registers and aliases reject atomically",ok&&bank(*control)==held);
    ok=true;for(u32 op:{0xb9090000u,0xa9090000u,0xb5090000u,0xb1090000u,0x7d090000u,0x790a0000u}){fresh();program(c,entry,{op,13});c.GPR.r[8].UD[0]=0x12000010;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(5);ok &= c.stop==Stop::AddressError&&!control->crt_writes()&&!control->crt_sets();}
    check("Merge and quadword timing operations cannot issue partial register writes",ok);
    fresh();service(2,1,2,0);const auto sets=control->crt_sets();c.write(GsControl::csr_address,8,0x200);
    check("CSR reset clears programmed timings but retains cumulative CRT observations",!control->crt().configured&&control->crt().registers==std::array<u64,6>{}&&control->crt_sets()==sets&&control->imr()==0x7f00);
    service(2,1,3,1);auto old=control;auto saved_cpu=state(c);ok=!s.load_file("",ExceptionMode::Stop,error,true)&&state(c)==saved_cpu&&c.gs_control()==old;
    check("Rejected reload retains CRT while accepted reload detaches its bank",ok&&s.load_file(argv[1],ExceptionMode::Stop,error,true)&&!c.gs_control()&&old->crt().mode==3);
    old->reset();check("Explicit reset retains selected profile and clears timings/counters",old->kernel_crt_enabled()&&!old->crt().configured&&!old->crt_sets()&&!old->crt_writes()&&old->crt().registers==std::array<u64,6>{});
    auto execute=[&](u64 chunk,bool step,bool timed){fresh();if(timed)c.attach_timers(std::make_shared<EeTimers>());program(c,entry,{0x24030002,0x24040001,0x24050002,0x24060000,12,0x24050003,0x24060001,12,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);return state(c);};
    ok=true;for(bool timed:{false,true}){auto expected_run=execute(100,false,timed);ok &= c.stop==Stop::Break&&!c.exception_count&&control->crt_sets()==2&&control->crt().registers==reference(1,3,1,true);for(u64 chunk:{1u,2u,3u,7u})ok &= execute(chunk,false,timed)==expected_run;ok &= execute(1,true,timed)==expected_run;}
    check("Step, timed/fast execution and split budgets produce identical modes and CPU state",ok);
    std::printf("GS CRT SYSCALL %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_timers.hpp"
#include "vitasx2/gif.hpp"
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 base=0x100000,data=0x200000;
u32 cache(unsigned mode,unsigned rs=8,int offset=0){return 0xbc000000u|(rs<<21)|(mode<<16)|u16(offset);}
void program(Cpu& c,const std::vector<u32>& words){c.reset(base);u32 at=base;for(u32 w:words){c.write(at,4,w);at+=4;}}
std::vector<u64> registers(const Cpu& c){
    std::vector<u64> r;for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto g:{c.HI,c.LO}){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.cp0_config()})r.push_back(v);
    return r;
}
void seed(Cpu& c){
    for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x8765000000000000ULL+n;c.GPR.r[n].UD[1]=0xfedc000000000000ULL+n;}
    c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;
    for(unsigned n=0;n<32;++n)c.fpr[n]=0x3f800000+n;
    c.sa=37;c.fcr31=0x800001;c.fpu_acc=0x41200000;c.cp0.cause=0x1200;c.cp0.epc=0x76543210;c.cp0.bad_vaddr=0xabcdef01;
}
std::vector<u64> state(const Cpu& c){
    auto r=registers(c);for(u64 v:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),c.instructions,c.exception_count,u64(c.stop),u64(c.fault_pc),u64(c.fault_address),c.timers()?c.timers()->cycles():0})r.push_back(v);return r;
}
}
int main(){
    Cpu c;if(!c.ready())return 2;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s CACHE HIT %02u %s\n",ok?"PASS":"FAIL",total,name);};
    for(unsigned mode:{0x18u,0x1au,0x1cu}){
        bool ok=true;
        // Every base register, signed offset boundaries and both 128-bit lanes.
        for(unsigned rs=0;rs<32;++rs)for(int off:{-32768,-65,-1,0,63,32767}){
            program(c,{cache(mode,rs,off),13});seed(c);const auto before=registers(c);
            ok &= c.step()&&c.pc==base+4&&c.next_pc==base+8&&!c.delay_slot&&c.instructions==1&&registers(c)==before&&!c.exception_count;
        }
        check(mode==0x18?"DHWBIN preserves CPU data across all base registers/offset boundaries":mode==0x1a?"DHIN preserves CPU data across all base registers/offset boundaries":"DHWOIN preserves CPU data across all base registers/offset boundaries",ok);
    }
    bool ok=true;
    for(unsigned mode=0;mode<32;++mode)if(mode!=0x18&&mode!=0x1a&&mode!=0x1c){
        program(c,{cache(mode),13});seed(c);const auto before=registers(c);c.run(2);
        ok &= c.stop==Stop::Unsupported&&c.fault_pc==base&&c.code==cache(mode)&&c.instructions==1&&!c.exception_count&&registers(c)==before;
    }
    check("All 29 unselected modes stop visibly, including cache tag/data/index operations",ok);
    ok=true;
    for(unsigned mode:{0x18u,0x1au,0x1cu})for(u32 alias:{0u,0x80000000u,0xa0000000u}){
        program(c,{cache(mode),13});c.GPR.r[8].UD[0]=data|alias;
        for(unsigned n=0;n<128;++n)c.write(data+n,1,u8(n*37));
        c.run(2);
        ok &= c.stop==Stop::Break&&!c.exception_count;
        for(unsigned n=0;n<128;++n){u64 v=0;ok &= c.read((data+n)|alias,1,v)&&v==u8(n*37);}
    }
    check("Coherent RAM bytes survive all three hit operations and RAM aliases",ok);
    ok=true;
    for(unsigned mode:{0x18u,0x1au,0x1cu})for(u32 address:{Cpu::scratch_base+3,Cpu::rom_base,0x30000000u,0xffffffffu}){
        program(c,{cache(mode,8,-1),13});c.GPR.r[8].UD[0]=address;c.write(Cpu::scratch_base,8,0x1234567887654321ULL);c.run(2);
        u64 value=0;ok &= c.stop==Stop::Break&&!c.exception_count&&!c.fault_address&&c.read(Cpu::scratch_base,8,value)&&value==0x1234567887654321ULL;
    }
    check("Cache maintenance is not a load/store or a fabricated memory mapping",ok);
    auto b=std::make_shared<SifRegisters>();auto d=std::make_shared<GifDma>();auto g=std::make_shared<GifGs>();
    c.attach_sif(b);c.attach_gif_dma(d);c.attach_gif(g);ok=true;
    for(unsigned mode:{0x18u,0x1au,0x1cu})for(u32 address:{SifRegisters::ee_base+0x40,GifDma::chcr_address,GifDma::stat_address,Cpu::intc_mask_address,EeTimers::base}){
        program(c,{cache(mode),13});auto t=std::make_shared<EeTimers>();c.attach_timers(t);c.GPR.r[8].UD[0]=address;
        c.write(SifRegisters::ee_base+0x40,4,0x40000);c.request_intc(3);c.write(Cpu::intc_mask_address,4,8);
        const auto control=b->control();const auto pending=b->iop_request_pending();
        c.run(2);
        ok &= c.stop==Stop::Break&&!c.exception_count&&b->control()==control&&b->iop_request_pending()==pending&&c.intc_status()==8&&c.intc_mask()==8&&!d->transfers()&&!d->status()&&!g->qwords()&&!t->reads()&&!t->writes()&&t->cycles()==2;
    }
    check("MMIO operands cause no bus reads, writes, notifications or DMA start",ok);
    c.attach_sif({});c.attach_gif_dma({});c.attach_gif({});
    ok=true;
    for(unsigned mode:{0x18u,0x1au,0x1cu})for(u32 branch:{0x10000002u,0x14000002u}){
        program(c,{branch,cache(mode),0x24020007,13});c.run(10);
        ok &= c.stop==Stop::Break&&c.GPR.r[2].UD[0]==(branch==0x10000002u?0u:7u)&&c.instructions==(branch==0x10000002u?3u:4u)&&!c.delay_slot&&!c.exception_count;
    }
    check("Taken and untaken branches execute cache maintenance in their delay slot",ok);
    program(c,{0x54000001,cache(0x10),13});c.run(10);
    check("Untaken likely branch annuls even an unsupported CACHE slot",c.stop==Stop::Break&&c.instructions==2&&!c.exception_count);
    program(c,{0x10000001,cache(0x10),13});c.run(10);
    check("Executed unselected delay-slot mode retains precise unsupported location",c.stop==Stop::Unsupported&&c.fault_pc==base+4&&c.instructions==2&&!c.exception_count);
    ok=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u}){
        // Guest SW replaces an instruction, then maintenance/SYNC/branch slot
        // run before the same instruction is fetched from coherent memory.
        program(c,{0xad090020,cache(0x18,8,32),0xf,0x10000004,cache(0x1c,8,32),0,0,0,0x24020055,13});
        c.GPR.r[8].UD[0]=base|alias;c.GPR.r[9].UD[0]=0x24021234;c.run(20);
        ok &= c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1234&&c.instructions==7&&!c.exception_count;
    }
    check("Guest-modified code is fetched after SW, DHWBIN, SYNC and a DHWOIN delay slot",ok);
    c.attach_gif(g);c.attach_gif_dma(d);ok=true;
    for(unsigned mode:{0x18u,0x1au,0x1cu}){
        g->reset();d->reset();program(c,{0xad000010,cache(mode),0xad6c0000,13});
        c.write(data,8,(u64(1)<<60)|0x8001);c.write(data+8,8,0xe);c.write(data+16,8,6);c.write(data+24,8,0);
        c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,2);c.write(GifDma::ctrl_address,4,1);
        c.GPR.r[8].UD[0]=data;c.GPR.r[11].UD[0]=GifDma::chcr_address;c.GPR.r[12].UD[0]=0x101;c.run(10);
        ok &= c.stop==Stop::Break&&!c.exception_count&&d->transfers()==1&&d->qwords()==2&&g->writes()==1&&g->registers()[0]==0&&!g->pixel_writes();
    }
    check("GIF DMA consumes guest-stored packet bytes after each coherent cache operation",ok);
    c.attach_gif({});c.attach_gif_dma({});
    auto run=[&](u64 chunk,bool step,bool clock){
        program(c,{0x24080007,cache(0x18),0x10000002,cache(0x1a),0x24080009,cache(0x1c),13});
        if(clock)c.attach_timers(std::make_shared<EeTimers>());
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);
        return state(c);
    };
    ok=true;for(bool clock:{false,true}){const auto expected=run(100,false,clock);ok &= c.stop==Stop::Break&&c.instructions==6&&c.GPR.r[8].UD[0]==7;
        for(u64 chunk:{1u,2u,3u,7u})ok &= run(chunk,false,clock)==expected;
        ok &= run(1,true,clock)==expected;
    }
    check("Step, fast run, timed run and split budgets produce identical CPU state",ok);
    std::printf("CACHE HIT %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000;
constexpr std::array<u32,5> slots={DmacRegisters::gif_unused_address,DmacRegisters::pcr_address,DmacRegisters::sqwc_address,DmacRegisters::rbsr_address,DmacRegisters::rbor_address};
void program(Cpu& c,const std::vector<u32>& p){u32 a=entry;for(u32 x:p){c.write(a,4,x);a+=4;}c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;}
std::vector<u64> state(const Cpu& c){
    const auto d=c.gif_dma();const auto r=d->dmac();const auto s=c.sif0_dma();
    std::vector<u64> out={r->control(),r->status(),r->pending(),r->initialization_writes(),d->chcr(),d->madr(),d->qwc(),d->tadr(),d->asr0(),d->asr1(),d->transfers(),d->qwords(),d->chains(),d->tags(),c.instructions,c.exception_count,c.pc,c.next_pc,u64(c.stop),c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.gif()->checksum()};
    if(s)for(u64 x:{u64(s->chcr()),u64(s->madr()),u64(s->qwc()),s->reads(),s->writes(),s->starts(),s->stops(),s->packets(),s->tags(),s->qwords()})out.push_back(x);
    for(const auto& g:c.GPR.r){out.push_back(g.UD[0]);out.push_back(g.UD[1]);}return out;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession session(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s DMAC RESET %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto fresh=[&](bool bootstrap=true){return session.load_file(argv[1],ExceptionMode::Stop,error,bootstrap);};
    bool ok=fresh(false);u64 v=0;
    for(u32 a:slots)ok &= !c.mapped(a,4)&&!c.writable_mapped(a,4)&&!c.read(a,4,v)&&!c.write(a,4,0);
    check("Legacy raw GIF attachment retains unmapped reset slots",ok);
    ok=fresh();for(u32 a:slots){v=1;ok &= c.mapped(a,4)&&c.writable_mapped(a,4)&&c.read(a,4,v)&&v==0;}
    check("Selected shared controller exposes five exact zero reset slots",ok&&!session.dma()->dmac()->initialization_writes());
    ok=true;for(u32 a:slots)for(u32 alias:{0u,0x80000000u,0xa0000000u}){v=1;ok &= c.write(a+alias,4,0)&&c.read(a+alias,4,v)&&v==0;}
    check("Word stores and reads agree through physical and both KSEG aliases",ok&&session.dma()->dmac()->initialization_writes()==15);
    const auto before=state(c);ok=true;
    for(u32 a:slots)for(u32 value:{1u,0x100u,0xffffffffu})ok &= !c.write(a,4,value)&&state(c)==before;
    check("Nonzero unsupported configuration rejects without any effects",ok);
    ok=true;for(u32 a:slots)for(unsigned bytes:{0u,1u,2u,8u,16u})ok &= !c.mapped(a,bytes)&&!c.writable_mapped(a,bytes)&&!c.write(a,bytes,0)&&!c.read(a,bytes,v)&&state(c)==before;
    check("Subword, wide and empty accesses cannot alias reset commands",ok);
    ok=true;for(u32 a:slots)for(unsigned offset:{1u,2u,4u,8u})ok &= !c.mapped(a+offset,4)&&!c.writable_mapped(a+offset,4)&&!c.write(a+offset,4,0)&&!c.read(a+offset,4,v)&&state(c)==before;
    check("Unaligned and neighboring register holes remain unmapped",ok);
    ok=true;for(u32 a:slots){ok &= c.write(a+0x20000000,4,0x12345678)&&c.read(a+0x20000000,4,v)&&v==0x12345678&&state(c)==before;}
    check("SDK RAM views stay RAM rather than triggering MMIO",ok);
    fresh();auto d=session.dma()->dmac();d->write_control(1);d->write_status(0x240000);d->complete_gif();d->complete_sif0();
    ok=true;for(u32 a:slots)ok &= c.write(a,4,0);
    check("Reset-slot stores cannot clear flags, masks or device ownership",ok&&d->control()==1&&d->status()==0x240024&&d->pending()==0x24&&c.sif0_dma()->dmac()==d&&d->initialization_writes()==5);
    ok=c.write(GifDma::stat_address,4,0xff1f)&&d->status()==0x240020&&d->pending()==0x20;
    check("SDK bulk acknowledgement clears GIF while retaining SIF0 and masks",ok);
    ok=c.write(GifDma::stat_address,4,0xffff)&&d->status()==0x240000&&!d->pending();
    check("Full lower-half acknowledgement clears generated flags only",ok);
    ok=true;for(unsigned bit=0;bit<16;++bit)ok &= c.write(GifDma::stat_address,4,1u<<bit)&&d->status()==0x240000&&!d->pending();
    check("Inactive or reserved low acknowledgements cannot manufacture flags",ok);
    const auto masks=state(c);ok=true;for(unsigned bit=16;bit<32;++bit)if(bit!=18&&bit!=21)ok &= !c.write(GifDma::stat_address,4,(1u<<bit)|0xffff)&&state(c)==masks;
    check("Unsupported high mask commands reject the entire mixed command",ok);
    d->complete_gif();d->complete_sif0();
    ok=c.write(GifDma::stat_address,4,0x240004)&&d->status()==0x20&&!d->pending();
    ok &= c.write(GifDma::stat_address,4,0x200000)&&d->status()==0x200020&&d->pending()==0x20;
    check("Supported high masks still toggle independently from W1C flags",ok);
    fresh(false);d=session.dma()->dmac();d->complete_gif();
    check("Legacy GIF-only D_STAT remains strict and sticky",!c.write(GifDma::stat_address,4,0xffff)&&!c.write(GifDma::stat_address,4,0x40000)&&d->status()==4&&c.write(GifDma::stat_address,4,4)&&!d->status());
    fresh();d=session.dma()->dmac();d->write_control(1);d->write_status(0x200000);d->complete_sif0();d->complete_gif();
    // Original program executes the SDK's selected reset sequence without any
    // host register/PC edits during execution, including a read/AND/write STAT.
    std::vector<u32> p={0x3c081000,0x3508a080,0xad000000,0xad00ff80,0xad00ffb0,0xad00ff90,0xad00ffd0,0xad00ffc0,0x3409ff1f,0xad093f90,0x8d093f90,0x3c0aff1f,0x012a4824,0xad093f90,0xad003f80,0xad003fa0,0xad003fb0,0xad003fd0,0xad003fc0,0x8d093f80,0x35290001,0xad093f80,13};
    program(c,p);c.run(100);
    check("Decoded reset sequence completes with DMAE and SIF0 mask retained",c.stop==Stop::Break&&c.instructions==p.size()&&!c.exception_count&&d->initialization_writes()==5&&d->control()==1&&d->status()==0x200020&&d->pending()==0x20&&!session.dma()->transfers()&&!session.gs()->qwords());
    fresh();program(c,{0x3c081000,0x3508e020,0x24090001,0xad090000,13});c.run(100);
    check("Unsupported guest store stops at original PC before reset effects",c.stop==Stop::AddressError&&c.fault_pc==entry+12&&c.fault_address==DmacRegisters::pcr_address&&!session.dma()->dmac()->initialization_writes());
    ok=true;for(unsigned op:{0x1au,0x1bu,0x22u,0x26u,0x2au,0x2cu,0x2du,0x2eu})for(u32 a:slots){fresh();program(c,{0x3c081000,0x35080000|(a&0xffff),(op<<26)|(8<<21)|(9<<16),13});c.GPR.r[9].UD[0]=0x12345678;c.run(100);ok &= c.stop==Stop::AddressError&&c.fault_pc==entry+8&&!session.dma()->dmac()->initialization_writes()&&c.GPR.r[9].UD[0]==0x12345678;}
    check("Merge loads/stores cannot use RAM read-modify-write on reset slots",ok);
    fresh();for(u32 a:slots)c.write(a,4,0);auto held=session.dma();const auto saved=state(c);
    check("Rejected reload preserves reset observation and controller ownership",!session.load_file("",ExceptionMode::Stop,error,true)&&session.dma()==held&&state(c)==saved&&held->dmac()->initialization_writes()==5);
    check("Successful reload owns fresh zero state and observation",fresh()&&session.dma()!=held&&!session.dma()->dmac()->initialization_writes()&&!session.dma()->control()&&!session.dma()->status()&&held->dmac()->initialization_writes()==5);
    for(u32 a:slots)c.write(a,4,0);
    session.dma()->dmac()->write_control(1);session.dma()->dmac()->complete_gif();session.dma()->reset();
    check("Explicit controller reset clears observations and shared state",!session.dma()->dmac()->initialization_writes()&&!session.dma()->control()&&!session.dma()->status());
    std::printf("DMAC RESET SELFTEST %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

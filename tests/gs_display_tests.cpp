// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,buffer=0x300000;
constexpr std::array<u32,6> addresses={0x12000000,0x12000070,0x12000080,0x12000090,0x120000a0,0x120000e0};
void program(Cpu& c,const std::vector<u32>& words){u32 at=entry;for(u32 w:words){c.write(at,4,w);at+=4;}c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;}
std::vector<u64> bank(const GsControl& g){
    std::vector<u64> v{g.imr(),g.writes(),g.soft_resets(),g.imr_gets(),g.imr_puts(),g.crt_sets(),g.crt_writes(),g.display_writes(),g.crt().configured,g.crt().interlace,g.crt().mode,g.crt().field,g.crt().component};
    for(auto a:{g.crt().registers,g.display().registers})v.insert(v.end(),a.begin(),a.end());
    return v;
}
std::vector<u64> cpu_state(const Cpu& c){
    auto v=bank(*c.gs_control());for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}
    for(u64 x:{u64(c.pc),u64(c.next_pc),c.instructions,c.exception_count,u64(c.stop),u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),c.timers()?c.timers()->cycles():0})v.push_back(x);
    return v;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession session(c);std::shared_ptr<GsControl> g;std::string error;unsigned passed=0,total=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s GS DISPLAY %02u %s\n",ok?"PASS":"FAIL",total,label);};
    auto fresh=[&](GsControl::Profile profile=GsControl::Profile::KernelDisplay){if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;g=std::make_shared<GsControl>(profile);c.attach_gs_control(g);return true;};
    if(!fresh())return 2;
    check("Explicit display selection inherits CRT/IMR and starts with an empty bank",g->display_enabled()&&g->kernel_crt_enabled()&&g->kernel_imr_enabled()&&!g->display_writes()&&g->display().registers==std::array<u64,6>{});
    bool ok=true;
    for(auto profile:{GsControl::Profile::Registers,GsControl::Profile::KernelImr,GsControl::Profile::KernelCrt}){
        fresh(profile);auto before=bank(*g);for(u32 a:addresses){u64 v=9;ok &= !c.mapped(a,8)&&!c.writable_mapped(a,8)&&!c.read(a,8,v)&&v==9&&!c.write(a,8,~u64(0));}ok &= !g->display_enabled()&&bank(*g)==before;
    }
    check("All earlier profiles retain their original display-address stops",ok);
    fresh();ok=true;
    for(unsigned n=0;n<6;++n)for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned width:{4u,8u}){
        const u32 a=addresses[n]|alias;const u64 value=0xfedcba9876543200ULL+n;
        u64 read=0;ok &= c.mapped(a,width)&&c.writable_mapped(a,width)&&c.write(a,width,value)&&c.read(a,width,read)&&read==GsControl::initial_csr;
        ok &= g->display().registers[n]==(width==8?value:(g->display().registers[n]&0xffffffff00000000ULL)|u32(value));
    }
    check("Both circuits and BGCOLOR support scalar KSEG aliases and CSR read mirrors",ok&&g->display_writes()==36&&!g->writes()&&!g->crt_writes());
    fresh();ok=true;
    for(unsigned n=0;n<6;++n){ok &= c.write(addresses[n],8,0xfedcba9876543210ULL)&&c.write(addresses[n],4,0x12345678)&&g->display().registers[n]==0xfedcba9812345678ULL;}
    check("32-bit writes preserve upper data and reserved bits remain raw observations",ok&&g->display_writes()==12);
    auto held=bank(*g);ok=true;
    for(u32 base:addresses)for(unsigned offset=0;offset<16;++offset)for(unsigned width=0;width<=16;++width){
        if(offset==0&&(width==4||width==8))continue;
        u64 v=11;const u32 a=base+offset;ok &= !c.mapped(a,width)&&!c.writable_mapped(a,width)&&!c.read(a,width,v)&&v==11&&!c.write(a,width,0x200);
    }
    for(u32 a:{0x120000b0u,0x120000c0u,0x120000d0u,0x120000f0u,0x12001040u,0x12001080u,0x32000000u,0xd2000000u}){u64 v=11;ok &= !c.read(a,8,v)&&v==11&&!c.write(a,8,~u64(0));}
    check("All other lanes/widths, gaps, external-write registers and aliases reject atomically",ok&&bank(*g)==held);
    fresh();program(c,{0xfd090000,0xdd0a0000,0xad0b0000,0x8d0c0000,13});c.GPR.r[8].UD[0]=0xb2000090;c.GPR.r[9].UD[0]=0xabcdef0123456789ULL;c.GPR.r[10].UD[1]=0x1234;c.GPR.r[11].UD[0]=0x87654321;c.run(20);
    check("EE SD/LD/SW/LW execute through the real device bus with lane semantics",c.stop==Stop::Break&&!c.exception_count&&g->display().registers[3]==0xabcdef0187654321ULL&&g->display_writes()==2&&c.GPR.r[10].UD[0]==GsControl::initial_csr&&c.GPR.r[10].UD[1]==0x1234&&c.GPR.r[12].UD[0]==GsControl::initial_csr);
    ok=true;
    for(u32 a:addresses)for(u32 op:{0xb9090000u,0xa9090000u,0xb5090000u,0xb1090000u,0x7d090000u,0x790a0000u}){
        fresh();program(c,{op,13});c.GPR.r[8].UD[0]=a;c.run(5);ok &= c.stop==Stop::AddressError&&!g->display_writes()&&g->display().registers==std::array<u64,6>{};
    }
    check("Merge stores and quadword access cannot partially commit display state",ok);
    fresh();g->set_crt(1,2,0,true);u64 old=0;g->put_imr(0,old);const auto crt=g->crt().registers;
    auto gif=session.gs();gif->push((u64(1)<<60)|0x8002,0xe);gif->push(0x80abcdef,1);
    const auto pixels=gif->pixels(),depth=gif->depth(),texture=gif->texture();const auto regs=gif->registers();const auto qwords=gif->qwords();c.write(buffer,8,0x123456789abcdef0ULL);session.dma()->write(GifDma::madr_address,4,buffer,c);session.dma()->write(GifDma::qwc_address,4,7,c);
    for(u32 a:addresses)c.write(a,8,~u64(0));
    u64 ram=0;c.read(buffer,8,ram);
    check("Display writes preserve timing validity, IMR, live GIF, every target, RAM and DMA",g->crt().configured&&g->crt().registers==crt&&g->crt_sets()==1&&!g->crt_writes()&&g->imr()==0x6000&&g->writes()==1&&gif->packet_open()&&gif->remaining()==1&&gif->qwords()==qwords&&gif->registers()==regs&&gif->pixels()==pixels&&gif->depth()==depth&&gif->texture()==texture&&ram==0x123456789abcdef0ULL&&session.dma()->madr()==buffer&&session.dma()->qwc()==7&&!c.intc_status());
    const auto display=g->display().registers;ok=g->set_crt(0,3,1,false)&&g->display().registers==display&&g->display_writes()==6;
    check("Changing CRT timings preserves both display circuits and their write counter",ok);
    c.write(GsControl::csr_address,8,0x200);
    check("CSR reset clears display/timing/parser state and preserves targets and observations",g->display().registers==std::array<u64,6>{}&&g->display_writes()==6&&!g->crt().configured&&g->crt_sets()==2&&g->soft_resets()==1&&g->imr()==0x7f00&&!gif->packet_open()&&gif->pixels()==pixels&&gif->depth()==depth&&gif->texture()==texture);
    c.write(addresses[0],8,0xff62);auto saved=cpu_state(c);auto old_bank=g;
    ok=!session.load_file("",ExceptionMode::Stop,error,true)&&cpu_state(c)==saved&&c.gs_control()==old_bank;
    check("Rejected reload preserves the bank; accepted reload detaches a surviving observer",ok&&session.load_file(argv[1],ExceptionMode::Stop,error,true)&&!c.gs_control()&&old_bank->display().registers[0]==0xff62);
    old_bank->reset();check("Explicit reset retains selection and clears all banks and counters",old_bank->display_enabled()&&old_bank->display().registers==std::array<u64,6>{}&&!old_bank->display_writes()&&!old_bank->crt_sets()&&!old_bank->writes());
    auto execute=[&](u64 chunk,bool step,bool timed){fresh();if(timed)c.attach_timers(std::make_shared<EeTimers>());program(c,{0xfd090000,0xfd0a0090,0xfd0b00a0,0xdd0c0090,0xad0900e0,13});c.GPR.r[8].UD[0]=addresses[0];c.GPR.r[9].UD[0]=0xff62;c.GPR.r[10].UD[0]=0x1400;c.GPR.r[11].UD[0]=0x001bf9ff0983227cULL;if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);return cpu_state(c);};
    ok=true;for(bool timed:{false,true}){auto expected=execute(100,false,timed);ok &= c.stop==Stop::Break&&!c.exception_count&&g->display_writes()==4;for(u64 chunk:{1u,2u,3u,7u})ok &= execute(chunk,false,timed)==expected;ok &= execute(1,true,timed)==expected;}
    check("Step, timed/fast execution and split budgets produce identical CPU/display state",ok);
    std::printf("GS DISPLAY %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

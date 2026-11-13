// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
struct Restore {
    Cpu& c;std::shared_ptr<GifGs> gs;std::shared_ptr<GifDma> dma;
    explicit Restore(Cpu& c):c(c),gs(c.gif()),dma(c.gif_dma()){}
    ~Restore(){c.attach_gif(gs);c.attach_gif_dma(dma);}
};
std::vector<u64> state(const GifGs& g,const GifDma& d) {
    std::vector<u64> s={d.control(),d.status(),d.chcr(),d.madr(),d.qwc(),d.tadr(),d.asr0(),d.asr1(),d.stack_depth(),d.peak_depth(),d.transfers(),d.qwords(),d.chains(),d.tags(),g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),
        g.packet_open(),g.vertex_pending(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.pixel_writes(),g.checksum()};
    for(auto x:g.registers())s.push_back(x);
    for(auto x:g.pixels())s.push_back(x);
    return s;
}
std::vector<u64> full(const Cpu& c,const GifGs& g,const GifDma& d) {
    auto s=state(g,d);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),c.instructions,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc)})s.push_back(x);
    for(auto& r:c.GPR.r){s.push_back(r.UD[0]);s.push_back(r.UD[1]);}return s;
}
bool setup(Cpu& c,u32 address,unsigned count) {
    return c.write(GifDma::madr_address,4,address) && c.write(GifDma::qwc_address,4,count) && c.write(GifDma::ctrl_address,4,1);
}
}
bool prepare_gif_dma_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d) {
    if(!d || !prepare_gif_reglist_smoke(c,g))return false;
    c.attach_gif_dma(d);d->reset();
    const u32 code[]={imm(15,0,8,0x1000),imm(13,8,9,0xa000),imm(15,0,10,0x10),imm(13,10,10,0x1000),
        imm(0x2b,9,10,0x10),imm(9,0,11,16),imm(0x2b,9,11,0x20),imm(13,8,13,0xe000),imm(9,0,12,1),imm(0x2b,13,12,0),
        imm(13,0,12,0x101),imm(0x2b,9,12,0),imm(0x23,9,2,0),imm(0x23,9,3,0x10),imm(0x23,9,4,0x20),imm(0x23,13,5,0x10),brk};
    for(unsigned n=0;n<17;++n)c.write(base+4*n,4,code[n]);
    return true;
}
bool verify_gif_dma_smoke(const Cpu& c,const GifGs& g,const GifDma& d) {
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==17 && c.fault_pc==base+64
        && c.pc==base+68 && c.next_pc==base+72 && c.code==brk && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid
        && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask() && !c.GPR.r[0].UD[0] && !c.GPR.r[0].UD[1]
        && c.GPR.r[2].UD[0]==1 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==data+256 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4
        && d.control()==1 && d.status()==4 && d.chcr()==1 && d.madr()==data+256 && !d.qwc() && !d.tadr() && !d.asr0() && !d.asr1() && !d.stack_depth() && !d.peak_depth() && !d.chains() && !d.tags() && d.transfers()==1 && d.qwords()==16
        && verify_gif_reglist_target(g);
}
bool gif_dma_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context) {
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_dma_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[200];std::snprintf(line,sizeof(line),"GIF DMA CHCR=%08x MADR=%08x QWC=%u CTRL=%08x STAT=%08x transfers=%llu qwords=%llu",
        d->chcr(),d->madr(),d->qwc(),d->control(),d->status(),static_cast<unsigned long long>(d->transfers()),static_cast<unsigned long long>(d->qwords()));emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF DMA GS tags=%llu EOP=%llu values=%llu RL=%llu prim=%llu pixels=%llu hash=%08x",
        static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),static_cast<unsigned long long>(g->writes()),
        static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_dma_smoke(c,*g,*d);emit(context,ok ? "GIF DMA SMOKE PASS":"GIF DMA SMOKE FAIL");return ok;
}
bool gif_dma_self_tests(Cpu& c,Emit emit,void* context) {
    Restore restore(c);auto g=std::make_shared<GifGs>();auto d=std::make_shared<GifDma>();unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;char line[200];std::snprintf(line,sizeof(line),"%s DMA %02u %s",ok ? "PASS":"FAIL",total,name);emit(context,line);};
    auto fresh=[&](){return prepare_gif_dma_smoke(c,g,d);};
    fresh();c.attach_gif_dma({});u64 detached_value=77;
    const bool detached=!c.mapped(GifDma::chcr_address,4) && !c.read(GifDma::chcr_address,4,detached_value) && detached_value==77 && !c.write(GifDma::chcr_address,4,0x101);
    c.attach_gif_dma(d);
    check("Optional DMA attachment starts with eight zero registers and no work",detached && d->control()==0 && !d->status() && !d->chcr() && !d->madr() && !d->qwc() && !d->tadr() && !d->asr0() && !d->asr1() && !d->stack_depth() && !d->peak_depth() && !d->chains() && !d->tags() && !d->transfers() && !d->qwords());

    bool mapping=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(u32 a:{GifDma::chcr_address,GifDma::madr_address,GifDma::qwc_address,GifDma::tadr_address,GifDma::asr0_address,GifDma::asr1_address,GifDma::ctrl_address,GifDma::stat_address}){
        u64 value=99;mapping &= c.mapped(a|alias,4) && c.writable_mapped(a|alias,4) && c.read(a|alias,4,value) && value==0;}
    for(u32 alias:{0u,0x80000000u,0xa0000000u}){fresh();mapping &= c.write(GifDma::madr_address|alias,4,data) && c.write(GifDma::qwc_address|alias,4,16)
        && c.write(GifDma::ctrl_address|alias,4,1) && c.write(GifDma::chcr_address|alias,4,0x101) && verify_gif_reglist_target(*g);}
    check("Eight exact word registers and completed starts share physical/KSEG aliases",mapping);fresh();

    bool holes=true;for(u32 a:{0x10009ffcu,0x1000a004u,0x1000a060u,0x1000dffcu,0x1000e004u,0x1000e020u,0xc000a000u}){
        u64 v=0xabcdef;auto before=state(*g,*d);holes &= !c.mapped(a,4) && !c.read(a,4,v) && v==0xabcdef && !c.write(a,4,1) && state(*g,*d)==before;}
    for(u32 a:{0x2000a000u,0x3000a000u}){u64 value=0;const auto before=state(*g,*d);
        holes &= c.main_ram_mapped(a,4)&&c.write(a,4,0xdeadbeef)&&c.read(0xa000,4,value)&&value==0xdeadbeef&&state(*g,*d)==before;}
    check("Holes stay unmapped; SDK RAM windows do not alias DMA registers",holes);

    bool widths=true;for(unsigned bytes:{0u,1u,2u,8u,16u})for(unsigned off:{0u,1u,2u,3u}){u64 v=77;auto before=state(*g,*d);
        widths &= !c.mapped(GifDma::chcr_address+off,bytes) && !c.writable_mapped(GifDma::chcr_address+off,bytes)
            && !c.read(GifDma::chcr_address+off,bytes,v) && v==77 && !c.write(GifDma::chcr_address+off,bytes,0x101) && state(*g,*d)==before;}
    check("Subword/wide and misaligned host accesses reject without effects",widths && !c.write(GifDma::chcr_address+1,4,1));

    bool ctrl=true;for(u32 bad:{2u,4u,8u,0xffffffffu}){auto before=state(*g,*d);ctrl &= !c.write(GifDma::ctrl_address,4,bad) && state(*g,*d)==before;}
    ctrl &= c.write(GifDma::ctrl_address,4,1) && c.write(GifDma::ctrl_address,4,0);
    check("Only selected global DMAE bit is accepted",ctrl && d->control()==0);

    bool addresses=true;for(u32 bad:{1u,15u,data+8,Cpu::ram_size+16,0x70000000u,0x1fc00000u,0x10006000u,0x80101000u,0xa0101000u,0xfffffff0u}){
        auto before=state(*g,*d);addresses &= !c.write(GifDma::madr_address,4,bad) && state(*g,*d)==before;}
    check("MADR selects aligned physical main RAM without scratch/ROM/MMIO/SPR aliases",addresses);

    bool counts=c.write(GifDma::qwc_address,4,1024);for(u32 bad:{1025u,65535u,65536u,0xffffffffu}){auto before=state(*g,*d);counts &= !c.write(GifDma::qwc_address,4,bad) && state(*g,*d)==before;}
    check("QWC has an explicit 1024-quadword bound with transactional rejects",counts && d->qwc()==1024);

    fresh();setup(c,data,16);bool modes=true;for(u32 bad:{0x100u,0x105u,0x109u,0x10du,0x141u,0x181u,0x301u,0xffffffffu}){auto before=state(*g,*d);modes &= !c.write(GifDma::chcr_address,4,bad) && state(*g,*d)==before;}
    check("Unselected modes/fields and chain resumes with preloaded QWC reject",modes);

    c.write(GifDma::ctrl_address,4,0);auto disabled=state(*g,*d);bool gated=!c.write(GifDma::chcr_address,4,0x101) && state(*g,*d)==disabled;
    c.write(GifDma::ctrl_address,4,1);c.write(GifDma::qwc_address,4,0);auto zero=state(*g,*d);
    check("Disabled and zero-QWC starts reject rather than fake queue/wrap behavior",gated && !c.write(GifDma::chcr_address,4,0x101) && state(*g,*d)==zero);

    fresh();setup(c,data,16);c.attach_gif({});auto missing=state(*g,*d);bool absent=!c.write(GifDma::chcr_address,4,0x101) && state(*g,*d)==missing;c.attach_gif(g);
    check("Start requires an owned GIF target and preserves the prepared request on failure",absent);

    setup(c,Cpu::ram_size-16,2);auto edge=state(*g,*d);
    check("Whole source span validates before reading or committing a prefix",!c.write(GifDma::chcr_address,4,0x101) && state(*g,*d)==edge);

    fresh();c.run(1000);check("Guest SW starts normal RAM to GIF and LW observes completed registers",verify_gif_dma_smoke(c,*g,*d));

    auto pixels=g->pixels();bool ack=c.write(GifDma::stat_address,4,0) && d->status()==4;auto flag=state(*g,*d);
    ack &= !c.write(GifDma::stat_address,4,1u<<18) && state(*g,*d)==flag && c.write(GifDma::stat_address,4,4) && !d->status();
    check("STAT channel-2 flag is sticky W1C; IRQ mask writes remain unsupported",ack && g->pixels()==pixels && !c.intc_status());

    bool repeat=setup(c,data,16) && c.write(GifDma::chcr_address,4,0x101);
    check("A second completed transfer advances totals and reasserts the flag",repeat && d->transfers()==2 && d->qwords()==32 && d->status()==4 && g->pixels()==pixels);

    fresh();setup(c,data,16);u64 last;c.read(data+15*16,8,last);c.write(data+15*16,8,u64(1));auto late=state(*g,*d);
    bool atomic=!c.write(GifDma::chcr_address,4,0x101) && state(*g,*d)==late;c.write(data+15*16,8,last);
    check("Late bad GIF value rolls back the entire request including earlier raster writes",atomic && c.write(GifDma::chcr_address,4,0x101) && verify_gif_reglist_target(*g));

    fresh();bool split=true;for(unsigned n=0;n<16;++n){split &= setup(c,data+n*16,1) && c.write(GifDma::chcr_address,4,0x101);}
    check("Packet and half-pair parser state continue across sixteen separate DMA requests",split && d->transfers()==16 && d->qwords()==16 && verify_gif_reglist_target(*g));

    fresh();c.write(Cpu::ram_size-16,8,u64(1)<<60|0x8000);c.write(Cpu::ram_size-8,8,0xf);bool lastword=setup(c,Cpu::ram_size-16,1) && c.write(GifDma::chcr_address,4,0x101);
    check("Final physical RAM quadword transfers with one-past-end final MADR",lastword && d->madr()==Cpu::ram_size && d->qwords()==1 && g->packets()==1);

    fresh();for(unsigned n=0;n<1024;++n){c.write(data+n*16,8,(u64(1)<<60)|0x8000);c.write(data+n*16+8,8,0xf);}
    bool bounded=setup(c,data,1024) && c.write(GifDma::chcr_address,4,0x101);
    check("Maximum bounded request completes 1024 zero-loop tags without wrap",bounded && d->qwords()==1024 && g->packets()==1024 && d->madr()==data+16384);

    fresh();std::vector<u64> source;for(unsigned n=0;n<32;++n){u64 v;c.read(data+n*8,8,v);source.push_back(v);}c.run(1000);bool unchanged=true;
    for(unsigned n=0;n<32;++n){u64 v;c.read(data+n*8,8,v);unchanged &= v==source[n];}auto retained=state(*g,*d);c.reset();
    check("DMA reads leave source RAM unchanged; CPU reset retains owned device state",unchanged && c.gif()==g && c.gif_dma()==d && state(*g,*d)==retained);

    d->reset();check("Explicit DMA reset clears only controller state, retaining GIF pixels",!d->control() && !d->status() && !d->chcr() && !d->madr() && !d->qwc() && !d->transfers() && !d->qwords() && g->checksum()==0x592cff65);

    bool bus=true;for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du,0x1eu,0x1fu})for(unsigned off=0;off<4;++off){fresh();
        c.write(base,4,imm(op,1,2,off));c.GPR.r[1].UD[0]=GifDma::chcr_address;c.GPR.r[2].UD[0]=0x101;auto before=state(*g,*d);c.run(1);
        bus &= c.stop==Stop::AddressError && state(*g,*d)==before;}
    check("Merge/LQ/SQ cannot perform hidden DMA word read-modify-write or partial starts",bus);

    fresh();setup(c,data,16);c.write(data+15*16,8,u64(1));c.write(base,4,imm(4,0,0,1));c.write(base+4,4,imm(0x2b,1,2,0));
    c.GPR.r[1].UD[0]=GifDma::chcr_address;c.GPR.r[2].UD[0]=0x101;auto before_slot=state(*g,*d);c.run(8);
    bool slot=c.stop==Stop::AddressError && c.fault_pc==base+4 && c.fault_address==GifDma::chcr_address && state(*g,*d)==before_slot;
    fresh();c.write(base,4,imm(0x2b,1,2,1));c.GPR.r[1].UD[0]=GifDma::chcr_address;c.cp0.status=0;c.exception_mode=ExceptionMode::Stop;c.run(1);
    check("Failed start in a delay slot is atomic; misaligned SW retains AdES diagnostics",slot && c.stop==Stop::AddressError && c.exception.valid && c.exception.cause==0x14 && c.exception.bad_vaddr==GifDma::chcr_address+1);

    fresh();c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;
    fresh();const auto initial=state(*g,*d);c.run(0);budgets &= state(*g,*d)==initial && !c.instructions && c.pc==base && c.next_pc==base+4 && c.stop==Stop::Budget;
    c.stop=Stop::Cancelled;const auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){fresh();for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    fresh();for(unsigned n=0;n<17;++n)c.step();
    check("Normal DMA guest matches public step and budgets 1..20 with zero/stopped preservation",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_dma_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_dma_smoke(c,*g,*d);++c.instructions;
    c.GPR.r[3].UD[0]^=16;negative &= !verify_gif_dma_smoke(c,*g,*d);c.GPR.r[3].UD[0]^=16;
    c.attach_gif_dma({});negative &= !verify_gif_dma_smoke(c,*g,*d);c.attach_gif_dma(d);c.write(GifDma::stat_address,4,4);negative &= !verify_gif_dma_smoke(c,*g,*d);
    fresh();c.run(1000);
    check("Verifier rejects wrong CPU work/readback, missing attachment and cleared completion",negative && verify_gif_dma_smoke(c,*g,*d));
    const auto chain=gif_chain_tests(c,g,d,emit,context,total);passed+=chain.passed;total+=chain.total;
    const auto callret=gif_callret_tests(c,g,d,emit,context,total);passed+=callret.passed;total+=callret.total;
    char summary[100];std::snprintf(summary,sizeof(summary),"DMA SELFTEST %u/%u %s",passed,total,passed==total ? "PASS":"FAIL");emit(context,summary);
    return passed==total && total==56;
}
} // namespace vitasx2

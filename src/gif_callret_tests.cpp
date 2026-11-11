// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,sub1=root+0x200,sub2=root+0x300,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u64 tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
void put(Cpu& c,u32 at,u64 low,u64 high=~u64(0)){c.write(at,8,low);c.write(at+8,8,high);}
bool begin(Cpu& c,u32 at=root){return c.write(GifDma::tadr_address,4,at) && c.write(GifDma::qwc_address,4,0) && c.write(GifDma::ctrl_address,4,1);}
bool start(Cpu& c){return c.write(GifDma::chcr_address,4,0x105);}
std::vector<u64> state(const GifGs& g,const GifDma& d){
    std::vector<u64> v={d.control(),d.status(),d.chcr(),d.madr(),d.qwc(),d.tadr(),d.asr0(),d.asr1(),d.stack_depth(),d.peak_depth(),d.transfers(),d.qwords(),d.chains(),d.tags(),
        g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.vertex_pending(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.pixel_writes(),g.checksum()};
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    return v;
}
std::vector<u64> full(const Cpu& c,const GifGs& g,const GifDma& d){
    auto v=state(g,d);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),c.instructions,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc)})v.push_back(x);
    for(auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;
}
}
bool prepare_gif_callret_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_chain_smoke(c,g,d))return false;
    put(c,root,tag(5,6,sub1));put(c,root+112,tag(2,0,last));
    put(c,sub1,tag(5,0,sub2));put(c,sub1+16,tag(6));
    put(c,sub2,tag(3,7,data+96));put(c,sub2+16,tag(6));
    c.write(base+60,4,imm(0x23,9,7,0x40));c.write(base+64,4,imm(0x23,9,16,0x50));c.write(base+68,4,brk);
    return true;
}
bool verify_gif_callret_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68
        && c.pc==base+72 && c.next_pc==base+76 && c.code==brk && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid
        && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask() && !c.GPR.r[0].UD[0] && !c.GPR.r[0].UD[1]
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last
        && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0] && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc()
        && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2 && d.transfers()==1 && d.qwords()==16 && d.chains()==1 && d.tags()==7 && verify_gif_reglist_target(g);
}
bool gif_callret_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}} restore{c,c.gif(),c.gif_dma()};
    auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_callret_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF CALLRET CHCR=%08x MADR=%08x QWC=%u TADR=%08x STAT=%08x",d->chcr(),d->madr(),d->qwc(),d->tadr(),d->status());emit(context,line);
    std::snprintf(line,sizeof(line),"GIF STACK ASP=%u ASR0=%08x ASR1=%08x peak=%u chains=%llu tags=%llu qwords=%llu",d->stack_depth(),d->asr0(),d->asr1(),d->peak_depth(),
        static_cast<unsigned long long>(d->chains()),static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()));emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF CALLRET GS tags=%llu EOP=%llu values=%llu RL=%llu prim=%llu pixels=%llu hash=%08x",
        static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),static_cast<unsigned long long>(g->writes()),
        static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_callret_smoke(c,*g,*d);emit(context,ok ? "GIF CALLRET SMOKE PASS":"GIF CALLRET SMOKE FAIL");return ok;
}
TestStats gif_callret_tests(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d,Emit emit,void* context,unsigned first_index){
    TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s DMA %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    auto fresh=[&](){return prepare_gif_callret_smoke(c,g,d);};
    fresh();c.run(1000);check("Nested two-level CALL/RET guest matches image, stack readbacks and peak depth",verify_gif_callret_smoke(c,*g,*d));

    fresh();put(c,root,tag(5,1,sub1));put(c,root+16,(u64(1)<<60)|0x8000,0xf);put(c,root+32,tag(7));put(c,sub1,tag(6,1));put(c,sub1+16,(u64(1)<<60)|0x8000,0xf);
    bool inline_data=begin(c) && start(c);
    check("CALL saves the address after inline data and RET transfers its inline data before returning",inline_data && d->tags()==3 && d->qwords()==2 && d->peak_depth()==1 && !d->stack_depth() && !d->asr0() && d->tadr()==root+32 && d->madr()==root+48 && g->packets()==2);

    bool early=true;for(unsigned id:{0u,7u}){fresh();put(c,root,tag(5,0,sub1));put(c,sub1,tag(id));early &= begin(c) && start(c) && d->stack_depth()==1 && d->asr0()==root+16 && !d->asr1()
        && d->peak_depth()==1 && d->chcr()==((id==0 ? 0:0x70000000)|0x15) && d->tadr()==sub1+(id==0 ? 16:0);}
    put(c,data,(u64(1)<<60)|0x8000,0xf);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,1);early &= c.write(GifDma::chcr_address,4,0x101);
    check("Early END/REFE retains outstanding ASP/ASR; a later normal start retains ASR but clears ASP",early && d->asr0()==root+16 && !d->stack_depth() && d->peak_depth()==1);

    fresh();put(c,root,tag(5,0,sub1));put(c,sub1,tag(5,0,sub2));put(c,sub2,tag(7));bool nested_end=begin(c) && start(c);
    check("END inside two calls exposes ASP=2 and both saved return addresses",nested_end && d->chcr()==0x70000025 && d->stack_depth()==2 && d->asr0()==root+16 && d->asr1()==sub1+16 && d->peak_depth()==2 && d->tadr()==sub2);

    fresh();put(c,root,tag(6,1));put(c,root+16,(u64(1)<<60)|0x8000,0xf);c.write(GifDma::asr0_address,4,sub1);c.write(GifDma::asr1_address,4,sub2);bool empty=begin(c) && start(c);
    check("Empty-stack RET terminates at its tag after inline data and ignores unused ASR contents",empty && d->chcr()==0x60000005 && d->tadr()==root && d->madr()==root+32 && d->tags()==1 && !d->stack_depth() && !d->peak_depth() && d->asr0()==sub1 && d->asr1()==sub2 && g->packets()==1);

    bool bad_tags=true;for(u64 bad:{tag(5,0,sub1)|(u64(1)<<31),tag(5,0,sub1)|(u64(1)<<26),tag(5,0,0x80101600u),tag(5,0,0x10006000u),tag(5,0,sub1+1),tag(6,0,16),tag(6)|(u64(1)<<63)}){
        fresh();put(c,root,bad);begin(c);auto before=state(*g,*d);bad_tags &= !start(c) && state(*g,*d)==before;}
    check("CALL targets and RET fields keep physical-RAM, alignment, IRQ/PCE/SPR restrictions",bad_tags);

    fresh();put(c,sub2+16,tag(5,0,sub1));begin(c);auto overflow=state(*g,*d);bool atomic=!start(c) && state(*g,*d)==overflow;put(c,sub2+16,tag(6));
    check("Third nested CALL rejects the entire request including staged pixels/stack and can retry",atomic && start(c) && d->peak_depth()==2 && d->transfers()==1 && verify_gif_reglist_target(*g));

    fresh();put(c,sub2+16,tag(6,1));put(c,sub2+32,(u64(2)<<58)|1);begin(c);auto invalid=state(*g,*d);atomic=!start(c) && state(*g,*d)==invalid;put(c,sub2+16,tag(6));
    check("Bad RET inline GIF data rolls back prior CALL/REF raster and stack changes",atomic && start(c) && verify_gif_reglist_target(*g));

    fresh();put(c,root,tag(5,0,sub1));put(c,root+16,tag(4));put(c,sub1,tag(6));begin(c);auto bad_return=state(*g,*d);bool returns=!start(c) && state(*g,*d)==bad_return;put(c,root+16,tag(7));returns &= start(c) && !d->stack_depth();
    fresh();put(c,Cpu::ram_size-32,tag(5,1,sub1));put(c,Cpu::ram_size-16,(u64(1)<<60)|0x8000,0xf);put(c,sub1,tag(6));begin(c,Cpu::ram_size-32);auto beyond=state(*g,*d);
    check("Saved return destinations are validated when fetched, including a return past RAM end",returns && !start(c) && state(*g,*d)==beyond);

    bool words=true;for(u32 a:{GifDma::asr0_address,GifDma::asr1_address})for(u32 alias:{0u,0x80000000u,0xa0000000u}){fresh();u64 x=0;words &= c.write(a|alias,4,sub1) && c.read(a|alias,4,x) && x==sub1;
        for(u32 bad:{sub1+1,sub1+8,0x80101600u,0x70000000u,Cpu::ram_size+16}){auto s=state(*g,*d);words &= !c.write(a|alias,4,bad) && state(*g,*d)==s;}
        for(unsigned width:{1u,2u,8u,16u}){auto s=state(*g,*d);x=77;words &= !c.read(a|alias,width,x) && x==77 && !c.write(a|alias,width,0) && state(*g,*d)==s;}}
    fresh();c.write(base,4,imm(0x2b,1,2,0));c.write(base+4,4,imm(0x23,1,3,0));c.write(base+8,4,brk);c.GPR.r[1].UD[0]=GifDma::asr0_address;c.GPR.r[2].UD[0]=sub1;c.run(8);
    check("ASR word aliases/widths/source values and guest SW/LW use the selected bus rules",words && c.stop==Stop::Break && c.GPR.r[3].UD[0]==sub1 && d->asr0()==sub1);

    fresh();begin(c);bool asp=true;for(u32 bad:{0x115u,0x125u,0x135u,0x145u,0x185u}){auto s=state(*g,*d);asp &= !c.write(GifDma::chcr_address,4,bad) && state(*g,*d)==s;}
    for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du,0x1eu,0x1fu})for(u32 a:{GifDma::asr0_address,GifDma::asr1_address}){fresh();c.write(base,4,imm(op,1,2,0));c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=sub1;auto s=state(*g,*d);c.run(1);asp &= c.stop==Stop::AddressError && state(*g,*d)==s;}
    check("Manual ASP resumes/TTE/TIE and CPU merge/LQ/SQ stack-register accesses remain unsupported",asp);

    bool bounded=true;for(unsigned calls:{31u,32u}){fresh();for(unsigned n=0;n<calls;++n)put(c,root+n*16,tag(5,0,sub2));
        put(c,root+calls*16,tag(1));put(c,root+(calls+1)*16,tag(7));put(c,sub2,tag(6));begin(c);auto s=state(*g,*d);
        if(calls==31)bounded &= start(c) && d->tags()==64 && d->peak_depth()==1 && !d->asr0() && !d->stack_depth();
        else bounded &= !start(c) && state(*g,*d)==s;}
    check("Repeated nonrecursive calls reuse stack slots but still obey the 64-tag total limit",bounded);

    fresh();std::vector<u64> source;for(unsigned n=0;n<0x340/8;++n){u64 x=0;c.read(root+n*8,8,x);source.push_back(x);}c.run(1000);bool lifecycle=true;
    for(unsigned n=0;n<source.size();++n){u64 x=0;c.read(root+n*8,8,x);lifecycle &= x==source[n];}auto retained=state(*g,*d);c.reset();lifecycle &= state(*g,*d)==retained && c.gif()==g && c.gif_dma()==d;d->reset();
    check("Source tags stay unchanged; CPU reset retains stack history and explicit DMA reset clears it",lifecycle && !d->asr0() && !d->asr1() && !d->stack_depth() && !d->peak_depth() && g->checksum()==0x592cff65);

    bool slot=true;for(bool bad:{false,true}){fresh();if(bad)put(c,sub2+16,tag(5,0,sub1));begin(c);c.write(base,4,imm(4,0,0,1));c.write(base+4,4,imm(0x2b,9,12,0));c.write(base+8,4,brk);
        c.GPR.r[9].UD[0]=GifDma::chcr_address;c.GPR.r[12].UD[0]=0x105;auto s=state(*g,*d);c.run(8);slot &= bad ? c.stop==Stop::AddressError && c.fault_pc==base+4 && c.fault_address==GifDma::chcr_address && state(*g,*d)==s
            :c.stop==Stop::Break && c.instructions==3 && d->peak_depth()==2 && verify_gif_reglist_target(*g);}
    check("Nested chain start in a CPU delay slot commits once or rolls back overflow before device effects",slot);

    fresh();c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;fresh();auto initial=state(*g,*d);c.run(0);budgets &= !c.instructions && state(*g,*d)==initial;c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){fresh();for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    fresh();for(unsigned n=0;n<18;++n)c.step();
    check("Nested stack replay matches public step/budgets 1..20 with zero/stopped preservation",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_callret_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_callret_smoke(c,*g,*d);++c.instructions;c.GPR.r[7].UD[0]=16;negative &= !verify_gif_callret_smoke(c,*g,*d);c.GPR.r[7].UD[0]=0;
    c.attach_gif_dma({});negative &= !verify_gif_callret_smoke(c,*g,*d);c.attach_gif_dma(d);c.write(GifDma::asr1_address,4,sub2);negative &= !verify_gif_callret_smoke(c,*g,*d);c.write(GifDma::asr1_address,4,0);
    auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[0]^=1;negative &= !verify_gif_callret_smoke(c,*g,*d);pixels[0]^=1;
    check("Verifier rejects wrong CPU work/ASR readback, missing controller, stack state and image",negative && verify_gif_callret_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

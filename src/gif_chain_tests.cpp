// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u64 tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
void put(Cpu& c,u32 at,u64 low,u64 high=~u64(0)){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
bool begin(Cpu& c,u32 at=root){return c.write(GifDma::tadr_address,4,at) && c.write(GifDma::qwc_address,4,0) && c.write(GifDma::ctrl_address,4,1);}
bool start(Cpu& c){return c.write(GifDma::chcr_address,4,0x105);}
std::vector<u64> state(const GifGs& g,const GifDma& d){
    std::vector<u64> v={d.control(),d.status(),d.chcr(),d.madr(),d.qwc(),d.tadr(),d.asr0(),d.asr1(),d.stack_depth(),d.peak_depth(),d.transfers(),d.qwords(),d.chains(),d.tags(),g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),
        g.packet_open(),g.vertex_pending(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.pixel_writes(),g.checksum()};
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
bool prepare_gif_chain_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!d || !prepare_gif_reglist_smoke(c,g))return false;
    c.attach_gif_dma(d);d->reset();
    put(c,root,tag(1,6));copy(c,root+16,data,6);
    put(c,root+112,tag(3,7,data+96));put(c,root+128,tag(2,0,last));
    put(c,last,tag(7,3));copy(c,last+16,data+208,3);
    const u32 code[]={imm(15,0,8,0x1000),imm(13,8,9,0xa000),imm(15,0,10,0x10),imm(13,10,10,0x1400),imm(0x2b,9,10,0x30),
        imm(13,8,13,0xe000),imm(9,0,12,1),imm(0x2b,13,12,0),imm(13,0,12,0x105),imm(0x2b,9,12,0),
        imm(0x23,9,2,0),imm(0x23,9,3,0x10),imm(0x23,9,4,0x20),imm(0x23,13,5,0x10),imm(0x23,9,6,0x30),brk};
    for(unsigned n=0;n<16;++n)c.write(base+4*n,4,code[n]);
    return true;
}
bool verify_gif_chain_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==16 && c.fault_pc==base+60
        && c.pc==base+64 && c.next_pc==base+68 && c.code==brk && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid
        && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask() && !c.GPR.r[0].UD[0] && !c.GPR.r[0].UD[1]
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc()
        && d.transfers()==1 && d.qwords()==16 && !d.asr0() && !d.asr1() && !d.stack_depth() && !d.peak_depth() && d.chains()==1 && d.tags()==4 && verify_gif_reglist_target(g);
}
bool gif_chain_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}} restore{c,c.gif(),c.gif_dma()};
    auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_chain_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF CHAIN CHCR=%08x MADR=%08x QWC=%u TADR=%08x STAT=%08x chains=%llu tags=%llu qwords=%llu",
        d->chcr(),d->madr(),d->qwc(),d->tadr(),d->status(),static_cast<unsigned long long>(d->chains()),static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()));emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF CHAIN GS tags=%llu EOP=%llu values=%llu RL=%llu prim=%llu pixels=%llu hash=%08x",
        static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),static_cast<unsigned long long>(g->writes()),
        static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_chain_smoke(c,*g,*d);emit(context,ok ? "GIF CHAIN SMOKE PASS":"GIF CHAIN SMOKE FAIL");return ok;
}
TestStats gif_chain_tests(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d,Emit emit,void* context,unsigned first_index){
    TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s DMA %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    auto fresh=[&](){return prepare_gif_chain_smoke(c,g,d);};
    fresh();c.run(1000);check("Guest CNT/REF/NEXT/END chain matches every pixel and final CHCR/MADR/TADR",verify_gif_chain_smoke(c,*g,*d));

    bool ids=true;for(unsigned id:{0u,1u,2u,3u,7u}){fresh();g->reset();put(c,data,(u64(1)<<60)|0x8000,0xf);
        put(c,root,tag(id,1,id==0 || id==3 ? data:id==2 ? last:0));put(c,root+16,(u64(1)<<60)|0x8000,0xf);
        if(id==1)put(c,root+32,tag(7));
        if(id==3)put(c,root+16,tag(7));
        if(id==2)put(c,last,tag(7));
        const u32 expected_tadr=id==0 ? root+16:id==1 ? root+32:id==2 ? last:id==3 ? root+16:root;
        const u32 expected_madr=id==0 ? data+16:id==1 ? root+48:id==2 ? last+16:id==3 ? root+32:root+32;
        ids &= begin(c) && start(c) && d->tadr()==expected_tadr && d->madr()==expected_madr && !d->qwc() && d->qwords()==1 && g->qwords()==1 && g->packets()==1
            && d->tags()==(id==0 || id==7 ? 1:2) && d->chcr()==(id==0 ? 5:0x70000005);}
    check("All five selected tag IDs route inline/reference data and advance TADR distinctly",ids);

    fresh();std::vector<u64> before;for(unsigned n=0;n<0x140/8;++n){u64 x=0;c.read(root+n*8,8,x);before.push_back(x);}c.run(1000);bool unchanged=true;
    for(unsigned n=0;n<before.size();++n){u64 x=0;c.read(root+n*8,8,x);unchanged &= x==before[n];}
    check("TTE-off high tag halves are ignored, never forwarded, and tag RAM stays unchanged",unchanged && verify_gif_chain_smoke(c,*g,*d) && g->qwords()==16);

    bool tadr=true;for(u32 alias:{0u,0x80000000u,0xa0000000u}){fresh();tadr &= c.write(GifDma::tadr_address|alias,4,root) && c.write(GifDma::ctrl_address|alias,4,1) && start(c) && verify_gif_reglist_target(*g);}
    fresh();for(u32 bad:{root+1,root+8,0x80101400u,0xa0101400u,0x70000000u,0x1fc00000u,0x10006000u,0xfffffff0u}){auto s=state(*g,*d);tadr &= !c.write(GifDma::tadr_address,4,bad) && state(*g,*d)==s;}
    for(unsigned bytes:{1u,2u,8u,16u}){u64 x=77;tadr &= !c.mapped(GifDma::tadr_address,bytes) && !c.write(GifDma::tadr_address,bytes,root) && !c.read(GifDma::tadr_address,bytes,x) && x==77;}
    check("TADR word aliases work while unsupported widths and virtual/unaligned sources reject",tadr);

    fresh();begin(c);bool modes=true;for(u32 bad:{0x104u,0x115u,0x125u,0x145u,0x185u,0x70000105u}){auto s=state(*g,*d);modes &= !c.write(GifDma::chcr_address,4,bad) && state(*g,*d)==s;}
    c.write(GifDma::qwc_address,4,1);auto preloaded=state(*g,*d);modes &= !start(c) && state(*g,*d)==preloaded;c.write(GifDma::qwc_address,4,0);c.write(GifDma::ctrl_address,4,0);auto disabled=state(*g,*d);
    check("Chain rejects ASP/TTE/TIE/TAG writes, nonzero preloaded QWC and disabled DMAE",modes && !start(c) && state(*g,*d)==disabled);

    bool malformed=true;for(u64 bad:{tag(4),tag(5,0,root+1),tag(6,0,16),tag(7)|(u64(1)<<16),tag(7)|(u64(1)<<25),tag(7)|(u64(1)<<26),tag(7)|(u64(1)<<27),
        tag(7)|(u64(1)<<31),tag(7)|(u64(1)<<63),tag(1,0,16),tag(7,0,16),tag(3,1,data+1)}){fresh();put(c,root,bad);begin(c);auto s=state(*g,*d);malformed &= !start(c) && state(*g,*d)==s;}
    check("Unsupported tag IDs, IRQ/PCE/SPR/reserved fields and malformed addresses reject atomically",malformed);

    bool bounds=true;for(u32 bad:{Cpu::ram_size,0x10006000u,0x70000000u,0x1fc00000u,0x80101000u,0xfffffff0u}){fresh();put(c,root,tag(2,0,bad));begin(c);auto s=state(*g,*d);bounds &= !start(c) && state(*g,*d)==s;}
    for(u32 bad:{Cpu::ram_size-16,0x10006000u,0x70000000u,0x1fc00000u,0xa0101000u}){fresh();put(c,root,tag(0,2,bad));begin(c);auto s=state(*g,*d);bounds &= !start(c) && state(*g,*d)==s;}
    fresh();begin(c,Cpu::ram_size);auto end=state(*g,*d);bounds &= !start(c) && state(*g,*d)==end;
    put(c,Cpu::ram_size-16,tag(7));bounds &= begin(c,Cpu::ram_size-16) && start(c) && d->tadr()==Cpu::ram_size-16 && d->madr()==Cpu::ram_size;
    check("Tag/data spans select physical RAM only and handle the final RAM tag without overflow",bounds);

    fresh();put(c,last,tag(4,3));begin(c);auto late=state(*g,*d);bool rollback=!start(c) && state(*g,*d)==late;put(c,last,tag(7,3));
    check("A late bad tag rolls back earlier sprites; corrected RAM retries the request once",rollback && start(c) && d->transfers()==1 && verify_gif_reglist_target(*g));

    fresh();u64 xy=0;c.read(last+48,8,xy);c.write(last+48,8,u64(1)<<32);begin(c);auto bad_payload=state(*g,*d);rollback=!start(c) && state(*g,*d)==bad_payload;c.write(last+48,8,xy);
    check("A final malformed GIF payload rolls back all previous chain tag/data effects",rollback && start(c) && verify_gif_reglist_target(*g));

    fresh();put(c,root,tag(2,0,root));begin(c);auto cycle=state(*g,*d);bool limited=!start(c) && state(*g,*d)==cycle;
    for(unsigned count:{64u,65u}){fresh();for(unsigned n=0;n<count;++n)put(c,root+n*16,tag(n+1==count ? 7:1));begin(c);auto s=state(*g,*d);
        if(count==64)limited &= start(c) && d->tags()==64 && !d->qwords() && d->tadr()==root+63*16;
        else limited &= !start(c) && state(*g,*d)==s;}
    check("Cycles/missing terminators stop at 64 tags while an exactly bounded zero-data chain completes",limited);

    fresh();const u32 bulk=data+0x2000;for(unsigned n=0;n<1024;++n)put(c,bulk+n*16,(u64(1)<<60)|0x8000,0xf);
    put(c,root,tag(3,1024,bulk));put(c,root+16,tag(7));bool volume=begin(c) && start(c) && d->qwords()==1024 && g->qwords()==1024;
    d->reset();g->reset();put(c,root+16,tag(0,1,bulk));begin(c);auto over=state(*g,*d);
    check("Aggregate chain payload is capped at 1024 quadwords independently of tag count",volume && !start(c) && state(*g,*d)==over);

    fresh();c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,6);c.write(GifDma::ctrl_address,4,1);bool mixed=c.write(GifDma::chcr_address,4,0x101);
    put(c,root,tag(0,7,data+96));mixed &= begin(c) && start(c);
    c.GPR.r[1].UD[0]=GifGs::fifo;for(unsigned n=0;n<3;++n){c.write(base+n*4,4,imm(0x1f,1,2,0));c.read(data+(13+n)*16,8,c.GPR.r[2].UD[0]);c.read(data+(13+n)*16+8,8,c.GPR.r[2].UD[1]);mixed &= c.step();}
    check("Normal DMA, chain REFE and direct EE SQ can continue the same GIF packet",mixed && d->transfers()==2 && d->chains()==1 && d->tags()==1 && d->qwords()==13 && verify_gif_reglist_target(*g));

    fresh();c.run(1000);auto retained=state(*g,*d);bool lifecycle=c.write(GifDma::stat_address,4,4) && !d->status() && d->chains()==1 && d->tags()==4;
    retained=state(*g,*d);c.reset();lifecycle &= c.gif()==g && c.gif_dma()==d && state(*g,*d)==retained;d->reset();
    check("W1C/reset preserve GIF ownership and explicitly clear chain counters/TADR only on DMA reset",lifecycle && !d->tadr() && !d->chains() && !d->tags() && !d->transfers() && g->checksum()==0x592cff65);

    bool slot=true;for(bool bad:{false,true}){fresh();if(bad)put(c,last,tag(7,3)|(u64(1)<<31));begin(c);c.write(base,4,imm(4,0,0,1));c.write(base+4,4,imm(0x2b,9,12,0));c.write(base+8,4,brk);
        c.GPR.r[9].UD[0]=GifDma::chcr_address;c.GPR.r[12].UD[0]=0x105;auto s=state(*g,*d);c.run(8);
        slot &= bad ? c.stop==Stop::AddressError && c.fault_pc==base+4 && c.fault_address==GifDma::chcr_address && state(*g,*d)==s
            :c.stop==Stop::Break && c.instructions==3 && d->chains()==1 && verify_gif_reglist_target(*g);}
    check("Guest chain start in a branch delay slot commits once or fails before all device effects",slot);

    fresh();c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;fresh();auto initial=state(*g,*d);c.run(0);budgets &= !c.instructions && state(*g,*d)==initial;
    c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){fresh();for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    fresh();for(unsigned n=0;n<16;++n)c.step();
    check("Chain replay matches public step/budgets 1..20 and preserves zero/stopped device work",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_chain_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_chain_smoke(c,*g,*d);++c.instructions;c.GPR.r[6].UD[0]^=16;negative &= !verify_gif_chain_smoke(c,*g,*d);c.GPR.r[6].UD[0]^=16;
    c.attach_gif_dma({});negative &= !verify_gif_chain_smoke(c,*g,*d);c.attach_gif_dma(d);c.write(GifDma::tadr_address,4,root);negative &= !verify_gif_chain_smoke(c,*g,*d);
    fresh();c.run(1000);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[0]^=1;negative &= !verify_gif_chain_smoke(c,*g,*d);pixels[0]^=1;
    check("Independent verifier rejects wrong work, TADR readback, attachment, controller and image",negative && verify_gif_chain_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

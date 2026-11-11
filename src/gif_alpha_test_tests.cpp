// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x4000,root=base+0x1400,last=root+0x100,sub2=root+0x300;
using Quad=std::array<u64,2>;
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 test(unsigned op,unsigned ref,unsigned fail=0,bool enable=true){return u64(enable)|(u64(op)<<1)|(u64(ref)<<4)|(u64(fail)<<12);}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true){return loops|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return count|(u64(id)<<28)|(u64(addr)<<32);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool kick(GifGs& g,unsigned x,unsigned y,bool skip=false){return ad(g,skip ? 0xd:5,xy(x,y));}
bool vertex(GifGs& g,unsigned x,unsigned y,u32 rgba){return ad(g,1,color(rgba)) && kick(g,x,y);}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
// Relation truth table, independent of the production comparison switch.
bool accepts(unsigned op,unsigned a,unsigned ref){
    constexpr unsigned relations[]={0,7,1,3,2,6,4,5};
    return (relations[op]>>(a<ref ? 0:a==ref ? 1:2))&1;
}
u32 paint(GifGs& g,u32 src,u32 dst,u64 cfg,bool blend=false,u32 mask=0){
    if(!ad(g,0x47,0) || !ad(g,0x4c,0x10000) || !ad(g,0,0) || !vertex(g,0,0,dst)
        || !ad(g,0x47,cfg) || !ad(g,0x4c,(u64(mask)<<32)|0x10000) || !ad(g,0,blend ? 0x40:0) || !vertex(g,0,0,src))return 0xdeadbeef;
    return g.pixels()[0];
}
u32 over(u32 src,u32 dst){
    const unsigned a=src>>24;u32 out=src&0xff000000u;
    for(unsigned sh=0;sh<24;sh+=8)out|=((((src>>sh)&255)*a+((dst>>sh)&255)*(128-a))/128)<<sh;
    return out;
}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.blended_pixels()};
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    return v;
}
std::vector<u64> full(const Cpu& c,const GifGs& g,const GifDma& d){
    auto v=state(g);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),c.instructions,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),u64(d.control()),u64(d.status()),u64(d.chcr()),u64(d.madr()),u64(d.qwc()),u64(d.tadr()),u64(d.asr0()),u64(d.asr1()),u64(d.stack_depth()),u64(d.peak_depth()),d.chains(),d.tags(),d.transfers(),d.qwords()})v.push_back(x);
    for(auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;
}
// Four bands: KEEP, FB_ONLY, ZB_ONLY, RGB_ONLY. The lower half of each
// band reads destination alpha through ALPHA, making RGB_ONLY visible.
u32 reference(unsigned x,unsigned y){
    u32 out=0x20282018;
    for(unsigned row=0;row<4;++row){
        const unsigned top=8+row*12;
        if(x<8 || x>=56 || y<top || y>=top+8)continue;
        const unsigned a=(2*x-15)*4/3;
        if(x>=32 || row==1)out=(a<<24)|0x00e0b050;
        else if(row==3)out=0x20e0b050;
        if(y>=top+4){
            const unsigned da=out>>24;
            out=0x80000000u|(std::min(255u,128*da/128))|(std::min(255u,255*da/128)<<8);
        }
    }
    if(x==58 && y==60)out=0xffe0f050;
    return out;
}
std::vector<Quad> packet(){
    std::vector<Quad> values={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{0x44,0x42},{1,0x46},
        {6,0},{color(0x20282018),1},{xy(0,0),5},{xy(64,64),5}};
    for(unsigned row=0;row<4;++row){
        const unsigned y=8+row*12;
        values.push_back({test(5,64,row),0x47});values.push_back({11,0});
        for(auto p:std::array<std::array<unsigned,3>,6>{{{8,y,0},{56,y,128},{8,y+8,0},{56,y,128},{56,y+8,128},{8,y+8,0}}}){
            values.push_back({color((p[2]<<24)|0x00e0b050),1});values.push_back({xy(p[0],p[1]),5});
        }
        for(Quad v:std::vector<Quad>{{0,0x47},{0x98,0x42},{0x46,0},{color(0x8000ff80),1},{xy(8,y+4),5},{xy(56,y+8),5}})values.push_back(v);
    }
    std::vector<Quad> out;
    for(unsigned n=0;n<values.size();){
        const unsigned count=std::min(60u,unsigned(values.size())-n);out.push_back({tag(count,1,0,false),0xe});
        for(unsigned k=0;k<count;++k)out.push_back(values[n++]);
    }
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xy(58,60),~u64(0)});
    return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=95 || g.tags()!=3 || g.packets()!=1 || g.writes()!=93 || g.ad_writes()!=90 || g.reglist_writes()!=3
        || g.vertices()!=35 || g.primitives()!=14 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.blended_pixels()!=768
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(58,60) || g.registers()[0x18] || g.registers()[0x47]
        || g.registers()[0x42]!=0x98 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_alpha_test_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=95)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,10,root+0x200),~u64(0));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-13,data+160),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);
    return true;
}
bool verify_gif_alpha_test_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==95 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_alpha_test_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_alpha_test_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[230];std::snprintf(line,sizeof(line),"GIF ALPHA TEST DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF ALPHA TEST GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu blend=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_alpha_test_smoke(c,*g,*d);emit(context,ok ? "GIF ALPHA TEST SMOKE PASS":"GIF ALPHA TEST SMOKE FAIL");return ok;
}
TestStats gif_alpha_test_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    g->reset();check("GS reset disables TEST and keeps untested point writes",!g->registers()[0x47] && vertex(*g,0,0,0x12345678) && g->pixels()[0]==0x12345678);
    bool fields=true;for(unsigned cfg=0;cfg<0x4000;++cfg)fields &= ad(*g,0x47,cfg) && g->registers()[0x47]==cfg;
    for(unsigned bit=14;bit<64;++bit){g->reset();g->push(tag(),0xe);const auto before=state(*g);fields &= !g->push(u64(1)<<bit,0x47) && state(*g)==before && g->push(0x3fff,0x47);}
    check("All 16384 alpha TEST field values retain; DATE/DATM/depth/reserved bits reject atomically",fields);
    bool disabled=true;for(unsigned cfg=0;cfg<0x4000;cfg+=2)disabled &= paint(*g,0x00e0a040,0x80706050,cfg)==0x00e0a040 && g->registers()[0x47]==cfg;
    check("ATE off ignores every latent ATST/AREF/AFAIL combination without discarding it",disabled);
    const char* names[]={"NEVER","ALWAYS","LESS","LEQUAL","EQUAL","GEQUAL","GREATER","NOTEQUAL"};
    for(unsigned op=0;op<8;++op){
        bool ok=true;g->reset();
        for(unsigned a=0;a<256;++a)for(unsigned ref=0;ref<256;++ref){const u32 src=(a<<24)|0x00d0a040;const bool pass=accepts(op,a,ref);const auto count=g->pixel_writes();ok &= paint(*g,src,0x80706050,test(op,ref))==(pass ? src:0x80706050u) && g->pixel_writes()==count+(pass ? 2:1);}
        char name[130];std::snprintf(name,sizeof(name),"ATST %s checks all 65536 unsigned alpha/reference pairs and accepted-write counts",names[op]);check(name,ok);
    }
    bool fails=true;for(unsigned op=0;op<8;++op)for(unsigned fail=0;fail<4;++fail)for(unsigned a:{0u,1u,63u,64u,65u,127u,128u,129u,254u,255u})for(unsigned ref:{0u,1u,64u,128u,255u}){
        const u32 src=(a<<24)|0x00d0a040,dst=0x80706050;const bool pass=accepts(op,a,ref);const u32 expected=pass || fail==1 ? src:fail==3 ? (src&0xffffff)|(dst&0xff000000):dst;
        fails &= paint(*g,src,dst,test(op,ref,fail))==expected;
    }
    check("All four AFAIL modes use unsigned boundaries; RGB_ONLY preserves destination alpha",fails);
    bool blending=true;for(unsigned fail=0;fail<4;++fail)for(unsigned a:{0u,1u,63u,64u,65u,127u,128u}){
        g->reset();const u32 src=(a<<24)|0x00d0a040,dst=0x40706050;const bool pass=a>=64,write=pass || fail==1 || fail==3;u32 expected=write ? over(src,dst):dst;
        if(!pass && fail==3)expected=(expected&0xffffff)|(dst&0xff000000);
        blending &= paint(*g,src,dst,test(5,64,fail),true)==expected && g->blended_pixels()==unsigned(write);
    }
    check("Source alpha tests precede blending; KEEP/ZB_ONLY skip blend work and RGB_ONLY still blends",blending);
    bool masks=true;for(unsigned fail=0;fail<4;++fail)for(bool pass:{false,true})for(u32 mask:{0u,0xffffffffu,0x00ff00ffu,0xff00ff00u}){
        g->reset();const u32 src=0x40d0a040,dst=0x80706050;u32 expected=pass || fail==1 ? src:fail==3 ? 0x80d0a040:dst;expected=(dst&mask)|(expected&~mask);
        masks &= paint(*g,src,dst,test(pass ? 1:0,64,fail),false,mask)==expected;
    }
    check("FRAME masks compose with RGB_ONLY alpha preservation after the test",masks);
    bool shaded=true;for(unsigned prim:{9u,11u}){g->reset();GifGs plain;for(GifGs* out:{g.get(),&plain}){ad(*out,0,prim);if(out==g.get())ad(*out,0x47,test(5,64));vertex(*out,2,2,0x004080c0);vertex(*out,10,2,0x80c04080);if(prim==11)vertex(*out,2,10,0x8040c080);}
        unsigned count=0;for(unsigned n=0;n<4096;++n){const u32 p=plain.pixels()[n];const bool hit=p!=0xff000000 && (p>>24)>=64;shaded &= g->pixels()[n]==(hit ? p:0xff000000u);count+=hit;}shaded &= g->pixel_writes()==count;}
    check("IIP line/triangle interpolated source alpha is tested per sample, without changing RGBAQ",shaded);
    bool paths=true;for(unsigned prim:{0u,1u,2u,3u,4u,5u,6u,9u,10u,11u,12u,13u}){g->reset();GifGs plain;for(GifGs* out:{g.get(),&plain}){ad(*out,0,prim);if(out==g.get())ad(*out,0x47,test(0,0));vertex(*out,2,2,0x204080c0);vertex(*out,10,10,0x60c04080);vertex(*out,2,10,0x8040c080);vertex(*out,10,2,0xff808080);}
        paths &= !g->pixel_writes() && g->vertices()==plain.vertices() && g->primitives()==plain.primitives() && g->pending_vertices()==plain.pending_vertices();}
    check("Alpha rejection suppresses color for every primitive while assembly advances normally",paths);
    g->reset();ad(*g,0,11);vertex(*g,2,2,0x004080c0);vertex(*g,10,2,0x80c04080);const auto pending=g->pending_vertices();ad(*g,0x47,test(0,0));vertex(*g,2,10,0x8040c080);
    check("TEST changes retain cached vertices/colors and apply at primitive completion",pending==2 && !g->pending_vertices() && g->primitives()==1 && !g->pixel_writes());
    c.attach_gif(g);const auto retained=state(*g);c.reset();bool lifecycle=state(*g)==retained;g->reset();
    check("CPU reset retains TEST/device state; GS reset restores ATE off",lifecycle && !g->registers()[0x47] && !g->pixel_writes());
    ad(*g,0x47,test(0,0));ad(*g,1,color(0x80442211));g->push(tag(1,2,1),0x05);auto before=state(*g);bool atomic=!g->push(xy(2,2),7) && state(*g)==before && g->push(xy(2,2),0);
    check("REGLIST preflights both values before alpha-test geometry or counters change",atomic && !g->pixel_writes() && g->vertices()==1);
    g->reset();ad(*g,0,2);vertex(*g,2,2,0x80442211);g->push(tag(),0xe);before=state(*g);atomic=!g->push(0x4000,0x47) && state(*g)==before && g->push(test(0,0),0x47);vertex(*g,10,2,0x80442211);
    check("Invalid TEST leaves stream/cache/state intact for a corrected write and endpoint retry",atomic && g->primitives()==1 && !g->pixel_writes() && g->pending_vertices()==1);
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,0,2);vertex(*g,2,2,0x80442211);
    put(c,data,tag(3),0xe);put(c,data+16,test(0,0),0x47);put(c,data+32,xy(10,2),5);put(c,data+48,0x4000,0x47);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);const auto staged=full(c,*g,*d);
    atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+48,8,test(1,0));
    check("DMA failure rolls back TEST and rejected geometry; retry commits once",atomic && c.write(GifDma::chcr_address,4,0x101) && g->primitives()==1 && !g->pixel_writes() && g->registers()[0x47]==test(1,0));
    bool slots=true;for(bool accept:{false,true}){g->reset();c.reset();c.attach_gif(g);ad(*g,0x47,test(accept ? 1:0,0));ad(*g,1,color(0x80442211));g->push(tag(),5);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=u64(2*16)|(u64(3*16)<<32);c.GPR.r[2].UD[1]=0;c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);c.run(8);slots &= c.stop==Stop::Break && c.instructions==3 && !c.exception_count && g->pixel_writes()==unsigned(accept) && g->primitives()==1;}
    check("Guest SQ delay slots accept/reject through TEST without becoming CPU faults",slots);
    prepare_gif_alpha_test_smoke(c,g,d);c.run(1000);check("Nested alpha-test guest matches all 4096 independent band/alpha-feedback pixels",verify_gif_alpha_test_smoke(c,*g,*d));
    prepare_gif_alpha_test_smoke(c,g,d);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xy(58,60));
    check("Late nested-DMA failure rolls back all TEST bands and stack; corrected replay succeeds",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_alpha_test_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_alpha_test_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_alpha_test_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_alpha_test_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Alpha-test guest matches step/budgets 1..20 and zero/stopped device work",budgets && full(c,*g,*d)==expected);
    bool negative=verify_gif_alpha_test_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_alpha_test_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_alpha_test_smoke(c,*g,*d);c.attach_gif_dma(d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[44*64+10]^=0x1000000;negative &= !verify_gif_alpha_test_smoke(c,*g,*d);pixels[44*64+10]^=0x1000000;
    prepare_gif_alpha_test_smoke(c,g,d);c.write(data+11*16,8,test(5,0));c.run(1000);negative &= !verify_gif_alpha_test_smoke(c,*g,*d);check("Verifier rejects wrong work, missing DMA, altered alpha and changed TEST threshold",negative);
    return stats;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,sub2=root+0x300;
using Quad=std::array<u64,2>;
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr==16 ? 0:nr)<<60)|(pre ? u64(1)<<46:0)|(u64(prim)<<47);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
void put(Cpu& c,u32 at,u64 low,u64 high=~u64(0)){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool vertex(GifGs& g,unsigned x,unsigned y){return ad(g,5,xy(x,y));}
bool basic(GifGs& g){return vertex(g,2,2) && vertex(g,10,2) && vertex(g,2,10);}
bool small(const GifGs& g,u32 c){for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=(x>=2 && y>=2 && x+y<11 ? c:0xff000000))return false;return true;}
u32 reference(unsigned x,unsigned y){
    u32 c=0xff282018;
    // Closed-form coordinate inequalities for these three particular shapes;
    // independent of the renderer's edge walker, winding and vertex cache.
    if(x>=6 && y>=6 && x+y<35)c=0xff40c8e8;
    if(x>=22 && x<58 && y>=14 && y<38 && int(4*x)-int(6*y)>=5)c=0xffdf8840;
    if(x>=8 && x<48 && y>=42 && y<58 && int(10*y)-int(4*x)>385)c=0xffc068d8;
    if(x==56 && y==52)c=0xffe0f050;
    return c;
}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.pixel_writes(),g.checksum()};
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    return v;
}
std::vector<u64> full(const Cpu& c,const GifGs& g,const GifDma& d){
    auto v=state(g);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),c.instructions,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),u64(d.control()),u64(d.status()),u64(d.chcr()),u64(d.madr()),u64(d.qwc()),u64(d.tadr()),u64(d.asr0()),u64(d.asr1()),u64(d.stack_depth()),u64(d.peak_depth()),d.chains(),d.tags(),d.transfers(),d.qwords()})v.push_back(x);
    for(auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510
        || g.qwords()!=20 || g.tags()!=3 || g.packets()!=1 || g.writes()!=24 || g.ad_writes()!=9 || g.reglist_writes()!=15 || g.pre_updates()
        || g.vertices()!=12 || g.primitives()!=5 || g.pixel_writes()!=5125 || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(56,52)
        || g.registers()[0x18] || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_triangle_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    std::vector<Quad> packet={{tag(9,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {color(0xff282018),1},{xy(0,0),5},{xy(64,64),5},{3,0},{tag(3,4,1,false),0x5551}};
    const std::vector<u64> values={color(0xff40c8e8),xy(6,6),xy(30,6),xy(6,30),color(0xffdf8840),xy(58,38),xy(58,14),xy(22,14),
        color(0xffc068d8),xy(8,42),xy(48,58),xy(8,58)};
    for(unsigned n=0;n<values.size();n+=2)packet.push_back({values[n],values[n+1]});
    packet.push_back({tag(1,3,1),0x510});packet.push_back({0,color(0xffe0f050)});packet.push_back({xy(56,52),~u64(0)});
    if(packet.size()!=20)return false;
    for(unsigned n=0;n<20;++n)put(c,data+n*16,packet[n][0],packet[n][1]);
    put(c,root,dma_tag(5,10,root+0x200));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last));
    put(c,sub2,dma_tag(3,7,data+160));put(c,last,dma_tag(7,3));copy(c,last+16,data+272,3);
    return true;
}
bool verify_gif_triangle_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==20 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_triangle_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_triangle_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF TRIANGLE DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF TRIANGLE GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),
        static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_triangle_smoke(c,*g,*d);emit(context,ok ? "GIF TRIANGLE SMOKE PASS":"GIF TRIANGLE SMOKE FAIL");return ok;
}
TestStats gif_triangle_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    auto fresh=[&](){g->reset();return ad(*g,0,3) && ad(*g,1,0xffffffff);};
    bool modes=true;for(unsigned mode:{0u,1u,2u}){g->reset();if(!mode)modes &= ad(*g,0,3);else modes &= g->push(tag(1,1,mode==1 ? 0:1),0) && g->push(3,0);modes &= g->registers()[0]==3 && !g->pending_vertices();}
    check("PRIM triangle-list value 3 is accepted through A+D, direct PACKED and raw REGLIST",modes);

    fresh();bool assembly=vertex(*g,2,2) && g->pending_vertices()==1 && !g->pixel_writes() && vertex(*g,10,2) && g->pending_vertices()==2 && !g->pixel_writes();
    check("Triangle waits for three vertices then clears its pending list",assembly && vertex(*g,2,10) && !g->pending_vertices() && g->vertices()==3 && g->primitives()==1 && g->pixel_writes()==28 && small(*g,0xffffffff));

    bool winding=true;for(unsigned side=1;side<=16;++side){std::array<unsigned,3> order={0,1,2};do{fresh();const unsigned points[][2]={{4,4},{4+side,4},{4,4+side}};
        for(unsigned i:order)winding &= vertex(*g,points[i][0],points[i][1]);
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)winding &= g->pixels()[y*64+x]==(x>=4 && y>=4 && x+y<7+side ? 0xffffffffu:0xff000000u);
        winding &= g->pixel_writes()==side*(side-1)/2;}while(std::next_permutation(order.begin(),order.end()));}
    check("All six vertex orders and side lengths 1..16 match an independent right-triangle formula",winding);

    fresh();ad(*g,1,0xff0000aa);basic(*g);ad(*g,1,0xff00aa00);vertex(*g,10,2);vertex(*g,10,10);vertex(*g,2,10);bool shared=g->pixel_writes()==64;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)shared &= g->pixels()[y*64+x]==(x>=2 && x<10 && y>=2 && y<10 ? (x+y<11 ? 0xff0000aau:0xff00aa00u):0xff000000u);
    check("Adjacent triangles own a shared diagonal once with no cracks or double pixel writes",shared);

    fresh();vertex(*g,1,1);vertex(*g,2,1);vertex(*g,1,2);bool one=!g->pixel_writes();vertex(*g,2,1);vertex(*g,2,2);vertex(*g,1,2);
    check("Pixel-center edge ties exclude one half and include its one-pixel complement",one && g->pixel_writes()==1 && g->pixels()[65]==0xffffffff);

    fresh();ad(*g,1,0xff0000ff);vertex(*g,2,2);ad(*g,1,0xff00ff00);vertex(*g,10,2);ad(*g,1,0x80442211);vertex(*g,2,10);
    check("Flat triangles use current third-vertex RGBA including raw alpha",small(*g,0x80442211) && g->pixel_writes()==28);

    bool degenerate=true;for(const auto& pts:std::array<std::array<unsigned,6>,3>{{{{2,2,2,2,2,2}},{{1,1,5,5,9,9}},{{2,3,8,3,12,3}}}}){fresh();for(unsigned n=0;n<3;++n)vertex(*g,pts[n*2],pts[n*2+1]);degenerate &= g->vertices()==3 && g->primitives()==1 && !g->pending_vertices() && !g->pixel_writes();}
    check("Repeated, collinear and horizontal zero-area triangles assemble without drawing",degenerate);

    fresh();vertex(*g,100,100);vertex(*g,4095,100);vertex(*g,100,4095);
    check("Entirely off-target triangles are discarded before raster loops",!g->pixel_writes() && g->primitives()==1 && !g->pending_vertices());

    fresh();vertex(*g,0,0);vertex(*g,4095,0);vertex(*g,0,4095);bool huge=g->pixel_writes()==4096;for(auto p:g->pixels())huge &= p==0xffffffff;
    check("Extreme aligned XY values clip to at most 4096 pixel writes without overflow",huge);

    fresh();ad(*g,0x18,u64(2*16)|(u64(16)<<32));vertex(*g,0,0);vertex(*g,8,0);vertex(*g,0,8);bool offset=g->pixel_writes()==10;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)offset &= g->pixels()[y*64+x]==(x+y<4 ? 0xffffffffu:0xff000000u);
    check("XYOFFSET is applied before clipping and can move vertices into negative coordinates",offset);

    fresh();ad(*g,0x40,u64(3)|(u64(8)<<16)|(u64(4)<<32)|(u64(10)<<48));vertex(*g,0,0);vertex(*g,4095,0);vertex(*g,0,4095);bool scissor=g->pixel_writes()==42;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)scissor &= g->pixels()[y*64+x]==(x>=3 && x<=8 && y>=4 && y<=10 ? 0xffffffffu:0xff000000u);
    check("Inclusive SCISSOR bounds restrict triangle coverage at both ends",scissor);

    fresh();ad(*g,0x4c,(u64(0xffff0000)<<32)|0x10000);basic(*g);bool mask=small(*g,0xff00ffff);fresh();ad(*g,0x4c,(u64(0xffffffff)<<32)|0x10000);basic(*g);
    check("FRAME mask composes triangle color with destination bits even for a fully masked draw",mask && small(*g,0xff000000) && g->pixel_writes()==28);

    fresh();ad(*g,0x40,u64(8)|(u64(3)<<16)|(u64(4)<<32)|(u64(10)<<48));basic(*g);
    check("Reversed scissor still consumes all triangle vertices but writes no pixels",!g->pixel_writes() && g->primitives()==1 && !g->pending_vertices());

    fresh();basic(*g);basic(*g);
    check("Six successive vertices form two independent triangles rather than a strip or fan",g->vertices()==6 && g->primitives()==2 && g->pixel_writes()==56 && !g->pending_vertices() && small(*g,0xffffffff));

    fresh();vertex(*g,2,2);vertex(*g,10,2);bool prim=ad(*g,0,3) && !g->pending_vertices();prim &= basic(*g) && g->primitives()==1;vertex(*g,2,2);vertex(*g,10,2);prim &= ad(*g,0,6) && !g->pending_vertices();vertex(*g,2,2);prim &= ad(*g,0,0) && !g->pending_vertices();
    check("PRIM writes clear one or two pending vertices on same-mode and point/sprite transitions",prim);

    fresh();vertex(*g,2,2);vertex(*g,10,2);const auto pending=state(*g);c.reset();bool reset=state(*g)==pending && g->pending_vertices()==2;reset &= vertex(*g,2,10) && small(*g,0xffffffff);g->reset();
    check("CPU reset retains two pending vertices while explicit device reset clears them",reset && !g->pending_vertices() && !g->vertices() && !g->pixel_writes());

    fresh();vertex(*g,2,2);vertex(*g,10,2);g->push(tag(),0xe);const auto before=state(*g);bool invalid=!g->push(u64(1)<<32,5) && state(*g)==before && !g->push(1,5) && state(*g)==before;
    check("Bad third-vertex Z/subpixel data preserves both accepted vertices for retry",invalid && g->push(xy(2,10),5) && small(*g,0xffffffff) && g->pixel_writes()==28);

    fresh();vertex(*g,2,2);vertex(*g,10,2);g->push(tag(1,2,1),0x05);const auto pair=state(*g);bool atomic=!g->push(xy(2,10),7) && state(*g)==pair;
    check("REGLIST rejects invalid second value before the first half can complete a triangle",atomic && g->push(xy(2,10),0) && small(*g,0xffffffff) && g->pixel_writes()==28 && !g->pending_vertices());

    fresh();vertex(*g,2,2);vertex(*g,10,2);bool pre=g->push(tag(0,1,0,true,true,3),5) && g->pending_vertices()==2 && !g->pre_updates();pre &= vertex(*g,2,10) && g->pixel_writes()==28;
    vertex(*g,2,2);vertex(*g,10,2);pre &= g->push(tag(1,1,0,true,true,3),5) && !g->pending_vertices() && g->push(u64(2*16)|(u64(2*16)<<32),0) && g->pending_vertices()==1 && g->pre_updates()==1;
    check("PACKED PRE supports triangle mode, clears pending state only on a nonempty tag",pre);

    bool flags=true;for(u64 bad:{u64(1),u64(2),u64(4),u64(5),u64(7),u64(3|0x40),u64(3|16),u64(3|0x200)}){fresh();vertex(*g,2,2);vertex(*g,10,2);g->push(tag(),0xe);auto s=state(*g);flags &= !g->push(bad,0) && state(*g)==s;}
    check("Lines/strips/fans and texture/blend/context bits remain explicitly unsupported",flags);

    prepare_gif_triangle_smoke(c,g,d);c.run(1000);
    check("Nested DMA guest draws the full independent three-triangle reference image",verify_gif_triangle_smoke(c,*g,*d));

    prepare_gif_triangle_smoke(c,g,d);u64 point=0;c.read(last+48,8,point);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);auto transaction=full(c,*g,*d);
    atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==transaction;c.write(last+48,8,point);
    check("Late bad DMA payload rolls back earlier triangles and controller stack before retry",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g) && d->qwords()==20);

    prepare_gif_triangle_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_triangle_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_triangle_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_triangle_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();
    check("Triangle guest matches public step/budgets 1..20 and zero/stopped device work",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_triangle_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_triangle_smoke(c,*g,*d);++c.instructions;c.GPR.r[7].UD[0]=16;negative &= !verify_gif_triangle_smoke(c,*g,*d);c.GPR.r[7].UD[0]=0;c.attach_gif_dma({});negative &= !verify_gif_triangle_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[0]^=1;negative &= !verify_gif_triangle_smoke(c,*g,*d);pixels[0]^=1;
    check("Triangle verifier rejects wrong CPU work, stack readback, attachment and image",negative && verify_gif_triangle_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

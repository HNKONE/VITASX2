// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,sub2=root+0x300;
constexpr u32 blue=0xffff0000,red=0xff0000ff,green=0xff00ff00;
using Quad=std::array<u64,2>;
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr==16 ? 0:nr)<<60)|(pre ? u64(1)<<46:0)|(u64(prim)<<47);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
void put(Cpu& c,u32 at,u64 low,u64 high=~u64(0)){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool vertex(GifGs& g,unsigned x,unsigned y,u32 rgba){return ad(g,1,color(rgba)) && ad(g,5,xy(x,y));}
bool basis_vertices(GifGs& g){return vertex(g,0,0,blue) && vertex(g,8,0,red) && vertex(g,0,8,green);}
u32 basis(unsigned x,unsigned y){return 0xff000000u | (255*(2*x+1)/16) | ((255*(2*y+1)/16)<<8) | ((255*(14-2*x-2*y)/16)<<16);}
bool basis_image(const GifGs& g){for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=(x+y<7 ? basis(x,y):0xff000000))return false;return true;}
u32 mix(unsigned a,unsigned b,unsigned c,unsigned denominator,u32 ca,u32 cb,u32 cc){
    u32 rgba=0;for(unsigned shift=0;shift<32;shift+=8)rgba|=u32((u64(a)*((ca>>shift)&255)+u64(b)*((cb>>shift)&255)+u64(c)*((cc>>shift)&255))/denominator)<<shift;return rgba;
}
u32 reference(unsigned x,unsigned y){
    // Closed-form barycentrics for three fixed shapes; no renderer edge walk.
    u32 c=0xff282018;
    if(x>=6 && y>=6 && x+y<35)c=mix(70-2*x-2*y,2*x-11,2*y-11,48,0xff2040f0,0xff40e0f0,0xff60e030);
    if(x>=22 && x<58 && y>=14 && y<38 && int(4*x)-int(6*y)>=5)c=mix(6*y-81,4*x-6*y-5,230-4*x,144,0xffe06040,0xffe0c040,0xffc040c0);
    if(x>=8 && x<48 && y>=42 && y<58 && int(10*y)-int(4*x)>385)c=mix(575-10*y,4*x-30,10*y-4*x-385,160,0xffc060d8,0xffe08048,0xff60c0e8);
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
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=23 || g.tags()!=3 || g.packets()!=1 || g.writes()!=30 || g.ad_writes()!=9 || g.reglist_writes()!=21 || g.vertices()!=12 || g.primitives()!=5 || g.pixel_writes()!=5125
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(56,52) || g.registers()[0x18] || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_gouraud_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_triangle_smoke(c,g,d))return false;
    std::vector<Quad> packet={{tag(9,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {color(0xff282018),1},{xy(0,0),5},{xy(64,64),5},{11,0},{tag(3,6,1,false),0x515151}};
    const std::vector<u64> values={color(0xff2040f0),xy(6,6),color(0xff40e0f0),xy(30,6),color(0xff60e030),xy(6,30),
        color(0xffe06040),xy(58,38),color(0xffe0c040),xy(58,14),color(0xffc040c0),xy(22,14),
        color(0xffc060d8),xy(8,42),color(0xffe08048),xy(48,58),color(0xff60c0e8),xy(8,58)};
    for(unsigned n=0;n<values.size();n+=2)packet.push_back({values[n],values[n+1]});
    packet.push_back({tag(1,3,1),0x510});packet.push_back({0,color(0xffe0f050)});packet.push_back({xy(56,52),~u64(0)});
    if(packet.size()!=23)return false;
    for(unsigned n=0;n<23;++n)put(c,data+n*16,packet[n][0],packet[n][1]);
    put(c,root,dma_tag(5,10,root+0x200));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last));
    put(c,sub2,dma_tag(3,10,data+160));put(c,last,dma_tag(7,3));copy(c,last+16,data+320,3);
    return true;
}
bool verify_gif_gouraud_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==23 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_gouraud_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_gouraud_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF GOURAUD DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF GOURAUD GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),
        static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_gouraud_smoke(c,*g,*d);emit(context,ok ? "GIF GOURAUD SMOKE PASS":"GIF GOURAUD SMOKE FAIL");return ok;
}
TestStats gif_gouraud_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    auto fresh=[&](){g->reset();return ad(*g,0,11);};
    bool modes=true;for(unsigned mode=0;mode<4;++mode){g->reset();if(!mode)modes &= ad(*g,0,11);else if(mode<3)modes &= g->push(tag(1,1,mode==1 ? 0:1),0) && g->push(11,0);else modes &= g->push(tag(1,1,0,true,true,11),0xf) && g->push(0,0);modes &= g->registers()[0]==11;}
    check("Triangle IIP bit is accepted through A+D, direct PACKED, REGLIST and PRE",modes);

    fresh();basis_vertices(*g);check("RGB barycentric gradient matches independent pixel-center channel formulas",g->pixel_writes()==28 && basis_image(*g) && g->registers()[1]==color(green));

    bool winding=true;std::array<unsigned,3> order={0,1,2};const unsigned pts[][2]={{0,0},{8,0},{0,8}};const u32 cols[]={blue,red,green};
    do{fresh();for(unsigned i:order)winding &= vertex(*g,pts[i][0],pts[i][1],cols[i]);winding &= basis_image(*g) && g->pixel_writes()==28;}while(std::next_permutation(order.begin(),order.end()));
    check("All six vertex orders keep each color attached to its position after winding normalization",winding);

    bool uniform=true;for(u32 rgba:{0u,0xffffffffu,0x80442211u,0x01020304u}){GifGs flat;ad(flat,0,3);fresh();for(unsigned n=0;n<3;++n){vertex(flat,pts[n][0],pts[n][1],rgba);vertex(*g,pts[n][0],pts[n][1],rgba);}uniform &= g->pixels()==flat.pixels() && g->pixel_writes()==flat.pixel_writes();}
    check("Uniform RGBA including zero/partial alpha is identical to the retained flat path",uniform);

    fresh();ad(*g,1,(u64(0xdeadbeef)<<32)|blue);ad(*g,5,xy(0,0));ad(*g,1,(u64(0x01234567)<<32)|red);ad(*g,5,xy(8,0));ad(*g,1,(u64(0x89abcdef)<<32)|green);ad(*g,5,xy(0,8));
    check("Vertex colors are captured at XYZ2, Q is ignored, and shading does not mutate RGBAQ",basis_image(*g) && g->registers()[1]==((u64(0x89abcdef)<<32)|green));

    bool channels=true;for(unsigned shift=0;shift<32;shift+=8)for(unsigned value=0;value<256;++value){fresh();const u32 mask=0xffu<<shift,common=0x12345678u&~mask;
        vertex(*g,0,0,common|(value<<shift));vertex(*g,8,0,common|((255-value)<<shift));vertex(*g,0,8,common|((value^0x55)<<shift));
        const u32 expected=common|(((8*value+3*(255-value)+5*(value^0x55))/16)<<shift);channels &= g->pixels()[2*64+1]==expected;}
    check("All 256 channel values in each RGBA lane match separate fixed-coordinate weights",channels);

    fresh();vertex(*g,0,0,0x00ffffff);vertex(*g,8,0,0x80ffffff);vertex(*g,0,8,0xffffffff);
    check("Alpha is interpolated raw without blending or GS alpha scaling",g->pixels()[0]==0x17ffffff && g->pixels()[65]==0x47ffffff);

    fresh();vertex(*g,0,0,0xff000001);vertex(*g,8,0,0xff000002);vertex(*g,0,8,0xff000003);
    check("Fractional channels use explicit floor rather than nearest rounding",g->pixels()[6]==0xff000001);

    fresh();basis_vertices(*g);bool coverage=true;for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)coverage &= (g->pixels()[y*64+x]!=0xff000000)==(x+y<7);
    check("Enabling IIP changes color but preserves the existing triangle coverage",coverage && g->vertices()==3 && g->primitives()==1 && !g->pending_vertices());

    fresh();vertex(*g,0,0,0xff000000);vertex(*g,8,0,0xff000080);vertex(*g,0,8,0xff008000);vertex(*g,8,0,0xff000080);vertex(*g,8,8,0xff008080);vertex(*g,0,8,0xff008000);bool edges=g->pixel_writes()==64;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)edges &= g->pixels()[y*64+x]==(x<8 && y<8 ? 0xff000000u|(16*x+8)|((16*y+8)<<8):0xff000000u);
    check("Adjacent gradients share one continuous color plane with no cracks or double writes",edges);

    fresh();ad(*g,0x40,u64(1)|(u64(4)<<16)|(u64(2)<<32)|(u64(5)<<48));basis_vertices(*g);bool scissor=true;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)scissor &= g->pixels()[y*64+x]==(x>=1 && x<=4 && y>=2 && y<=5 && x+y<7 ? basis(x,y):0xff000000u);
    check("SCISSOR clips the gradient without rescaling its interpolation plane",scissor);

    fresh();ad(*g,0x18,u64(2*16)|(u64(16)<<32));basis_vertices(*g);bool offset=g->pixel_writes()==10;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)offset &= g->pixels()[y*64+x]==(x+y<4 ? basis(x+2,y+1):0xff000000u);
    check("XYOFFSET and negative-coordinate clipping retain original vertex weights",offset);

    fresh();vertex(*g,0,0,blue);vertex(*g,4095,0,red);vertex(*g,0,4095,green);const u32 huge=0xff000000u|(255*127/8190)|((255*127/8190)<<8)|((255*(8190-254)/8190)<<16);
    check("Extreme integer triangles use bounded coverage and wide products without overflow",g->pixel_writes()==4096 && g->pixels()[63*64+63]==huge);

    fresh();ad(*g,0x4c,(u64(0xffff0000)<<32)|0x10000);basis_vertices(*g);bool mask=true;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)mask &= g->pixels()[y*64+x]==(x+y<7 ? 0xff000000u|(basis(x,y)&0xffff):0xff000000u);
    check("FRAME mask composes interpolated channels with destination bits",mask && g->registers()[1]==color(green));

    fresh();vertex(*g,0,0,red);vertex(*g,8,0,green);ad(*g,0,3);vertex(*g,0,0,red);vertex(*g,8,0,green);vertex(*g,0,8,blue);bool flat=true;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)flat &= g->pixels()[y*64+x]==(x+y<7 ? blue:0xff000000u);
    check("Switching back to flat PRIM resets pending colors and retains last-vertex color policy",flat && g->pixel_writes()==28);

    fresh();vertex(*g,0,0,blue);vertex(*g,8,0,red);ad(*g,1,color(green));bool pre=g->push(tag(0,1,0,true,true,11),5) && g->pending_vertices()==2 && ad(*g,5,xy(0,8)) && basis_image(*g);
    vertex(*g,0,0,blue);vertex(*g,8,0,red);ad(*g,1,color(blue));pre &= g->push(tag(1,1,0,true,true,11),5) && !g->pending_vertices() && g->push(0,0);vertex(*g,8,0,red);vertex(*g,0,8,green);
    check("Zero/nonempty PRE obeys cached-color lifecycle for IIP triangles",pre && basis_image(*g) && g->pre_updates()==1 && g->pixel_writes()==56);

    fresh();vertex(*g,0,0,blue);vertex(*g,8,0,red);c.reset();ad(*g,1,color(green));g->push(tag(),0xe);const auto waiting=state(*g);bool retry=!g->push(u64(1)<<32,5) && state(*g)==waiting;
    check("CPU reset and rejected third XYZ2 retain both cached vertex colors for retry",retry && g->push(xy(0,8),5) && basis_image(*g));

    fresh();vertex(*g,0,0,blue);vertex(*g,8,0,red);ad(*g,1,color(green));g->push(tag(1,2,1),0x05);const auto pair=state(*g);bool atomic=!g->push(xy(0,8),7) && state(*g)==pair;
    check("REGLIST second-half failure cannot commit a first-half interpolated draw",atomic && g->push(xy(0,8),0) && basis_image(*g));

    fresh();vertex(*g,0,0,blue);vertex(*g,8,0,red);ad(*g,1,color(green));c.reset();c.attach_gif(g);c.attach_gif_dma(d);d->reset();put(c,data,tag(),0xe);put(c,data+16,u64(1)<<32,5);
    c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,2);c.write(GifDma::ctrl_address,4,1);const auto staged=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;put(c,data+16,xy(0,8),5);
    check("DMA copy/retry preserves a previously committed two-color vertex prefix",atomic && c.write(GifDma::chcr_address,4,0x101) && basis_image(*g) && d->qwords()==2);

    bool flags=true;for(u64 bad:{u64(8),u64(14),u64(11|16),u64(11|0x80),u64(11|0x200)}){fresh();vertex(*g,0,0,blue);vertex(*g,8,0,red);ad(*g,1,color(green));g->push(tag(),0xe);auto s=state(*g);flags &= !g->push(bad,0) && state(*g)==s && g->push(xy(0,8),5) && basis_image(*g);}
    check("IIP on points/sprites and texture/antialias/context attributes still reject before effects",flags);

    prepare_gif_gouraud_smoke(c,g,d);c.run(1000);check("Nested DMA Gouraud guest matches every independent reference pixel and counter",verify_gif_gouraud_smoke(c,*g,*d));

    prepare_gif_gouraud_smoke(c,g,d);u64 point=0;c.read(last+48,8,point);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);auto transaction=full(c,*g,*d);
    atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==transaction;c.write(last+48,8,point);
    check("Late nested-DMA failure rolls back all shaded pixels and stack before retry",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g) && d->qwords()==23);

    prepare_gif_gouraud_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_gouraud_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_gouraud_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_gouraud_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Gouraud guest matches public step/budgets and zero/stopped device work",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_gouraud_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_gouraud_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_gouraud_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[6*64+6]^=1;negative &= !verify_gif_gouraud_smoke(c,*g,*d);pixels[6*64+6]^=1;
    prepare_gif_gouraud_smoke(c,g,d);c.write(data+176,8,color(0xff00ffff));c.run(1000);negative &= !verify_gif_gouraud_smoke(c,*g,*d);prepare_gif_gouraud_smoke(c,g,d);c.run(1000);
    check("Gouraud verifier rejects wrong work/attachment, changed pixel and wrong input vertex color",negative && verify_gif_gouraud_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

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
struct Vertex{unsigned x,y;u32 z;};
u64 xyz(unsigned x,unsigned y,u32 z=0){return u64(x*16)|(u64(y*16)<<16)|(u64(z)<<32);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true){return loops|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return count|(u64(id)<<28)|(u64(addr)<<32);}
u64 test(unsigned mode,bool enable=true){return (enable ? 0x10000:0)|(u64(mode)<<17);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool kick(GifGs& g,unsigned x,unsigned y,u32 z,unsigned wire=0,bool skip=false){
    if(wire==1 || wire==4)return g.push(tag(),wire==4 ? 0xd:5) && g.push(u64(x*16)|(u64(y*16)<<32),u64(z)|(skip ? u64(1)<<47:0));
    if(wire==2 || wire==5)return g.push(tag(1,1,1),skip || wire==5 ? 0xd:5) && g.push(xyz(x,y,z),~u64(0));
    return ad(g,skip || wire==3 ? 0xd:5,xyz(x,y,z));
}
bool vertex(GifGs& g,unsigned x,unsigned y,u32 z,u32 rgba){return ad(g,1,color(rgba)) && kick(g,x,y,z);}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
bool accepts(unsigned op,u32 a,u32 b){constexpr unsigned masks[]={0,7,6,4};return (masks[op]>>(a<b ? 0:a==b ? 1:2))&1;}
bool alpha_accepts(unsigned op,unsigned a,unsigned ref){constexpr unsigned masks[]={0,7,1,3,2,6,4,5};return (masks[op]>>(a<ref ? 0:a==ref ? 1:2))&1;}
bool paint(GifGs& g,u32 z,u32 old,u64 cfg,bool zmask=false,u32 src=0x40e0a040,u32 dst=0x805080b0,u32 mask=0,bool abe=false,bool pabe=false,bool fba=false){
    return ad(g,0x47,test(1)) && ad(g,0x4e,2) && ad(g,0x49,0) && ad(g,0x4a,0) && ad(g,0x4c,0x10000) && ad(g,0,0) && vertex(g,0,0,old,dst)
        && ad(g,0x47,cfg) && ad(g,0x4e,2|(zmask ? u64(1)<<32:0)) && ad(g,0x49,pabe) && ad(g,0x4a,fba) && ad(g,0x4c,(u64(mask)<<32)|0x10000)
        && ad(g,0,abe ? 0x40:0) && vertex(g,0,0,z,src);
}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.blended_pixels(),g.depth_writes()};
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    for(auto x:g.depth())v.push_back(x);
    return v;
}
std::vector<u64> full(const Cpu& c,const GifGs& g,const GifDma& d){
    auto v=state(g);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),c.instructions,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),u64(d.control()),u64(d.status()),u64(d.chcr()),u64(d.madr()),u64(d.qwc()),u64(d.tadr()),u64(d.asr0()),u64(d.asr1()),u64(d.stack_depth()),u64(d.peak_depth()),d.chains(),d.tags(),d.transfers(),d.qwords()})v.push_back(x);
    for(auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;
}
// Coordinate-derived coverage, depth planes and RGBA weights, independent of
// production edge equations and vertex caches. Return both target words.
std::array<u32,2> reference(unsigned x,unsigned y){
    u32 c=0xff282018,z=0;
    if(x>=6 && x<58 && y>=6 && y<52){c=0xff4060b0;z=100;}
    if(x>=8 && x<56 && y>=10 && y<50 && 5*x+6*y<=334){const u32 a=(720+(2*x-15)*25)/12;if(a>z){c=0xff3040e0;z=a;}}
    if(x>=8 && x<56 && y>=18 && y<50 && int(3*y)-int(2*x)>=38){
        const u32 b=(3360-(2*x-15)*25)/12;
        if(b>z){const unsigned w[]={297-6*y,4*x-30,6*y-4*x-75};const u32 colors[]={0x8050d8f0,0x80e0c040,0x8040a0e0};c=0;
            for(unsigned sh=0;sh<32;sh+=8){unsigned sum=0;for(unsigned n=0;n<3;++n)sum+=w[n]*((colors[n]>>sh)&255);c|=(sum/192)<<sh;}z=b;}
    }
    if(x>=20 && x<44 && y>=24 && y<42)z=400; // ZB_ONLY, then occluded color at 350.
    if(y==56 && x>=7 && x<58){const unsigned n=x-6;c=0;for(unsigned sh=0;sh<32;sh+=8)c|=(((52-n)*((0xff40e080u>>sh)&255)+n*((0xffe08040u>>sh)&255))/52)<<sh;z=u32(u64(n)*0xffffffffu/52);}
    if(x==60 && y==60){c=0xffe0f050;z=0xffffffff;}
    return {c,z};
}
std::vector<Quad> packet(){
    std::vector<Quad> v={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{test(1),0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},
        {6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},
        {test(3),0x47},{color(0xff4060b0),1},{xyz(6,6,500),5},{xyz(58,52,100),5},
        {3,0},{color(0xff3040e0),1},{xyz(8,10,60),5},{xyz(56,10,260),5},{xyz(8,50,60),5},
        {11,0},{color(0x8050d8f0),1},{xyz(8,18,280),5},{color(0x80e0c040),1},{xyz(56,50,80),5},{color(0x8040a0e0),1},{xyz(8,50,280),5},
        {test(3)|0x2001,0x47},{6,0},{color(0x80ffffff),1},{xyz(20,24,777),5},{xyz(44,42,400),5},
        {test(3),0x47},{color(0xff00ff00),1},{xyz(20,24),5},{xyz(44,42,350),5},
        {9,0},{color(0xff40e080),1},{xyz(6,56),5},{color(0xffe08040),1},{xyz(58,56,0xffffffff),5}};
    std::vector<Quad> out={{tag(unsigned(v.size()),1,0,false),0xe}};for(auto q:v)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=47 || g.tags()!=2 || g.packets()!=1 || g.writes()!=46 || g.ad_writes()!=43 || g.reglist_writes()!=3
        || g.vertices()!=17 || g.primitives()!=8 || g.skipped_primitives() || g.pixel_writes()!=7901 || g.depth_writes()!=8333 || g.blended_pixels()
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[0x18] || g.registers()[0x47]!=test(3)
        || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1])return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_depth_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=47)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_depth_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==47 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_depth_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_depth_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[250];std::snprintf(line,sizeof(line),"GIF DEPTH DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF DEPTH GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_depth_smoke(c,*g,*d);emit(context,ok ? "GIF DEPTH SMOKE PASS":"GIF DEPTH SMOKE FAIL");return ok;
}
TestStats gif_depth_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    g->reset();check("Reset clears the isolated 32-bit depth target/counter and masks writes at fixed ZBP=2",std::all_of(g->depth().begin(),g->depth().end(),[](u32 z){return z==0;}) && !g->depth_writes() && g->registers()[0x4e]==((u64(1)<<32)|2));
    bool fields=true;for(unsigned cfg=0;cfg<0x80000;++cfg)fields &= ad(*g,0x47,cfg) && g->registers()[0x47]==cfg;
    for(unsigned bit=19;bit<64;++bit){g->reset();g->push(tag(),0xe);const auto before=state(*g);fields &= !g->push(u64(1)<<bit,0x47) && state(*g)==before && g->push(0x7ffff,0x47);}
    check("All 524288 TEST combinations retain; all remaining reserved bits reject atomically",fields);
    fields=true;for(u64 value:{u64(2),(u64(1)<<32)|2})fields &= ad(*g,0x4e,value) && g->registers()[0x4e]==value;
    for(unsigned bp=0;bp<512;++bp)if(bp!=2){g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(bp,0x4e) && state(*g)==before;}
    for(unsigned bit=0;bit<64;++bit)if(bit!=1 && bit!=32){g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(u64(2)|(u64(1)<<bit),0x4e) && state(*g)==before;}
    g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(2,0x4f) && state(*g)==before;
    check("ZBUF accepts only ZBP=2/PSMZ32/ZMSK; other bases, formats, context two and padding reject",fields);
    bool wires=true;for(unsigned wire=0;wire<6;++wire)for(unsigned bit=0;bit<32;++bit){g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);const u32 z=u32(1)<<bit;wires &= kick(*g,2,3,z,wire) && g->registers()[5]==xyz(2,3,z) && g->depth_writes()==unsigned(wire<3) && g->depth()[3*64+2]==(wire<3 ? z:0);}
    check("Every Z bit reaches the canonical XYZ latch through A+D/PACKED/REGLIST XYZ2/XYZ3",wires);
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);kick(*g,0,0,0x8000);const auto written=g->depth_writes();kick(*g,1,0,0xffffffff,1,true);
    check("Raw Z bit 15 is data, while packed ADC suppresses a full-width Z kick without losing its latch",written==1 && g->depth()[0]==0x8000 && g->depth_writes()==1 && !g->depth()[1] && g->registers()[5]==xyz(1,0,0xffffffff) && g->skipped_primitives()==1);
    const char* names[]={"NEVER","ALWAYS","GEQUAL","GREATER"};
    for(unsigned op=0;op<4;++op){bool ok=true;g->reset();for(u32 z=0;z<256;++z)for(u32 old=0;old<256;++old){const bool pass=accepts(op,z,old);const auto dw=g->depth_writes(),cw=g->pixel_writes();ok &= paint(*g,z,old,test(op)) && g->depth()[0]==(pass ? z:old) && g->pixels()[0]==(pass ? 0x40e0a040u:0x805080b0u) && g->depth_writes()==dw+1+pass && g->pixel_writes()==cw+1+pass;}
        char name[130];std::snprintf(name,sizeof(name),"ZTST %s checks all 65536 low-byte depth pairs against a relation truth table",names[op]);check(name,ok);}
    bool limits=true;const u32 values[]={0,1,255,256,65535,65536,0x7ffffffe,0x7fffffff,0x80000000,0x80000001,0xfffffffe,0xffffffff};
    for(unsigned op=0;op<4;++op)for(u32 z:values)for(u32 old:values){g->reset();const bool pass=accepts(op,z,old);limits &= paint(*g,z,old,test(op)) && g->depth()[0]==(pass ? z:old) && g->depth_writes()==unsigned(1+pass);}
    check("Depth comparisons preserve unsigned 32-bit order across bit 31, equality and UINT_MAX",limits);
    bool disabled=true;for(unsigned op=0;op<4;++op)for(bool masked:{false,true})for(u32 z:values){g->reset();disabled &= paint(*g,z,0x80000000,test(op,false),masked) && g->depth()[0]==0x80000000 && g->depth_writes()==1 && g->pixels()[0]==0x40e0a040;}
    check("ZTE off ignores every ZTST and disables depth writes independently of ZMSK",disabled);
    bool masks=true;for(unsigned op=0;op<4;++op)for(u32 z:values){g->reset();const bool pass=accepts(op,z,0x80000000);masks &= paint(*g,z,0x80000000,test(op),true) && g->depth()[0]==0x80000000 && g->depth_writes()==1 && g->pixels()[0]==(pass ? 0x40e0a040u:0x805080b0u);}
    check("ZMSK suppresses depth updates but retains depth comparison and its color rejection",masks);
    bool fail_modes=true;for(unsigned atst=0;atst<8;++atst)for(unsigned fail=0;fail<4;++fail)for(unsigned a:{0u,63u,64u,127u,128u,255u})for(unsigned mode=0;mode<4;++mode)for(bool masked:{false,true}){
        g->reset();const u32 src=(a<<24)|0x00e0a040,dst=0x805080b0;const bool sp=alpha_accepts(atst,a,64),zp=accepts(mode,200,100),cw=zp && (sp || fail==1 || fail==3),zw=zp && !masked && (sp || fail==2);u32 out=cw ? src:dst;if(cw && !sp && fail==3)out=(out&0xffffff)|(dst&0xff000000);
        fail_modes &= paint(*g,200,100,test(mode)|1|(atst<<1)|(64<<4)|(fail<<12),masked,src,dst) && g->pixels()[0]==out && g->depth()[0]==(zw ? 200u:100u) && g->pixel_writes()==unsigned(1+cw) && g->depth_writes()==unsigned(1+zw);
    }
    check("ATST/AFAIL independently select color and depth; ZB_ONLY now updates only Z",fail_modes);
    bool date=true;for(unsigned fail=0;fail<4;++fail)for(unsigned da:{0u,127u,128u,255u})for(unsigned datm=0;datm<2;++datm){g->reset();const u32 dst=(da<<24)|0x005080b0;const bool pass=(da>=128)==bool(datm);const bool cw=pass && (fail==1 || fail==3),zw=pass && fail==2;
        date &= paint(*g,200,100,test(3)|0x4001|(datm<<15)|(fail<<12),false,0x40e0a040,dst) && g->depth()[0]==(zw ? 200u:100u) && g->pixel_writes()==unsigned(1+cw) && g->depth_writes()==unsigned(1+zw);}
    check("DATE rejection suppresses both targets, including an otherwise legal ZB_ONLY update",date);
    bool independent_masks=true;for(u32 mask:{0u,0xffffffffu,0xff000000u,0xffffffu,0x55555555u})for(bool zm:{false,true}){g->reset();independent_masks &= paint(*g,200,100,test(3),zm,0x40e0a040,0x805080b0,mask) && g->pixels()[0]==((0x805080b0u&mask)|(0x40e0a040u&~mask)) && g->depth()[0]==(zm ? 100u:200u) && g->depth_writes()==unsigned(zm ? 1:2);}
    check("FRAME masks affect color only; independent ZMSK controls depth updates",independent_masks);
    bool stages=true;for(bool abe:{false,true})for(bool pabe:{false,true})for(bool fba:{false,true})for(u32 z:{50u,200u}){g->reset();const bool pass=z>100,work=pass && abe && !pabe;stages &= paint(*g,z,100,test(3),false,0x40e0a040,0x805080b0,0,abe,pabe,fba) && g->depth()[0]==(pass ? z:100) && g->depth_writes()==unsigned(1+pass) && g->blended_pixels()==unsigned(work) && (g->pixels()[0]>>24)==(pass ? (fba ? 0xc0u:0x40u):0x80u);}
    check("Depth rejection skips blending/FBA; accepted depth is independent of ABE/PABE/FBA",stages);
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,6);kick(*g,8,8,0xffffffff);kick(*g,2,2,77);bool sprite=g->depth_writes()==36;for(unsigned y=2;y<8;++y)for(unsigned x=2;x<8;++x)sprite &= g->depth()[y*64+x]==77;
    check("Sprites use the completing vertex Z, with reversed endpoints and half-open bounds",sprite);
    bool triangles=true;const std::array<std::array<unsigned,3>,6> orders={{{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}}};const Vertex verts[]={{0,0,0xffffffff},{8,0,0},{0,8,0x80000000}};
    for(unsigned prim:{3u,11u})for(auto order:orders){g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,prim);for(unsigned n:order)vertex(*g,verts[n].x,verts[n].y,verts[n].z,0x40705030);
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){const bool hit=x+y<=6;const u32 expected=hit ? u32((u64(14-2*x-2*y)*0xffffffffu+u64(2*y+1)*0x80000000u)/16):0;triangles &= g->depth()[y*64+x]==expected;}
        triangles &= g->depth_writes()==28;}
    check("Flat/IIP triangles interpolate Z independently of color, including all windings and full-width weights",triangles);
    bool lines=true;for(unsigned prim:{1u,9u})for(unsigned major=0;major<2;++major)for(int sx:{-1,1})for(int sy:{-1,1}){g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,prim);vertex(*g,20,20,0xffffffff,0x40705030);vertex(*g,unsigned(20+sx*(major ? 4:8)),unsigned(20+sy*(major ? 8:4)),0,0x40705030);
        for(unsigned n=0;n<8;++n){const int xx=20+sx*int(major ? (n+1)/2:n),yy=20+sy*int(major ? n:(n+1)/2);lines &= g->depth()[unsigned(yy)*64+unsigned(xx)]==u32(u64(8-n)*0xffffffffu/8);}lines &= g->depth_writes()==8;}
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,1);kick(*g,2,2,0);kick(*g,2,2,0xffffffff);lines &= !g->depth_writes();
    check("Flat/IIP lines interpolate Z in every octant with the original unclipped parameter and zero-length policy",lines);
    bool assembly=true;const Vertex vs[]={{2,2,10},{10,2,100},{2,10,200},{10,10,400},{2,18,800}};
    for(unsigned prim:{4u,5u,12u,13u}){g->reset();GifGs list;for(GifGs* out:{g.get(),&list}){ad(*out,0x47,test(1));ad(*out,0x4e,2);}ad(*g,0,prim);ad(list,0,(prim&8)|3);
        for(unsigned n=0;n<5;++n)kick(*g,vs[n].x,vs[n].y,vs[n].z,1,n==2);
        for(unsigned n=3;n<5;++n){const unsigned a=(prim&7)==4 ? n-2:0;for(unsigned i:{a,n-1,n})kick(list,vs[i].x,vs[i].y,vs[i].z);}
        assembly &= g->depth()==list.depth() && g->depth_writes()==list.depth_writes() && g->skipped_primitives()==1;}
    check("Triangle strips/fans advance cached Z through ADC skips with coordinates and colors",assembly);
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,2);kick(*g,2,2,10);kick(*g,2,2,100);kick(*g,10,2,200,1,true);kick(*g,18,2,400);bool strip=g->depth_writes()==8;
    for(unsigned n=0;n<8;++n)strip &= g->depth()[2*64+10+n]==200+25*n;
    check("Zero-length and skipped line-strip completions retain the latest endpoint Z for continuation",strip);
    g->reset();ad(*g,0,3);kick(*g,0,0,100);kick(*g,8,0,200);const auto pending=g->pending_vertices();ad(*g,0x4e,2);ad(*g,0x47,test(1));kick(*g,0,8,300);
    check("ZBUF/TEST changes preserve captured vertex Z and apply at draw completion",pending==2 && g->depth_writes()==28 && g->depth()[0]==118 && !g->pending_vertices());
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,3);ad(*g,0x18,u64(2*16));ad(*g,0x40,u64(1)|(u64(3)<<16)|(u64(1)<<32)|(u64(3)<<48));kick(*g,2,0,0);kick(*g,10,0,800);kick(*g,2,8,1600);bool clip=true;unsigned hits=0;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const bool hit=x>=1 && x<=3 && y>=1 && y<=3 && x+y<=6;clip &= g->depth()[y*64+x]==(hit ? 100*x+200*y+150:0);hits+=hit;}
    clip &= g->depth_writes()==hits;check("XYOFFSET/scissor preserve the original depth plane instead of renormalizing the clipped geometry",clip);
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,3);ad(*g,0x18,u64(4095*16)|(u64(4095*16)<<32));kick(*g,0,0,0xffffffff);ad(*g,0x18,0);kick(*g,4095,0,0xffffffff);kick(*g,0,4095,0xffffffff);
    check("Extreme cached XY ranges and UINT_MAX depth weights remain exact and bounded over the full target",g->depth_writes()==4096 && std::all_of(g->depth().begin(),g->depth().end(),[](u32 z){return z==0xffffffff;}));
    c.attach_gif(g);const auto retained=state(*g);const auto hash=g->depth_checksum();c.reset();bool lifecycle=state(*g)==retained;g->reset();
    check("CPU reset retains depth/state; explicit GS reset clears depth, counter and interpolation caches",lifecycle && !g->depth_writes() && g->depth_checksum()!=hash && !g->pending_vertices() && std::all_of(g->depth().begin(),g->depth().end(),[](u32 z){return z==0;}));
    ad(*g,0x47,test(1));ad(*g,0x4e,2);g->push(tag(1,2,1),0x05);before=state(*g);bool atomic=!g->push(xyz(2,2,0xffffffff),7) && state(*g)==before && g->push(xyz(2,2,0xffffffff),0);
    check("REGLIST preflights both halves before committing color or depth and retries once",atomic && g->depth_writes()==1 && g->depth()[2*64+2]==0xffffffff);
    g->reset();ad(*g,0x47,test(1));ad(*g,0x4e,2);ad(*g,0,2);kick(*g,2,2,100);g->push(tag(),5);before=state(*g);atomic=!g->push(u64(10*16)|(u64(2*16)<<32),u64(1)<<32) && state(*g)==before && g->push(u64(10*16)|(u64(2*16)<<32),300);
    check("Reserved packed Z-lane padding preserves cached depth for a corrected endpoint retry",atomic && g->depth_writes()==8 && g->depth()[2*64+2]==100 && g->depth()[2*64+9]==275);
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,0x47,test(1));ad(*g,0x4e,2);kick(*g,2,2,77);put(c,data,tag(2),0xe);put(c,data+16,xyz(2,2,123),5);put(c,data+32,0,0x4e);
    c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,3);const auto staged=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+32,8,2);
    check("DMA rollback/retry preserves already committed color/depth and the depth work counter",atomic && c.write(GifDma::chcr_address,4,0x101) && g->depth()[2*64+2]==123 && g->depth_writes()==2);
    bool slots=true;for(bool bad:{false,true}){g->reset();c.reset();c.attach_gif(g);ad(*g,0x47,test(1));ad(*g,0x4e,2);g->push(tag(),5);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=u64(2*16)|(u64(3*16)<<32);c.GPR.r[2].UD[1]=bad ? u64(1)<<32:0x80000000;c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);auto initial=state(*g);c.run(8);slots &= bad ? c.stop==Stop::AddressError && c.fault_pc==base+4 && state(*g)==initial:c.stop==Stop::Break && c.instructions==3 && g->depth()[3*64+2]==0x80000000 && g->depth_writes()==1;}
    check("Guest SQ delay slots transfer full-width Z or reject reserved packed bits without device effects",slots);
    prepare_gif_depth_smoke(c,g,d);c.run(1000);check("Nested depth guest matches all independent color/depth reference words and exact work counts",verify_gif_depth_smoke(c,*g,*d));
    prepare_gif_depth_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested-DMA failure rolls back both complete targets and stack; corrected replay succeeds",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_depth_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_depth_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_depth_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_depth_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Depth guest matches step/budgets 1..20 with zero/stopped preservation of both targets",budgets && full(c,*g,*d)==expected);
    bool negative=verify_gif_depth_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_depth_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_depth_smoke(c,*g,*d);c.attach_gif_dma(d);auto& depths=const_cast<std::array<u32,4096>&>(g->depth());depths[24*64+20]^=1;negative &= !verify_gif_depth_smoke(c,*g,*d);depths[24*64+20]^=1;auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[0]^=1;negative &= !verify_gif_depth_smoke(c,*g,*d);pixels[0]^=1;
    prepare_gif_depth_smoke(c,g,d);c.write(root+6*16,8,(u64(1)<<32)|2);c.run(1000);negative &= !verify_gif_depth_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, altered color/hidden depth and a masked ZBUF",negative);
    prepare_gif_destination_alpha_smoke(c,g,d);c.run(1000);check("Prior destination-alpha probe retains its complete image with Z disabled and no depth work",verify_gif_destination_alpha_smoke(c,*g,*d) && !g->depth_writes() && std::all_of(g->depth().begin(),g->depth().end(),[](u32 z){return z==0;}));
    return stats;
}
} // namespace vitasx2

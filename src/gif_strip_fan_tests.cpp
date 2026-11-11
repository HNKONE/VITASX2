// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,sub2=root+0x300;
using Quad=std::array<u64,2>;
struct Vertex {unsigned x,y;u32 rgba;};
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60)|(pre ? u64(1)<<46:0)|(u64(prim)<<47);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
void put(Cpu& c,u32 at,u64 low,u64 high){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool vertex(GifGs& g,Vertex v){return ad(g,1,color(v.rgba)) && ad(g,5,xy(v.x,v.y));}
u32 plane(unsigned x,unsigned y){return 0xff000000u|(4*x)|((4*y)<<8)|((240-2*x)<<16);}
u32 fan_plane(unsigned x,unsigned y){return 0xff000000u|(4*x)|((240-4*(y-34))<<8)|((4*y)<<16);}
std::vector<Vertex> strip(){std::vector<Vertex> v;for(auto p:std::array<std::array<unsigned,2>,6>{{{{6,6}},{{6,24}},{{32,6}},{{32,24}},{{58,6}},{{58,24}}}})v.push_back({p[0],p[1],plane(p[0],p[1])});return v;}
std::vector<Vertex> fan(){std::vector<Vertex> v;for(auto p:std::array<std::array<unsigned,2>,6>{{{{32,46}},{{10,34}},{{54,34}},{{54,58}},{{10,58}},{{10,34}}}})v.push_back({p[0],p[1],fan_plane(p[0],p[1])});return v;}
bool draw(GifGs& g,unsigned prim,const std::vector<Vertex>& v){bool ok=ad(g,0,prim);for(auto p:v)ok &= vertex(g,p);return ok;}
bool expanded(GifGs& g,unsigned prim,const std::vector<Vertex>& v){
    bool ok=ad(g,0,(prim&8)|3);
    for(unsigned n=2;n<v.size();++n){ok &= vertex(g,v[(prim&7)==5 ? 0:n-2]);ok &= vertex(g,v[n-1]);ok &= vertex(g,v[n]);}return ok;
}
bool rectangle(const GifGs& g,unsigned x0,unsigned y0,unsigned x1,unsigned y1,bool bottom=false){
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
        // Closed-form channel values at half-integer pixel centers.
        const u32 center=bottom ? 0xff000000u|(4*x+2)|((238-4*(y-34))<<8)|((4*y+2)<<16)
            :0xff000000u|(4*x+2)|((4*y+2)<<8)|((239-2*x)<<16);
        if(g.pixels()[y*64+x]!=(x>=x0 && x<x1 && y>=y0 && y<y1 ? center:0xff000000u))return false;
    }return true;
}
u32 reference(unsigned x,unsigned y){
    if(x==58 && y==60)return 0xffe0f050;
    if(x>=6 && x<58 && y>=6 && y<24)return 0xff000000u|(4*x+2)|((4*y+2)<<8)|((239-2*x)<<16);
    if(x>=10 && x<54 && y>=34 && y<58)return 0xff000000u|(4*x+2)|((238-4*(y-34))<<8)|((4*y+2)<<16);
    return 0xff282018;
}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.pixel_writes()};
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
        || g.qwords()!=29 || g.tags()!=5 || g.packets()!=1 || g.writes()!=37 || g.ad_writes()!=10 || g.reglist_writes()!=27 || g.vertices()!=15 || g.primitives()!=10 || g.pixel_writes()!=6089
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(58,60) || g.registers()[0x18] || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_strip_fan_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    std::vector<Quad> packet={{tag(9,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {color(0xff282018),1},{xy(0,0),5},{xy(64,64),5},{12,0},{tag(6,2,1,false),0x51}};
    for(auto v:strip())packet.push_back({color(v.rgba),xy(v.x,v.y)});
    packet.push_back({tag(1,1,0,false),0xe});packet.push_back({13,0});
    packet.push_back({tag(6,2,1,false),0x51});
    for(auto v:fan())packet.push_back({color(v.rgba),xy(v.x,v.y)});
    packet.push_back({tag(1,3,1),0x510});packet.push_back({0,color(0xffe0f050)});packet.push_back({xy(58,60),~u64(0)});
    if(packet.size()!=29)return false;
    for(unsigned n=0;n<29;++n)put(c,data+n*16,packet[n][0],packet[n][1]);
    put(c,root,dma_tag(5,10,root+0x200),~u64(0));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,16,data+160),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+416,3);
    return true;
}
bool verify_gif_strip_fan_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==29 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_strip_fan_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_strip_fan_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF STRIP/FAN DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF STRIP/FAN GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),
        static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_strip_fan_smoke(c,*g,*d);emit(context,ok ? "GIF STRIP/FAN SMOKE PASS":"GIF STRIP/FAN SMOKE FAIL");return ok;
}
TestStats gif_strip_fan_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    bool modes=true;for(unsigned prim:{4u,5u,12u,13u})for(unsigned wire=0;wire<4;++wire){g->reset();if(!wire)modes &= ad(*g,0,prim);else if(wire<3)modes &= g->push(tag(1,1,wire==1 ? 0:1),0) && g->push(prim,0);else modes &= g->push(tag(1,1,0,true,true,prim),0xf) && g->push(0,0);modes &= g->registers()[0]==prim && !g->pending_vertices();}
    for(unsigned prim:{4u,5u,12u,13u})for(unsigned flag:{16u,32u,128u,256u,512u,1024u,2048u}){
        g->reset();ad(*g,0,prim);vertex(*g,{2,2,0xff0000ff});g->push(tag(),0xe);const auto before=state(*g);
        modes &= !g->push(prim|flag,0) && state(*g)==before;
    }
    check("Flat/IIP strip and fan PRIM through A+D, PACKED, REGLIST and PRE",modes);

    for(unsigned prim:{12u,13u}){g->reset();auto v=prim==12 ? strip():fan();bool ok=ad(*g,0,prim);
        for(unsigned n=0;n<v.size();++n){ok &= vertex(*g,v[n]);ok &= g->pending_vertices()==(n==0 ? 1:2) && g->primitives()==(n<2 ? 0:n-1);}
        check(prim==12 ? "Strip keeps the latest edge after every assembled triangle":"Fan keeps the hub and latest rim after every assembled triangle",ok && g->vertices()==6);
    }
    g->reset();draw(*g,12,strip());check("Six-vertex strip fills a continuous analytic RGB plane without cracks or overlaps",g->pixel_writes()==936 && rectangle(*g,6,6,58,24));
    g->reset();draw(*g,13,fan());check("Closed fan fills an analytic RGB plane across four hub edges exactly once",g->pixel_writes()==1056 && rectangle(*g,10,34,54,58,true));

    bool flat=true;for(unsigned prim:{4u,5u}){g->reset();GifGs list;const std::vector<Vertex> v={{2,2,0xff0000ff},{10,2,0xff00ff00},{2,10,0x80442211},{10,10,0xffeeddcc},{14,6,0x10203040}};
        flat &= ad(*g,0,prim);for(unsigned n=0;n<3;++n)flat &= vertex(*g,v[n]);
        flat &= g->pixels()[2*64+2]==0x80442211;for(unsigned n=3;n<v.size();++n)flat &= vertex(*g,v[n]);
        flat &= expanded(list,prim,v) && g->pixels()==list.pixels() && g->pixel_writes()==list.pixel_writes();}
    check("Flat strip/fan triangles use the newest vertex RGBA, including raw alpha",flat);

    bool lanes=true;for(unsigned prim:{12u,13u})for(unsigned shift=0;shift<32;shift+=8){g->reset();GifGs list;auto v=prim==12 ? strip():fan();for(unsigned n=0;n<v.size();++n)v[n].rgba=(17+41*n)<<shift;
        lanes &= draw(*g,prim,v) && expanded(list,prim,v) && g->pixels()==list.pixels() && g->registers()[1]==color(v.back().rgba);}
    check("Retained vertex colors carry all four RGBA lanes without changing Q",lanes);

    for(unsigned prim:{12u,13u}){g->reset();GifGs list;auto v=prim==12 ? strip():fan();v.insert(v.begin()+2,v[1]);
        bool ok=draw(*g,prim,v) && expanded(list,prim,v) && g->pixels()==list.pixels() && g->pixel_writes()==list.pixel_writes() && g->primitives()==v.size()-2;
        check(prim==12 ? "Degenerate strip triangles still advance cached edge/color":"Degenerate fan triangles still advance rim while retaining hub",ok);
    }
    bool winding=true;for(unsigned prim:{4u,5u,12u,13u})for(bool reverse:{false,true}){g->reset();GifGs list;auto v=prim&1 ? fan():strip();if(reverse)for(auto& p:v)p.x=64-p.x;
        winding &= draw(*g,prim,v) && expanded(list,prim,v) && g->pixels()==list.pixels() && g->pixel_writes()==list.pixel_writes();}
    check("Both windings and flat/IIP modes match expanded triangle lists",winding);

    bool wires=true;for(unsigned prim:{12u,13u})for(unsigned format=0;format<2;++format){g->reset();GifGs list;auto v=prim==12 ? strip():fan();wires &= ad(*g,0,prim) && g->push(tag(6,2,format),0x51);
        for(auto p:v){if(format)wires &= g->push(color(p.rgba),xy(p.x,p.y));else wires &= g->push(u64(p.rgba&255)|(u64((p.rgba>>8)&255)<<32),u64((p.rgba>>16)&255)|(u64(p.rgba>>24)<<32)) && g->push(u64(p.x*16)|(u64(p.y*16)<<32),0);}
        wires &= expanded(list,prim,v) && g->pixels()==list.pixels() && g->pending_vertices()==2 && !g->packet_open();}
    check("PACKED/REGLIST vertex streams and EOP preserve shared vertices across packets",wires);

    bool pre=true;for(unsigned prim:{12u,13u}){g->reset();auto v=prim==12 ? strip():fan();ad(*g,0,prim);vertex(*g,v[0]);vertex(*g,v[1]);
        pre &= g->push(tag(0,1,0,true,true,prim),0xf) && g->pending_vertices()==2;
        pre &= g->push(tag(1,1,0,true,true,prim),0xf) && !g->pending_vertices() && g->push(0,0);for(auto p:v)vertex(*g,p);
        pre &= g->primitives()==4 && g->pre_updates()==1;}
    check("Empty PRE retains cache; nonempty PRE restarts strip/fan assembly",pre);

    bool restart=true;for(unsigned prim:{4u,5u,12u,13u}){g->reset();auto v=strip();draw(*g,prim,v);const auto count=g->primitives();restart &= ad(*g,0,prim) && !g->pending_vertices();vertex(*g,v[0]);vertex(*g,v[1]);restart &= g->primitives()==count;ad(*g,0,0);restart &= !g->pending_vertices();}
    check("Every explicit PRIM write restarts assembly, including same-mode writes",restart);

    draw(*g,13,fan());g->reset();check("Explicit GS reset clears retained hub/edge, colors, counters and pixels",!g->pending_vertices() && !g->vertices() && !g->primitives() && !g->pixel_writes() && g->registers()[0]==0 && g->checksum()==GifGs().checksum());

    bool retry=true;for(unsigned prim:{12u,13u}){g->reset();auto v=prim==12 ? strip():fan();ad(*g,0,prim);vertex(*g,v[0]);vertex(*g,v[1]);vertex(*g,v[2]);ad(*g,1,color(v[3].rgba));g->push(tag(),0xe);const auto before=state(*g);
        retry &= !g->push(u64(1)<<32,5) && state(*g)==before && g->push(xy(v[3].x,v[3].y),5);GifGs list;std::vector<Vertex> prefix(v.begin(),v.begin()+4);expanded(list,prim,prefix);retry &= g->pixels()==list.pixels();}
    check("Rejected XYZ2 preserves retained positions/colors for a correct retry",retry);

    bool atomic=true;for(unsigned prim:{12u,13u}){g->reset();auto v=prim==12 ? strip():fan();ad(*g,0,prim);for(unsigned n=0;n<3;++n)vertex(*g,v[n]);ad(*g,1,color(v[3].rgba));g->push(tag(1,2,1),0x05);const auto before=state(*g);
        atomic &= !g->push(xy(v[3].x,v[3].y),7) && state(*g)==before && g->push(xy(v[3].x,v[3].y),0);GifGs list;expanded(list,prim,std::vector<Vertex>(v.begin(),v.begin()+4));atomic &= g->pixels()==list.pixels() && !g->pending_vertices();}
    check("REGLIST second-half failure rolls back draw/cache before PRIM retry",atomic);

    bool dma=true;for(unsigned prim:{12u,13u}){g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);auto v=prim==12 ? strip():fan();ad(*g,0,prim);for(unsigned n=0;n<3;++n)vertex(*g,v[n]);
        put(c,data,tag(1,2,1),0x51);put(c,data+16,color(v[3].rgba),u64(1)<<32);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,2);c.write(GifDma::ctrl_address,4,1);auto before=full(c,*g,*d);
        dma &= !c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+24,8,xy(v[3].x,v[3].y));dma &= c.write(GifDma::chcr_address,4,0x101);GifGs list;expanded(list,prim,std::vector<Vertex>(v.begin(),v.begin()+4));dma &= g->pixels()==list.pixels();}
    check("DMA transaction copies retain shared vertex caches through rollback/retry",dma);

    bool clipped=true;for(unsigned prim:{12u,13u}){g->reset();GifGs list;for(GifGs* out:{g.get(),&list}){ad(*out,0x18,u64(8*16)|(u64(10*16)<<32));ad(*out,0x40,u64(4)|(u64(30)<<16)|(u64(3)<<32)|(u64(40)<<48));ad(*out,0x4c,(u64(0xff00ff00)<<32)|0x10000);}
        auto v=prim==12 ? strip():fan();clipped &= draw(*g,prim,v) && expanded(list,prim,v) && g->pixels()==list.pixels() && g->pixel_writes()==list.pixel_writes();}
    check("XYOFFSET, SCISSOR and FRAME mask apply to every shared triangle",clipped);

    g->reset();draw(*g,12,{{0,0,0xffffffff},{4095,0,0xffffffff},{0,4095,0xffffffff},{4095,4095,0xffffffff}});
    check("Extreme strip bounds stay within the 64x64 target",g->primitives()==2 && g->pending_vertices()==2 && g->pixel_writes()==4096);

    bool bounded=true;for(unsigned prim:{12u,13u}){g->reset();bounded &= ad(*g,0,prim) && g->push(tag(64,2,1),0x51);for(unsigned n=0;n<64;++n)bounded &= g->push(color(0xffffffff),xy(100+n,100+n));bounded &= g->vertices()==64 && g->primitives()==62 && !g->pixel_writes() && g->pending_vertices()==2;}
    check("Maximum-loop off-target and collinear streams advance all 62 triangles",bounded);

    prepare_gif_strip_fan_smoke(c,g,d);c.run(1000);check("Nested DMA strip/fan guest matches every analytic reference pixel and counter",verify_gif_strip_fan_smoke(c,*g,*d));

    prepare_gif_strip_fan_smoke(c,g,d);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);auto before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xy(58,60));
    check("Late nested-DMA failure rolls back both connected meshes and stack",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));

    prepare_gif_strip_fan_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_strip_fan_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && !d->qwords() && state(*g)==initial;c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_strip_fan_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_strip_fan_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Public step/budgets and zero/stopped calls preserve strip/fan guest work",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_strip_fan_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_strip_fan_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_strip_fan_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[6*64+6]^=1;negative &= !verify_gif_strip_fan_smoke(c,*g,*d);pixels[6*64+6]^=1;
    check("Strip/fan verifier rejects wrong work, attachment and a single changed pixel",negative && verify_gif_strip_fan_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

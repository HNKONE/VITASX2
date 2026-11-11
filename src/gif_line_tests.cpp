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
struct Vertex {unsigned x,y;u32 rgba;};
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60)|(pre ? u64(1)<<46:0)|(u64(prim)<<47);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool kick(GifGs& g,unsigned x,unsigned y,unsigned wire=4){
    if(wire==0)return ad(g,0xd,xy(x,y));
    if(wire==1 || wire==3)return g.push(tag(),wire==1 ? 0xd:5) && g.push(u64(x*16)|(u64(y*16)<<32),wire==3 ? u64(1)<<47:0);
    if(wire==2)return g.push(tag(1,1,1),0xd) && g.push(xy(x,y),~u64(0));
    return ad(g,5,xy(x,y));
}
bool vertex(GifGs& g,Vertex v,unsigned wire=4){return ad(g,1,color(v.rgba)) && kick(g,v.x,v.y,wire);}
void put(Cpu& c,u32 at,u64 low,u64 high){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
u32 plane(unsigned x,unsigned y){return 0xff000000u|(4*x)|((4*y)<<8)|((240-2*x)<<16);}
// Independent coverage oracle: integer half-cell inequalities, no renderer
// displacement rounding or raster iteration. Start is fixed at (24,24).
bool covered(int x,int y,int dx,int dy){
    const int ax=dx<0 ? -dx:dx,ay=dy<0 ? -dy:dy,L=std::max(ax,ay);
    if(!L)return false;
    const int u=ax>=ay ? (dx<0 ? 24-x:x-24):(dy<0 ? 24-y:y-24);
    const int v=ax>=ay ? (dy<0 ? 24-y:y-24):(dx<0 ? 24-x:x-24);
    const int minor=std::min(ax,ay);
    return u>=0 && u<L && v>=0 && (2*v-1)*L<=2*minor*u && 2*minor*u<(2*v+1)*L;
}
u32 reference(unsigned x,unsigned y){
    u32 p=0xff282018;
    if(((x==6 || x==58) && y>=6 && y<=30) || ((y==6 || y==30) && x>=6 && x<=58))p=plane(x,y);
    if(x>=16 && x<48 && y==10+(x-16+1)/2)p=0xff40c8e8;
    if(x>=16 && x<48 && y==26-(x-16+1)/2)p=0xffdf8840;
    if((x>=6 && x<18 && y==60-x) || (x>=18 && x<30 && y==x+24)
        || (x>=30 && x<42 && y==84-x) || (x>=42 && x<54 && y==x))p=0xffc068d8;
    if(x==58 && y==58)p=0xffe0f050;
    return p;
}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes()};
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
        || g.qwords()!=34 || g.tags()!=8 || g.packets()!=1 || g.writes()!=37 || g.ad_writes()!=13 || g.reglist_writes()!=23 || g.vertices()!=18 || g.primitives()!=13 || g.skipped_primitives()!=1 || g.pixel_writes()!=4361
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(58,58) || g.registers()[0x18] || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_line_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    std::vector<Quad> packet={{tag(9,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {color(0xff282018),1},{xy(0,0),5},{xy(64,64),5},{10,0},{tag(5,2,1,false),0x51}};
    for(auto p:std::array<std::array<unsigned,2>,5>{{{{6,6}},{{58,6}},{{58,30}},{{6,30}},{{6,6}}}})packet.push_back({color(plane(p[0],p[1])),xy(p[0],p[1])});
    packet.push_back({tag(1,1,0,false),0xe});packet.push_back({1,0});packet.push_back({tag(2,3,1,false),0x551});
    const std::array<u64,6> lines={color(0xff40c8e8),xy(16,10),xy(48,26),color(0xffdf8840),xy(16,26),xy(48,10)};
    for(unsigned n=0;n<6;n+=2)packet.push_back({lines[n],lines[n+1]});
    packet.push_back({tag(3,1,0,false),0xe});packet.push_back({2,0});packet.push_back({color(0xffc068d8),1});packet.push_back({xy(2,38),5});
    packet.push_back({tag(1,1,0,false),0xd});packet.push_back({u64(6*16)|(u64(54*16)<<32),0});
    packet.push_back({tag(4,1,1,false),5});packet.push_back({xy(18,42),xy(30,54)});packet.push_back({xy(42,42),xy(54,54)});
    packet.push_back({tag(1,3,1),0x510});packet.push_back({0,color(0xffe0f050)});packet.push_back({xy(58,58),~u64(0)});
    if(packet.size()!=34)return false;
    for(unsigned n=0;n<34;++n)put(c,data+n*16,packet[n][0],packet[n][1]);
    put(c,root,dma_tag(5,10,root+0x200),~u64(0));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,21,data+160),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+496,3);
    return true;
}
bool verify_gif_line_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==34 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_line_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_line_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF LINE DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF LINE GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu skip=%llu pixels=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),
        static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->skipped_primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_line_smoke(c,*g,*d);emit(context,ok ? "GIF LINE SMOKE PASS":"GIF LINE SMOKE FAIL");return ok;
}
TestStats gif_line_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    auto fresh=[&](unsigned prim=1){g->reset();return ad(*g,0,prim) && ad(*g,1,color(0xffffffff));};
    bool modes=true;for(unsigned prim:{1u,2u,9u,10u})for(unsigned wire=0;wire<4;++wire){g->reset();if(!wire)modes &= ad(*g,0,prim);else if(wire<3)modes &= g->push(tag(1,1,wire==1 ? 0:1),0) && g->push(prim,0);else modes &= g->push(tag(1,1,0,true,true,prim),0xf) && g->push(0,0);modes &= g->registers()[0]==prim;}
    for(unsigned prim:{1u,2u,9u,10u})for(unsigned flag:{16u,32u,128u,256u,512u,1024u,2048u}){fresh(prim);g->push(tag(),0xe);auto before=state(*g);modes &= !g->push(prim|flag,0) && state(*g)==before;}
    check("Flat/IIP line list/strip PRIM works on all wire paths and rejects unsupported flags",modes);

    fresh();bool pairs=kick(*g,2,2) && g->pending_vertices()==1 && !g->primitives() && kick(*g,10,2) && !g->pending_vertices() && g->primitives()==1 && g->pixel_writes()==8;
    kick(*g,2,3);pairs &= g->pending_vertices()==1 && g->primitives()==1;kick(*g,10,3);check("Line lists wait for two vertices then consume exactly one pair",pairs && !g->pending_vertices() && g->primitives()==2 && g->pixel_writes()==16);

    fresh(2);kick(*g,2,2);kick(*g,10,2);kick(*g,10,10);check("Line strips retain the terminal vertex and own shared endpoints once",g->pending_vertices()==1 && g->vertices()==3 && g->primitives()==2 && g->pixel_writes()==16 && g->pixels()[2*64+10]==0xffffffff && g->pixels()[10*64+10]==0xff000000);

    bool axes=true;for(const auto p:std::array<std::array<unsigned,4>,4>{{{{2,3,10,3}},{{10,3,2,3}},{{3,2,3,10}},{{3,10,3,2}}}}){fresh();kick(*g,p[0],p[1]);kick(*g,p[2],p[3]);axes &= g->pixel_writes()==8 && g->pixels()[p[1]*64+p[0]]==0xffffffff && g->pixels()[p[3]*64+p[2]]==0xff000000;}
    check("Horizontal/vertical lines include the start and exclude the terminal endpoint in both directions",axes);

    bool octants=true;for(int dx=-16;dx<=16;++dx)for(int dy=-16;dy<=16;++dy){fresh();kick(*g,24,24);kick(*g,unsigned(24+dx),unsigned(24+dy));
        for(int y=0;y<64;++y)for(int x=0;x<64;++x)octants &= g->pixels()[unsigned(y*64+x)]==(covered(x,y,dx,dy) ? 0xffffffffu:0xff000000u);
        octants &= g->pixel_writes()==unsigned(std::max(dx<0 ? -dx:dx,dy<0 ? -dy:dy));}
    check("All 1089 endpoint offsets across eight octants match independent half-cell inequalities",octants);

    bool ties=true;for(bool reverse:{false,true}){fresh();kick(*g,reverse ? 10:2,reverse ? 6:2);kick(*g,reverse ? 2:10,reverse ? 2:6);const unsigned forward[][2]={{2,2},{3,3},{4,3},{5,4},{6,4},{7,5},{8,5},{9,6}};const unsigned backward[][2]={{10,6},{9,5},{8,5},{7,4},{6,4},{5,3},{4,3},{3,2}};
        for(unsigned n=0;n<8;++n){const auto& p=reverse ? backward[n]:forward[n];ties &= g->pixels()[p[1]*64+p[0]]==0xffffffff;}ties &= g->pixel_writes()==8;}
    check("Exact half-cell ties round away from the start with explicit forward/reverse vectors",ties);

    fresh(10);vertex(*g,{2,2,0xff0000ff});vertex(*g,{2,2,0xff00ff00});bool zero=!g->pixel_writes() && g->primitives()==1 && g->pending_vertices()==1;vertex(*g,{10,2,0xffff0000});
    check("Zero-length lines consume assembly and advance the retained color without pixels",zero && g->primitives()==2 && g->pixel_writes()==8 && g->pixels()[2*64+2]==0xff00ff00);

    fresh();vertex(*g,{2,2,0xff0000ff});vertex(*g,{10,2,0x80442211});bool flat=true;for(unsigned x=2;x<10;++x)flat &= g->pixels()[2*64+x]==0x80442211;
    check("Flat lines use newest-vertex RGBA including raw alpha",flat && g->registers()[1]==color(0x80442211));

    bool channels=true;for(unsigned shift=0;shift<32;shift+=8)for(unsigned byte=0;byte<256;++byte){fresh(9);vertex(*g,{2,2,byte<<shift});vertex(*g,{10,2,(255-byte)<<shift});for(unsigned n=0;n<8;++n)channels &= g->pixels()[2*64+2+n]==(((8-n)*byte+n*(255-byte))/8)<<shift;}
    check("Every byte in all four RGBA lanes interpolates with exact floor division",channels);

    bool gradients=true;for(int dx:{-16,-8,0,8,16})for(int dy:{-16,-8,0,8,16}){const int L=std::max(dx<0 ? -dx:dx,dy<0 ? -dy:dy);if(!L)continue;fresh(9);vertex(*g,{24,24,0x10203040});vertex(*g,{unsigned(24+dx),unsigned(24+dy),0xf0e0d0c0});
        for(int y=0;y<64;++y)for(int x=0;x<64;++x)if(covered(x,y,dx,dy)){const int n=(dx<0 ? -dx:dx)>=(dy<0 ? -dy:dy) ? (dx<0 ? 24-x:x-24):(dy<0 ? 24-y:y-24);u32 expected=0;for(unsigned sh=0;sh<32;sh+=8)expected|=u32(((L-n)*int((0x10203040u>>sh)&255)+n*int((0xf0e0d0c0u>>sh)&255))/L)<<sh;gradients &= g->pixels()[unsigned(y*64+x)]==expected;}}
    check("Gradient parameter follows the unclipped major axis in every direction",gradients);

    fresh(9);ad(*g,0x18,u64(16*16));ad(*g,0x40,u64(3)|(u64(9)<<16)|(u64(12)<<32)|(u64(12)<<48));ad(*g,0x4c,(u64(0xff00ff00)<<32)|0x10000);vertex(*g,{0,12,0});vertex(*g,{80,12,0xffffffff});bool clip=g->pixel_writes()==7;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const u32 v=(x+16)*255/80;clip &= g->pixels()[y*64+x]==(y==12 && x>=3 && x<=9 ? 0xff000000u|v|(v<<16):0xff000000u);}
    check("XYOFFSET, negative clipping, SCISSOR and FRAME mask preserve original line interpolation",clip);

    fresh();ad(*g,0x18,u64(4095*16));kick(*g,0,20);ad(*g,0x18,0);kick(*g,4095,20);bool bound=g->pixel_writes()==64;for(unsigned x=0;x<64;++x)bound &= g->pixels()[20*64+x]==0xffffffff;
    check("Extreme cached offsets span 8190 steps but write at most 64 target pixels",bound);

    bool skips=true;for(unsigned prim:{1u,2u,9u,10u})for(unsigned wire=0;wire<4;++wire){fresh(prim);vertex(*g,{2,2,0xff0000ff},wire);vertex(*g,{10,2,0xff00ff00},wire);skips &= !g->pixel_writes() && g->skipped_primitives()==1 && g->primitives()==1;
        if((prim&7)==1)vertex(*g,{10,2,0xff00ff00});
        vertex(*g,{10,10,0xffff0000});skips &= g->pixel_writes()==8 && g->skipped_primitives()==1 && g->pixels()[2*64+10]==((prim&8) ? 0xff00ff00u:0xffff0000u);}
    check("All ADC/XYZ3 paths consume line pairs or retain strip endpoints/colors without sticky skips",skips);

    fresh(10);vertex(*g,{2,2,0xff0000ff});g->push(tag(1,2,1),0x51);bool packets=g->push(color(0xff00ff00),xy(10,2)) && !g->packet_open() && g->pending_vertices()==1;vertex(*g,{10,10,0xffff0000});
    check("Mixed A+D/REGLIST tags and EOP continue a colored line strip",packets && g->primitives()==2 && g->pixel_writes()==16 && g->pixels()[2*64+10]==0xff00ff00);

    fresh(2);kick(*g,2,2);bool restart=g->push(tag(0,1,0,true,true,2),0xf) && g->pending_vertices()==1;restart &= g->push(tag(1,1,0,true,true,2),0xf) && !g->pending_vertices() && g->push(0,0);kick(*g,10,2);restart &= !g->primitives();ad(*g,0,2);restart &= !g->pending_vertices();g->reset();
    check("Empty/nonempty PRE, same-mode PRIM and GS reset obey line-strip cache lifecycle",restart && !g->primitives() && !g->pending_vertices() && !g->skipped_primitives());

    fresh(10);vertex(*g,{2,2,0xff0000ff});ad(*g,1,color(0xffff0000));g->push(tag(),0xe);auto before=state(*g);bool retry=!g->push(1,5) && state(*g)==before && g->push(xy(10,2),5);
    check("Rejected endpoint leaves captured start RGBA and parser ready for retry",retry && g->pixel_writes()==8 && g->pixels()[2*64+2]==0xff0000ff && g->pixels()[2*64+9]==0xffdf001f);

    fresh();kick(*g,2,2);g->push(tag(1,2,1),0x05);before=state(*g);bool atomic=!g->push(xy(10,2),7) && state(*g)==before && g->push(xy(10,2),0);
    check("REGLIST invalid second half cannot commit a first-half line before retry",atomic && g->pixel_writes()==8 && !g->pending_vertices());

    fresh(10);c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);vertex(*g,{2,2,0xff0000ff});put(c,data,tag(1,2,1),0x51);put(c,data+16,color(0xffff0000),1);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,2);auto staged=full(c,*g,*d);
    atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+24,8,xy(10,2));
    check("DMA staging rolls back a bad line endpoint and retains its colored prefix for retry",atomic && c.write(GifDma::chcr_address,4,0x101) && g->pixel_writes()==8 && g->pending_vertices()==1 && g->pixels()[2*64+9]==0xffdf001f);

    bool slots=true;for(bool skip:{false,true}){fresh(2);c.reset();c.attach_gif(g);kick(*g,2,2);g->push(tag(),5);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=u64(10*16)|(u64(2*16)<<32);c.GPR.r[2].UD[1]=skip ? u64(1)<<47:0;c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);c.run(8);slots &= c.stop==Stop::Break && c.instructions==3 && !c.exception_count && g->pending_vertices()==1 && g->pixel_writes()==(skip ? 0:8) && g->skipped_primitives()==unsigned(skip);}
    check("EE SQ delay slots draw or suppress a line through the existing guest bus",slots);

    fresh(10);bool loops=g->push(tag(64,2,1),0x51);for(unsigned n=0;n<64;++n)loops &= g->push(color(0xff000000u|n),xy(n,1));loops &= g->vertices()==64 && g->primitives()==63 && g->pending_vertices()==1 && g->pixel_writes()==63;
    for(unsigned x=0;x<64;++x)loops &= g->pixels()[64+x]==(x<63 ? 0xff000000u|x:0xff000000u);
    check("Maximum-loop strip consumes 64 vertices and owns each of its 63 starts once",loops);

    prepare_gif_line_smoke(c,g,d);c.run(1000);check("Nested line guest matches every independent frame/X/zigzag reference pixel and counter",verify_gif_line_smoke(c,*g,*d));

    prepare_gif_line_smoke(c,g,d);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xy(58,58));
    check("Late nested-DMA failure rolls back lines, cached endpoints, skip count and stack",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));

    prepare_gif_line_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_line_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_line_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_line_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Line guest matches step/budgets and zero/stopped device work",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_line_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_line_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_line_smoke(c,*g,*d);c.attach_gif_dma(d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[6*64+6]^=1;negative &= !verify_gif_line_smoke(c,*g,*d);pixels[6*64+6]^=1;
    prepare_gif_line_smoke(c,g,d);c.write(data+26*16+8,8,5);c.run(1000);negative &= !verify_gif_line_smoke(c,*g,*d);check("Line verifier rejects wrong work/attachment/pixel and a removed XYZ3 skip",negative);
    return stats;
}
} // namespace vitasx2

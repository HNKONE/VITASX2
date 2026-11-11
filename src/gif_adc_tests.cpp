// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,sub2=root+0x300;
constexpr u64 adc=u64(1)<<47;
using Quad=std::array<u64,2>;
struct Vertex {unsigned x,y;u32 rgba;};
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60)|(pre ? u64(1)<<46:0)|(u64(prim)<<47);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
Quad packed_xy(unsigned x,unsigned y,bool skip=false){return {u64(x*16)|(u64(y*16)<<32),skip ? adc:0};}
Quad packed_color(u32 c){return {u64(c&255)|(u64((c>>8)&255)<<32),u64((c>>16)&255)|(u64(c>>24)<<32)};}
bool push(GifGs& g,Quad q){return g.push(q[0],q[1]);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
// Four ways to suppress: A+D XYZ3, direct PACKED XYZ3, REGLIST XYZ3,
// PACKED XYZ2 ADC. All feed the same current coordinate latch.
bool kick(GifGs& g,unsigned x,unsigned y,unsigned wire=4){
    if(wire==0)return ad(g,0xd,xy(x,y));
    if(wire==1 || wire==3)return g.push(tag(),wire==1 ? 0xd:5) && push(g,packed_xy(x,y,wire==3));
    if(wire==2)return g.push(tag(1,1,1),0xd) && g.push(xy(x,y),~u64(0));
    return ad(g,5,xy(x,y));
}
bool vertex(GifGs& g,Vertex v,unsigned wire=4){return ad(g,1,color(v.rgba)) && kick(g,v.x,v.y,wire);}
void put(Cpu& c,u32 at,u64 low,u64 high){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
u32 plane(unsigned x,unsigned y){return 0xff000000u|(4*x)|((4*y)<<8)|((240-2*x)<<16);}
std::vector<Vertex> panels(){std::vector<Vertex> v;for(auto p:std::array<std::array<unsigned,2>,8>{{{{6,6}},{{6,24}},{{58,6}},{{58,24}},{{10,34}},{{10,58}},{{54,34}},{{54,58}}}})v.push_back({p[0],p[1],plane(p[0],p[1])});return v;}
u32 reference(unsigned x,unsigned y,bool background=true){
    if(background && x==58 && y==60)return 0xffe0f050;
    if((x>=6 && x<58 && y>=6 && y<24) || (x>=10 && x<54 && y>=34 && y<58))return 0xff000000u|(4*x+2)|((4*y+2)<<8)|((239-2*x)<<16);
    return background ? 0xff282018:0xff000000;
}
bool image(const GifGs& g,bool background=true){for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y,background))return false;return true;}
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
    return !g.remaining() && !g.packet_open() && !g.pending_vertices() && g.format()==1 && g.register_count()==3 && !g.register_index() && g.descriptors()==0x510 && !g.pre_updates()
        && g.qwords()==39 && g.tags()==8 && g.packets()==1 && g.writes()==32 && g.ad_writes()==12 && g.reglist_writes()==4 && g.vertices()==13 && g.primitives()==10 && g.skipped_primitives()==4 && g.pixel_writes()==6089
        && !g.registers()[0] && g.registers()[1]==color(0xffe0f050) && g.registers()[5]==xy(58,60) && !g.registers()[0xd] && !g.registers()[0x18] && g.registers()[0x4c]==0x10000 && image(g);
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_adc_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    std::vector<Quad> packet={{tag(9,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {color(0xff282018),1},{xy(0,0),5},{xy(64,64),5},{12,0},{tag(4,2,0,false),0x51}};
    const auto v=panels();for(unsigned n=0;n<4;++n){packet.push_back(packed_color(v[n].rgba));packet.push_back(packed_xy(v[n].x,v[n].y));}
    packet.push_back({tag(1,2,0,false),0x51});packet.push_back(packed_color(v[4].rgba));packet.push_back(packed_xy(v[4].x,v[4].y,true));
    packet.push_back({tag(1,2,0,false),0xd1});packet.push_back(packed_color(v[5].rgba));packet.push_back(packed_xy(v[5].x,v[5].y));
    packet.push_back({tag(2,2,0,false),0x51});for(unsigned n=6;n<8;++n){packet.push_back(packed_color(v[n].rgba));packet.push_back(packed_xy(v[n].x,v[n].y));}
    packet.push_back({tag(3,1,0,false),0xe});packet.push_back({0,0});packet.push_back({color(0xff00ffff),1});packet.push_back({xy(32,28),0xd});
    packet.push_back({tag(1,1,1,false),0xd});packet.push_back({xy(32,30),~u64(0)});
    packet.push_back({tag(1,3,1),0x510});packet.push_back({0,color(0xffe0f050)});packet.push_back({xy(58,60),~u64(0)});
    if(packet.size()!=39)return false;
    for(unsigned n=0;n<39;++n)put(c,data+n*16,packet[n][0],packet[n][1]);
    put(c,root,dma_tag(5,10,root+0x200),~u64(0));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,26,data+160),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+576,3);
    return true;
}
bool verify_gif_adc_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==39 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_adc_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_adc_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[220];std::snprintf(line,sizeof(line),"GIF ADC DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF ADC GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu skip=%llu pixels=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),
        static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->skipped_primitives()),static_cast<unsigned long long>(g->pixel_writes()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_adc_smoke(c,*g,*d);emit(context,ok ? "GIF ADC SMOKE PASS":"GIF ADC SMOKE FAIL");return ok;
}
TestStats gif_adc_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    bool wires=true;for(unsigned wire=0;wire<4;++wire){g->reset();wires &= kick(*g,3,4,wire) && g->registers()[5]==xy(3,4) && !g->registers()[0xd] && g->vertices()==1 && g->primitives()==1 && g->skipped_primitives()==1 && !g->pixel_writes();}
    check("XYZ3 A+D/PACKED/REGLIST and XYZ2 ADC suppress points with a shared XY latch",wires);

    g->reset();ad(*g,1,color(0x80442211));bool one=kick(*g,1,1,3) && kick(*g,2,2);check("Packed ADC is per kick; the next XYZ2 point draws raw RGBA",one && g->primitives()==2 && g->skipped_primitives()==1 && g->pixel_writes()==1 && g->pixels()[130]==0x80442211);

    g->reset();bool implicit=true;for(bool bit:{false,true})implicit &= g->push(tag(),0xd) && push(*g,packed_xy(2,3,bit));check("Packed XYZ3 always suppresses whether its ADC bit is zero or one",implicit && g->skipped_primitives()==2 && !g->pixel_writes());

    bool prefix=true;for(unsigned prim:{3u,4u,5u,6u,11u,12u,13u})for(unsigned wire=0;wire<4;++wire){g->reset();GifGs normal;ad(*g,0,prim);ad(normal,0,prim);const unsigned count=prim==6 ? 2:3;const Vertex v[]={{2,2,0xff0000ff},{10,2,0xff00ff00},{2,10,0xff112233}};
        for(unsigned n=0;n<count;++n){prefix &= vertex(*g,v[n],n==0 ? wire:4) && vertex(normal,v[n]);}prefix &= g->pixels()==normal.pixels() && !g->skipped_primitives() && g->primitives()==1;}
    check("Suppression on an incomplete prefix does not stick to a later sprite/triangle",prefix);

    bool sprites=true;for(unsigned wire=0;wire<4;++wire){g->reset();ad(*g,0,6);kick(*g,2,2);kick(*g,10,10,wire);sprites &= !g->pending_vertices() && g->primitives()==1 && g->skipped_primitives()==1 && !g->pixel_writes();kick(*g,2,2);kick(*g,10,10);sprites &= g->pixel_writes()==64;}
    check("Suppressed sprite completion consumes its pair and allows the next pair to draw",sprites);

    bool lists=true;for(unsigned prim:{3u,11u})for(unsigned wire=0;wire<4;++wire){g->reset();ad(*g,0,prim);kick(*g,0,0);kick(*g,8,0);kick(*g,0,8,wire);lists &= g->skipped_primitives()==1 && g->primitives()==1 && !g->pending_vertices() && !g->pixel_writes();kick(*g,0,0);kick(*g,8,0);kick(*g,0,8);lists &= g->pixel_writes()==28 && g->primitives()==2;}
    check("Suppressed flat/IIP triangle-list completion consumes exactly one triple",lists);

    bool colors=true;for(unsigned wire=0;wire<4;++wire){g->reset();ad(*g,0,12);vertex(*g,{0,0,0xff000000});vertex(*g,{8,0,0xff000080});vertex(*g,{0,8,0xff008000},wire);vertex(*g,{8,8,0xff008080});
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)colors &= g->pixels()[y*64+x]==(x<8 && y<8 && x+y>=7 ? 0xff000000u|(16*x+8)|((16*y+8)<<8):0xff000000u);
        colors &= g->pixel_writes()==36 && g->skipped_primitives()==1 && g->pending_vertices()==2;}
    check("Skipped strip vertex becomes a colored endpoint of the next analytic gradient",colors);

    g->reset();ad(*g,0,12);const auto v=panels();for(unsigned n=0;n<v.size();++n)vertex(*g,v[n],n==4 ? 3:n==5 ? 1:4);
    check("Two skipped bridge triangles connect separate panels without drawing the gap",image(*g,false) && g->vertices()==8 && g->primitives()==6 && g->skipped_primitives()==2 && g->pixel_writes()==1992 && g->pending_vertices()==2);

    bool fans=true;for(unsigned prim:{5u,13u})for(unsigned wire=0;wire<4;++wire){g->reset();GifGs list;ad(*g,0,prim);ad(list,0,(prim&8)|3);const Vertex p[]={{8,8,0xff000000},{2,2,0xff000080},{14,2,0xff008000},{14,14,0xff800000},{2,14,0xff808080}};
        for(unsigned n=0;n<5;++n)vertex(*g,p[n],n==2 ? wire:4);
        for(unsigned n=3;n<5;++n){vertex(list,p[0]);vertex(list,p[n-1]);vertex(list,p[n]);}
        fans &= g->pixels()==list.pixels() && g->pixel_writes()==list.pixel_writes() && g->primitives()==3 && g->skipped_primitives()==1 && g->pending_vertices()==2;}
    check("Suppressed fan completion advances the rim and preserves hub position/color",fans);

    bool empty=true;for(unsigned prim:{0u,3u,4u,5u,6u,11u,12u,13u}){g->reset();ad(*g,0,prim);unsigned count=prim==0 ? 1:prim==6 ? 2:3;for(unsigned n=0;n<count;++n)kick(*g,100,100,n+1==count ? 3:4);empty &= g->primitives()==1 && g->skipped_primitives()==1 && !g->pixel_writes();}
    check("Explicit skip counts completed off-target/degenerate primitives without raster work",empty);

    bool bits=true;for(unsigned desc:{5u,13u})for(unsigned half=0;half<2;++half)for(unsigned bit=0;bit<64;++bit){const bool legal=half==0 ? ((bit>=4 && bit<16)||(bit>=36 && bit<48)):(bit<32 || bit==47);if(legal)continue;
        g->reset();g->push(tag(),desc);const auto before=state(*g);Quad bad={0,adc};bad[half]|=u64(1)<<bit;bits &= !push(*g,bad) && state(*g)==before;}
    check("Every unsupported packed XYZ bit still rejects even when drawing is suppressed",bits);

    bool raw=true;for(unsigned wire:{0u,2u})for(u64 bad:{u64(1),u64(1)<<16,u64(1)<<17,u64(1)<<1}){g->reset();g->push(tag(1,1,wire==0 ? 0:1),wire==0 ? 0xe:0xd);const auto before=state(*g);raw &= !g->push(bad,wire==0 ? 0xd:0) && state(*g)==before;}
    for(unsigned x:{0u,63u,64u,4095u})for(unsigned y:{0u,63u,64u,4095u}){g->reset();raw &= kick(*g,x,y,0) && g->registers()[5]==xy(x,y) && !g->pixel_writes();}
    check("Raw XYZ3 keeps integer XY bounds; packed ADC is not a raw register bit",raw);

    g->reset();ad(*g,0,12);kick(*g,0,0,0);kick(*g,8,0,2);bool packets=g->pending_vertices()==2 && !g->packet_open();kick(*g,0,8,3);packets &= g->skipped_primitives()==1 && !g->packet_open();kick(*g,8,8);
    check("EOP and mixed wire paths preserve skipped strip prefixes across tags",packets && g->pixel_writes()==36 && g->pending_vertices()==2);

    g->reset();ad(*g,0,12);kick(*g,0,0);kick(*g,8,0);kick(*g,0,8,3);bool lifecycle=g->push(tag(0,1,0,true,true,12),0xd) && g->pending_vertices()==2 && g->skipped_primitives()==1;
    lifecycle &= g->push(tag(1,1,0,true,true,12),0xd) && !g->pending_vertices() && g->push(0,0) && g->pending_vertices()==1 && g->skipped_primitives()==1;ad(*g,0,0);
    check("PRIM/nonempty PRE restart vertex assembly while skip history remains cumulative",lifecycle && !g->pending_vertices());

    c.attach_gif(g);c.attach_gif_dma(d);const auto retained=state(*g);c.reset();bool reset=state(*g)==retained;g->reset();
    check("CPU reset retains skip history and GS reset clears it with coordinate/cache state",reset && !g->skipped_primitives() && !g->vertices() && !g->pending_vertices() && !g->registers()[5]);

    g->reset();ad(*g,0,12);vertex(*g,{0,0,0xff000000});vertex(*g,{8,0,0xff000080});ad(*g,1,color(0xff008000));g->push(tag(),0xd);const auto waiting=state(*g);bool retry=!g->push(u64(1),adc) && state(*g)==waiting && push(*g,packed_xy(0,8));vertex(*g,{8,8,0xff008080});
    check("Rejected XYZ3 retains cached vertex colors for suppressed retry then visible continuation",retry && g->skipped_primitives()==1 && g->pixel_writes()==36 && g->pixels()[7*64+7]==0xff007878);

    g->reset();g->push(tag(1,2,1),0x0d);const auto second=state(*g);bool atomic=!g->push(xy(2,3),7) && state(*g)==second && g->push(xy(2,3),0);
    check("REGLIST invalid second half prevents the first XYZ3 and skip counter from committing",atomic && g->vertices()==1 && g->skipped_primitives()==1 && !g->pixel_writes());

    g->reset();g->push(tag(1,2,1),0xd5);const auto first=state(*g);atomic=!g->push(1,xy(3,4)) && state(*g)==first && g->push(xy(2,3),xy(3,4));
    check("REGLIST invalid first half prevents later skip; valid retry draws and suppresses once",atomic && g->vertices()==2 && g->skipped_primitives()==1 && g->pixel_writes()==1 && g->registers()[5]==xy(3,4));

    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,0,12);kick(*g,0,0);kick(*g,8,0);kick(*g,0,8,3);
    put(c,data,tag(1,2,1),0x5d);put(c,data+16,xy(8,8),1);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,2);const auto staged=full(c,*g,*d);
    atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+24,8,xy(8,16));
    check("DMA rollback preserves committed skip history and shared vertices for retry",atomic && c.write(GifDma::chcr_address,4,0x101) && g->skipped_primitives()==2 && g->primitives()==3 && g->pending_vertices()==2 && g->pixel_writes()==36);

    // A skipped kick must use the same guest SQ bus path and delay-slot rules.
    g->reset();c.reset();c.attach_gif(g);g->push(tag(),5);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=packed_xy(2,3)[0];c.GPR.r[2].UD[1]=adc;
    c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);c.run(8);
    check("EE SQ in a taken delay slot accepts packed ADC without a CPU exception",c.stop==Stop::Break && c.instructions==3 && !c.exception_count && g->skipped_primitives()==1 && g->vertices()==1 && !g->pixel_writes());

    prepare_gif_adc_smoke(c,g,d);c.run(1000);check("Nested ADC/XYZ3 guest matches every analytic pixel and all four skipped primitives",verify_gif_adc_smoke(c,*g,*d));

    prepare_gif_adc_smoke(c,g,d);c.write(last+48,8,u64(1));c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);const auto before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xy(58,60));
    check("Late nested-DMA failure rolls back suppressed counts, pixels, caches and return stack",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));

    prepare_gif_adc_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_adc_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_adc_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_adc_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("ADC guest matches public step/budgets and leaves zero/stopped device work unchanged",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_adc_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_adc_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_adc_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[28*64+32]^=1;negative &= !verify_gif_adc_smoke(c,*g,*d);pixels[28*64+32]^=1;
    prepare_gif_adc_smoke(c,g,d);c.write(data+21*16+8,8,0);c.run(1000);negative &= !verify_gif_adc_smoke(c,*g,*d);
    check("ADC verifier rejects wrong count/attachment/pixel and a removed bridge skip bit",negative);
    return stats;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,root=data+0x400,last=root+0x100,sub2=root+0x300;
using Quad=std::array<u64,2>;
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 alpha(unsigned a=0,unsigned b=1,unsigned c=0,unsigned d=1,unsigned fix=0){return a|(b<<2)|(c<<4)|(d<<6)|(u64(fix)<<32);}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60)|(pre ? u64(1)<<46:0)|(u64(prim)<<47);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return u64(count)|(u64(id)<<28)|(u64(addr)<<32);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool kick(GifGs& g,unsigned x,unsigned y,bool skip=false){return ad(g,skip ? 0xd:5,xy(x,y));}
bool vertex(GifGs& g,unsigned x,unsigned y,u32 rgba){return ad(g,1,color(rgba)) && kick(g,x,y);}
void put(Cpu& c,u32 at,u64 low,u64 high){c.write(at,8,low);c.write(at+8,8,high);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
// Independent exact-dyadic oracle: all intermediates are below 2^17 and
// division by 128 is exact in double. No production signed-division helper.
u32 oracle(u32 src,u32 dst,u64 cfg,bool clamp=true){
    const unsigned A=unsigned(cfg&3),B=unsigned((cfg>>2)&3),C=unsigned((cfg>>4)&3),D=unsigned((cfg>>6)&3);
    const double factor=C==0 ? double(src>>24):C==1 ? double(dst>>24):double((cfg>>32)&255);
    u32 out=src&0xff000000u;
    for(unsigned sh=0;sh<24;sh+=8){const double v[]={double((src>>sh)&255),double((dst>>sh)&255),0.0};int n=int(std::floor((v[A]-v[B])*factor/128.0)+v[D]);
        if(clamp)n=std::clamp(n,0,255);else{n%=256;if(n<0)n+=256;}out|=u32(n)<<sh;}
    return out;
}
u32 paint(GifGs& g,u32 src,u32 dst,u64 cfg=0x44,bool clamp=true){
    if(!ad(g,0,0) || !vertex(g,0,0,dst) || !ad(g,0x42,cfg) || !ad(g,0x46,clamp) || !ad(g,0,0x40) || !vertex(g,0,0,src))return 0xdeadbeef;
    return g.pixels()[0];
}
bool fill(GifGs& g,u32 rgba){return ad(g,0,6) && vertex(g,0,0,rgba) && kick(g,64,64);}
u32 convex_over(u32 src,u32 dst){
    // Demo alpha is 0..128: direct positive weighted sums, not the
    // production subtract/shift/add formula. Alpha itself comes from source.
    const unsigned a=src>>24;u32 out=src&0xff000000u;
    for(unsigned sh=0;sh<24;sh+=8)out|=(((src>>sh)&255)*a+((dst>>sh)&255)*(128-a))/128<<sh;
    return out;
}
u32 reference(unsigned x,unsigned y){
    u32 out=0xff282018;
    if(x>=6 && x<38 && y>=6 && y<34)out=0x802040e0;
    if(x>=22 && x<58 && y>=18 && y<46)out=convex_over(0x4040d840,out);
    if(x>=6 && x<58 && y>=26 && y<58 && int(13*y)-int(8*x)>=288){
        const unsigned a=1495-26*y,b=16*x-88,c=26*y-16*x-575;u32 src=0;
        for(unsigned sh=0;sh<32;sh+=8)src|=((a*((0x20c060d8u>>sh)&255)+b*((0x60e08048u>>sh)&255)+c*((0x8060c0e8u>>sh)&255))/832)<<sh;
        out=convex_over(src,out);
    }
    if(y==60 && x>=6 && x<58)out=convex_over((u32((x-6)*128/52)<<24)|0xffffff,out);
    if(x==58 && y==60)out=0xffe0f050;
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
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=28 || g.tags()!=5 || g.packets()!=1 || g.writes()!=33 || g.ad_writes()!=10 || g.reglist_writes()!=23 || g.vertices()!=12 || g.primitives()!=6 || g.skipped_primitives() || g.pixel_writes()!=6885 || g.blended_pixels()!=1892
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(58,60) || g.registers()[0x18] || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_blend_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    std::vector<Quad> packet={{tag(10,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{0x44,0x42},{1,0x46},{6,0},{color(0xff282018),1},{xy(0,0),5},{xy(64,64),5},
        {tag(2,4,1,false),0x5510},{6,color(0x802040e0)},{xy(6,6),xy(38,34)},{0x46,color(0x4040d840)},{xy(22,18),xy(58,46)},
        {tag(1,7,1,false),0x5151510},{0x4b,color(0x20c060d8)},{xy(6,26),color(0x60e08048)},{xy(58,58),color(0x8060c0e8)},{xy(6,58),~u64(0)},
        {tag(1,5,1,false),0x51510},{0x49,color(0x00ffffff)},{xy(6,60),color(0x80ffffff)},{xy(58,60),~u64(0)},
        {tag(1,3,1),0x510},{0,color(0xffe0f050)},{xy(58,60),~u64(0)}};
    if(packet.size()!=28)return false;
    for(unsigned n=0;n<28;++n)put(c,data+n*16,packet[n][0],packet[n][1]);
    put(c,root,dma_tag(5,10,root+0x200),~u64(0));copy(c,root+16,data,10);put(c,root+176,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,15,data+160),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+400,3);
    return true;
}
bool verify_gif_blend_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==28 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_blend_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_blend_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[230];std::snprintf(line,sizeof(line),"GIF BLEND DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF BLEND GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu blend=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),
        static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_blend_smoke(c,*g,*d);emit(context,ok ? "GIF BLEND SMOKE PASS":"GIF BLEND SMOKE FAIL");return ok;
}
TestStats gif_blend_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[210];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    g->reset();check("Reset selects source-alpha over, COLCLAMP=1 and clears blend diagnostics",g->registers()[0x42]==0x44 && g->registers()[0x46]==1 && !g->blended_pixels());

    bool modes=true;for(unsigned prim:{0u,1u,2u,3u,4u,5u,6u,9u,10u,11u,12u,13u})for(unsigned wire=0;wire<4;++wire){g->reset();prim|=0x40;if(!wire)modes &= ad(*g,0,prim);else if(wire<3)modes &= g->push(tag(1,1,wire==1 ? 0:1),0) && g->push(prim,0);else modes &= g->push(tag(1,1,0,true,true,prim),0xf) && g->push(0,0);modes &= g->registers()[0]==prim;}
    check("ABE enables all supported flat/IIP primitive modes through every PRIM wire path",modes);

    bool fields=true;g->reset();for(unsigned A=0;A<3;++A)for(unsigned B=0;B<3;++B)for(unsigned C=0;C<3;++C)for(unsigned D=0;D<3;++D)for(unsigned fix:{0u,1u,128u,255u}){const u64 cfg=alpha(A,B,C,D,fix);fields &= ad(*g,0x42,cfg) && g->registers()[0x42]==cfg;}
    for(unsigned bit=0;bit<64;++bit)if(!(bit<8 || (bit>=32 && bit<40))){g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(u64(1)<<bit,0x42) && state(*g)==before;}
    for(u64 bad:{u64(3),u64(3)<<2,u64(3)<<4,u64(3)<<6}){g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(bad,0x42) && state(*g)==before;}
    for(u64 value:{u64(0),u64(1)}){g->reset();fields &= ad(*g,0x46,value) && g->registers()[0x46]==value;}
    for(unsigned bit=1;bit<64;++bit){g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(u64(1)<<bit,0x46) && state(*g)==before;}
    check("ALPHA selector/FIX combinations and COLCLAMP fields validate before effects",fields);

    bool defaults=true;for(unsigned a:{0u,1u,64u,127u,128u,129u,255u}){g->reset();const u32 src=(a<<24)|0x0031c9e7,dst=0x8048a010;defaults &= paint(*g,src,dst)==oracle(src,dst,0x44) && g->blended_pixels()==1;}
    check("Default source alpha uses 128 as unity, including extrapolation above 128",defaults);

    bool equations=true;const u32 sources[]={0x00112233,0x40e08020,0x80ff00ff,0xff01fe7f},destinations[]={0xfffefdfc,0x80808080,0x40010203,0x0000ffff};
    for(unsigned A=0;A<3;++A)for(unsigned B=0;B<3;++B)for(unsigned C=0;C<3;++C)for(unsigned D=0;D<3;++D)for(unsigned fix:{0u,1u,64u,127u,128u,255u})for(unsigned n=0;n<4;++n)for(bool clamp:{false,true}){const u64 cfg=alpha(A,B,C,D,fix);equations &= paint(*g,sources[n],destinations[n],cfg,clamp)==oracle(sources[n],destinations[n],cfg,clamp);}
    check("Every ALPHA equation and clamp mode matches an exact-dyadic floor oracle",equations);

    bool halves=true;for(unsigned s=0;s<256;++s)for(unsigned t=0;t<256;++t)halves &= paint(*g,0x40aa5500u|s,0x8055aa00u|t,alpha(0,1,2,1,64))==(0x407f7f00u|((s+t)/2));
    check("All 65536 source/destination byte pairs match independent half-average identities",halves);

    bool factors=true;for(unsigned a=0;a<256;++a){const u32 src=(a<<24)|0x00d81090,dst=(a<<24)|0x0020e040;const u32 expected=oracle(src,dst,alpha());factors &= paint(*g,src,dst,alpha())==expected && paint(*g,src,dst,alpha(0,1,1,1))==expected && paint(*g,src,dst,alpha(0,1,2,1,a))==expected;}
    check("All 256 source-alpha, destination-alpha and FIX coefficients agree when equal",factors);

    bool floor=paint(*g,0x40010101,0x80010101,alpha(2,0,2,1,1))==0x40000000;
    for(unsigned value:{1u,127u,128u,129u,255u})for(unsigned fix:{1u,127u,128u,129u,255u}){const u32 src=0x40000000u|value|(value<<8)|(value<<16);const u64 cfg=alpha(2,0,2,1,fix);floor &= paint(*g,src,0x80030303,cfg,false)==oracle(src,0x80030303,cfg,false);}
    check("Negative nonintegral products floor before D is added, including -1/128",floor);

    bool limits=paint(*g,0x40ffffff,0x80808080,alpha(0,2,2,1,255))==0x40ffffff && paint(*g,0x40ffffff,0x80808080,alpha(0,2,2,1,255),false)==0x407c7c7c
        && paint(*g,0x40ffffff,0x80808080,alpha(2,0,2,2,255))==0x40000000 && paint(*g,0x40ffffff,0x80808080,alpha(2,0,2,2,255),false)==0x40030303;
    check("COLCLAMP selects exact saturation versus modulo-256 underflow/overflow",limits);

    bool alpha_out=true;for(unsigned a:{0u,1u,127u,128u,255u}){const u32 src=(a<<24)|0x00010203;alpha_out &= paint(*g,src,0x05776655,alpha(1,1,2,1,255))==((a<<24)|0x00776655);}
    check("Output alpha always comes from shaded source, independently of RGB selectors",alpha_out);

    bool shaded=true;for(unsigned prim:{9u,11u}){g->reset();GifGs source;fill(*g,0x80402010);for(GifGs* out:{g.get(),&source}){ad(*out,0,prim|(out==g.get() ? 0x40:0));vertex(*out,2,2,0x204080c0);vertex(*out,10,2,0x60c04080);if(prim==11)vertex(*out,2,10,0x8040c080);}
        for(unsigned n=0;n<4096;++n)shaded &= g->pixels()[n]==(source.pixels()[n]!=0xff000000 ? oracle(source.pixels()[n],0x80402010,0x44):0x80402010u);
        shaded &= g->blended_pixels()==source.pixel_writes();}
    check("IIP line/triangle source alpha is interpolated before blending each pixel",shaded);

    bool masks=true;for(u32 mask:{0u,0xffffffffu,0xffff0000u,0xff00ff00u,0x00ff00ffu}){g->reset();ad(*g,0,0);vertex(*g,0,0,0x40102030);ad(*g,0x42,alpha(0,1,1,1));ad(*g,0x4c,(u64(mask)<<32)|0x10000);ad(*g,0,0x40);vertex(*g,0,0,0x80e0c0a0);const u32 blend=oracle(0x80e0c0a0,0x40102030,alpha(0,1,1,1));masks &= g->pixels()[0]==((0x40102030u&mask)|(blend&~mask)) && g->blended_pixels()==1;}
    check("FRAME mask applies after blending from the previous destination RGBA",masks);

    g->reset();ad(*g,0x40,(u64(3)<<16)|(u64(3)<<48));ad(*g,0x18,u64(16));ad(*g,0,0x40);vertex(*g,0,0,0x80442211);vertex(*g,8,8,0x80442211);ad(*g,1,color(0x80442211));kick(*g,2,2,true);vertex(*g,2,2,0x80442211);
    check("Clipping and ADC/XYZ3 skip suppress blend work before accepted masked pixel writes",g->pixel_writes()==1 && g->blended_pixels()==1 && g->skipped_primitives()==1 && g->pixels()[2*64+1]==0x80442211);

    bool paths=true;for(unsigned prim:{0u,1u,2u,3u,4u,5u,6u,9u,10u,11u,12u,13u}){g->reset();GifGs plain;ad(*g,0x42,alpha(0,0,2,0,255));for(GifGs* out:{g.get(),&plain}){ad(*out,0,prim|(out==g.get() ? 0x40:0));vertex(*out,2,2,0x204080c0);vertex(*out,10,10,0x60c04080);vertex(*out,2,10,0x8040c080);vertex(*out,10,2,0xff808080);}paths &= g->pixels()==plain.pixels() && g->pixel_writes()==plain.pixel_writes() && g->blended_pixels()==plain.pixel_writes();}
    check("The identity equation preserves every supported primitive and its raw RGBA",paths);

    g->reset();ad(*g,0,0x4b);vertex(*g,2,2,0x204080c0);vertex(*g,10,2,0x60c04080);bool cache=g->pending_vertices()==2 && !g->blended_pixels();ad(*g,0x42,alpha(0,0,2,0));vertex(*g,2,10,0x8040c080);GifGs plain;ad(plain,0,11);vertex(plain,2,2,0x204080c0);vertex(plain,10,2,0x60c04080);vertex(plain,2,10,0x8040c080);
    check("ALPHA changes preserve cached vertices/colors and apply at draw completion",cache && g->pixels()==plain.pixels() && g->blended_pixels()==28);

    c.attach_gif(g);const auto retained=state(*g);c.reset();bool lifecycle=state(*g)==retained;ad(*g,0,0x46);kick(*g,2,2);lifecycle &= g->pending_vertices()==1;g->push(tag(0,1,0,true,true,6),0xf);lifecycle &= g->pending_vertices()==1;g->push(tag(1,1,0,true,true,6),0xf);lifecycle &= !g->pending_vertices() && g->push(0,0) && g->blended_pixels()==28;g->reset();
    check("CPU reset, ABE PRIM/PRE transitions and GS reset preserve or clear blend state correctly",lifecycle && !g->blended_pixels() && g->registers()[0x42]==0x44 && g->registers()[0x46]==1);

    ad(*g,0,0x40);ad(*g,1,color(0x80442211));g->push(tag(1,2,1),0x05);auto before=state(*g);bool atomic=!g->push(xy(2,2),7) && state(*g)==before && g->push(xy(2,2),0);
    check("REGLIST rejects its second value before first-half blend/counter effects",atomic && g->blended_pixels()==1 && g->pixels()[2*64+2]==0x80442211);

    g->reset();ad(*g,0,0x4a);vertex(*g,2,2,0x404080c0);g->push(tag(),0xe);before=state(*g);bool retry=!g->push(3,0x42) && state(*g)==before && g->push(alpha(0,2,2,2,128),0x42);vertex(*g,10,2,0x80c08040);
    check("Rejected ALPHA leaves a colored strip prefix intact for state and endpoint retry",retry && g->blended_pixels()==8 && g->pixels()[2*64+2]==0x404080c0);

    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,0,0x40);vertex(*g,50,50,0x80442211);ad(*g,0,0x4a);vertex(*g,2,2,0x80442211);put(c,data,tag(2),0xe);put(c,data+16,xy(10,2),5);put(c,data+32,3,0x42);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,3);const auto staged=full(c,*g,*d);
    atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+32,8,0x44);
    check("DMA rollback/retry retains committed pixels/blend count and a pending colored endpoint",atomic && c.write(GifDma::chcr_address,4,0x101) && g->blended_pixels()==9 && g->pixel_writes()==9 && g->pending_vertices()==1 && g->pixels()[2*64+2]==0x80442211);

    bool slots=true;for(bool skip:{false,true}){g->reset();c.reset();c.attach_gif(g);ad(*g,0,0x40);ad(*g,1,color(0x80442211));g->push(tag(),5);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=u64(2*16)|(u64(3*16)<<32);c.GPR.r[2].UD[1]=skip ? u64(1)<<47:0;c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);c.run(8);slots &= c.stop==Stop::Break && c.instructions==3 && !c.exception_count && g->blended_pixels()==(skip ? 0:1) && g->pixel_writes()==(skip ? 0:1);}
    check("Guest SQ delay slots blend or skip through the existing CPU/GIF bus",slots);

    prepare_gif_blend_smoke(c,g,d);c.run(1000);check("Nested blend guest matches every independent layered reference pixel and counter",verify_gif_blend_smoke(c,*g,*d));

    prepare_gif_blend_smoke(c,g,d);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xy(58,60));
    check("Late nested-DMA failure rolls back blended layers, registers, diagnostics and stack",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));

    prepare_gif_blend_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_blend_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_blend_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_blend_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Blend guest matches step/budgets and zero/stopped device work",budgets && full(c,*g,*d)==expected);

    bool negative=verify_gif_blend_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_blend_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_blend_smoke(c,*g,*d);c.attach_gif_dma(d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[20*64+24]^=1;negative &= !verify_gif_blend_smoke(c,*g,*d);pixels[20*64+24]^=1;
    prepare_gif_blend_smoke(c,g,d);c.write(root+6*16,8,alpha(0,1,2,1,0));c.run(1000);negative &= !verify_gif_blend_smoke(c,*g,*d);check("Blend verifier rejects wrong work/attachment/pixel and an altered ALPHA equation",negative);
    return stats;
}
} // namespace vitasx2

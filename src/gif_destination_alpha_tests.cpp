// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x4000,root=base+0x1400,last=root+0x100,sub2=root+0x300;
using Quad=std::array<u64,2>;
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true){return loops|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return count|(u64(id)<<28)|(u64(addr)<<32);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool kick(GifGs& g,unsigned x,unsigned y,bool skip=false){return ad(g,skip ? 0xd:5,xy(x,y));}
bool vertex(GifGs& g,unsigned x,unsigned y,u32 rgba){return ad(g,1,color(rgba)) && kick(g,x,y);}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
bool accepts(unsigned op,unsigned a,unsigned ref){constexpr unsigned relations[]={0,7,1,3,2,6,4,5};return (relations[op]>>(a<ref ? 0:a==ref ? 1:2))&1;}
u32 blend(u32 src,u32 dst,u64 cfg=0x44,bool clamp=true){
    const unsigned A=unsigned(cfg&3),B=unsigned((cfg>>2)&3),C=unsigned((cfg>>4)&3),D=unsigned((cfg>>6)&3);
    const double a=C==0 ? double(src>>24):C==1 ? double(dst>>24):double((cfg>>32)&255);u32 out=src&0xff000000u;
    for(unsigned sh=0;sh<24;sh+=8){const double v[]={double((src>>sh)&255),double((dst>>sh)&255),0};int n=int(std::floor((v[A]*a-v[B]*a+v[D]*128)/128));
        if(clamp)n=std::clamp(n,0,255);else{n%=256;if(n<0)n+=256;}out|=u32(n)<<sh;}
    return out;
}
u32 paint(GifGs& g,u32 src,u32 dst,u64 cfg,bool abe=false,bool pabe=false,bool fba=false,u32 mask=0,u64 equation=0x44){
    if(!ad(g,0x47,0) || !ad(g,0x49,0) || !ad(g,0x4a,0) || !ad(g,0x4c,0x10000) || !ad(g,0,0) || !vertex(g,0,0,dst)
        || !ad(g,0x47,cfg) || !ad(g,0x49,pabe) || !ad(g,0x4a,fba) || !ad(g,0x42,equation) || !ad(g,0x4c,(u64(mask)<<32)|0x10000) || !ad(g,0,abe ? 0x40:0) || !vertex(g,0,0,src))return 0xdeadbeef;
    return g.pixels()[0];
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
// Independent demo equation: its source channels exceed background channels,
// so all weighted numerators stay nonnegative even when alpha exceeds 128.
u32 demo_blend(u32 src){
    const unsigned a=src>>24;u32 out=src&0xff000000u;
    for(unsigned sh=0;sh<24;sh+=8){const unsigned s=(src>>sh)&255,d=(0x00282018u>>sh)&255;out|=std::min(255u,(s*a-d*(a-128))/128)<<sh;}
    return out;
}
u32 reference(unsigned x,unsigned y){
    u32 out=0x00282018;
    if(x>=4 && x<60 && y>=4 && y<30){
        out=x<32 ? 0x204060c0:0xa04060c0;
        if(x<32 && y>=6 && y<16)out=0x4018d8e0;
        if(x>=32 && y>=18 && y<28)out=0x40e0c040;
    }
    if(x>=4 && x<60 && y>=36 && y<54){const unsigned a=(2*x-7)*255/112;const u32 src=(a<<24)|0x00e0c040;out=x<32 ? src:demo_blend(src);}
    if(x>=4 && x<60 && y==58){const unsigned a=(x-4)*255/56;const u32 src=(a<<24)|0x003080b0;out=(a<128 ? src:demo_blend(src))|0x80000000u;}
    if(x==60 && y==60)out=0xffe0f050;
    return out;
}
std::vector<Quad> packet(){
    std::vector<Quad> v={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},
        {6,0},{color(0x00282018),1},{xy(0,0),5},{xy(64,64),5},
        {color(0x204060c0),1},{xy(4,4),5},{xy(60,30),5},
        {1,0x4a},{(u64(0x00ffffff)<<32)|0x10000,0x4c},{color(0x204060c0),1},{xy(32,4),5},{xy(60,30),5},{0,0x4a},{0x10000,0x4c},
        {0x4000,0x47},{color(0x4018d8e0),1},{xy(4,6),5},{xy(60,16),5},
        {0xc000,0x47},{color(0x40e0c040),1},{xy(4,18),5},{xy(60,28),5},
        {0,0x47},{1,0x49},{0x4b,0}};
    for(auto p:std::array<std::array<unsigned,3>,6>{{{4,36,0},{60,36,255},{4,54,0},{60,36,255},{60,54,255},{4,54,0}}}){
        v.push_back({color((p[2]<<24)|0x00e0c040),1});v.push_back({xy(p[0],p[1]),5});
    }
    for(Quad q:std::vector<Quad>{{1,0x4a},{0x49,0},{color(0x003080b0),1},{xy(4,58),5},{color(0xff3080b0),1},{xy(60,58),5},{0,0x49},{0,0x4a}})v.push_back(q);
    std::vector<Quad> out={{tag(unsigned(v.size()),1,0,false),0xe}};for(auto q:v)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xy(60,60),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=57 || g.tags()!=2 || g.packets()!=1 || g.writes()!=56 || g.ad_writes()!=53 || g.reglist_writes()!=3
        || g.vertices()!=19 || g.primitives()!=9 || g.skipped_primitives() || g.pixel_writes()!=7905 || g.blended_pixels()!=531
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[5]!=xy(60,60) || g.registers()[0x18] || g.registers()[0x47] || g.registers()[0x49] || g.registers()[0x4a]
        || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(g.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_destination_alpha_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=57)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,12,root+0x200),~u64(0));copy(c,root+16,data,12);put(c,root+208,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-15,data+192),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_destination_alpha_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==57 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_destination_alpha_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_destination_alpha_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    char line[240];std::snprintf(line,sizeof(line),"GIF DEST ALPHA DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF DEST ALPHA GS tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu vertices=%llu prim=%llu pixels=%llu blend=%llu hash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->packets()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->ad_writes()),static_cast<unsigned long long>(g->reglist_writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_destination_alpha_smoke(c,*g,*d);emit(context,ok ? "GIF DEST ALPHA SMOKE PASS":"GIF DEST ALPHA SMOKE FAIL");return ok;
}
TestStats gif_destination_alpha_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    g->reset();check("Reset disables destination alpha test, PABE and FBA",!g->registers()[0x47] && !g->registers()[0x49] && !g->registers()[0x4a]);
    bool fields=true;for(unsigned cfg=0;cfg<0x10000;++cfg)fields &= ad(*g,0x47,cfg) && g->registers()[0x47]==cfg;
    for(unsigned bit=16;bit<64;++bit){g->reset();g->push(tag(),0xe);const auto before=state(*g);fields &= !g->push(u64(1)<<bit,0x47) && state(*g)==before && g->push(0xffff,0x47);}
    check("All 65536 alpha TEST values retain; depth and reserved bits still reject atomically",fields);
    fields=true;for(unsigned reg:{0x49u,0x4au}){for(unsigned bit=1;bit<64;++bit){g->reset();ad(*g,reg,1);g->push(tag(),0xe);const auto before=state(*g);fields &= !g->push(u64(1)<<bit,reg) && state(*g)==before && g->push(0,reg);}for(unsigned value:{0u,1u})fields &= ad(*g,reg,value) && g->registers()[reg]==value;}
    for(unsigned reg:{0x48u,0x4bu}){g->reset();g->push(tag(),0xe);auto before=state(*g);fields &= !g->push(1,reg) && state(*g)==before;}
    check("PABE/FBA_1 accept only bit zero; context two and reserved registers remain unsupported",fields);
    bool date=true;for(unsigned da=0;da<256;++da)for(unsigned datm=0;datm<2;++datm)for(bool enable:{false,true}){
        g->reset();const u32 src=0x40705030,dst=(da<<24)|0x00201080;const bool pass=!enable || (da>=128)==bool(datm);const u64 cfg=(u64(datm)<<15)|(enable ? 0x4000:0);
        date &= paint(*g,src,dst,cfg)==(pass ? src:dst) && g->pixel_writes()==unsigned(1+pass) && g->primitives()==2;
    }
    check("DATE/DATM compare all 256 destination alpha bytes; disabled DATE ignores DATM",date);
    bool independent=true;for(unsigned a=0;a<256;++a)for(unsigned da:{0u,127u,128u,255u})for(unsigned datm=0;datm<2;++datm){const u32 src=(a<<24)|0x00705030,dst=(da<<24)|0x00201080;independent &= paint(*g,src,dst,0x4000|(datm<<15))==((da>=128)==bool(datm) ? src:dst);}
    check("Destination comparison ignores source alpha and ATE when selecting DATM",independent);
    bool combined=true;for(unsigned op=0;op<8;++op)for(unsigned fail=0;fail<4;++fail)for(unsigned a:{0u,63u,64u,127u,128u,255u})for(unsigned da:{0u,127u,128u,255u})for(unsigned datm=0;datm<2;++datm){
        g->reset();const u32 src=(a<<24)|0x00705030,dst=(da<<24)|0x00201080;const bool dp=(da>=128)==bool(datm),sp=accepts(op,a,64),write=dp && (sp || fail==1 || fail==3);u32 expected=write ? src:dst;if(dp && !sp && fail==3)expected=(src&0xffffff)|(dst&0xff000000);
        combined &= paint(*g,src,dst,1|(op<<1)|(64<<4)|(fail<<12)|0x4000|(datm<<15))==expected && g->pixel_writes()==unsigned(1+write);
    }
    check("Every ATST/AFAIL combination respects DATE; FB_ONLY/RGB_ONLY cannot rescue rejected destinations",combined);
    g->reset();ad(*g,0x47,0xc000);ad(*g,0,0x40);ad(*g,0x4c,(u64(0xffffffff)<<32)|0x10000);vertex(*g,0,0,0x00442211); // reset alpha is FF: this one passes.
    const auto count=g->pixel_writes(),blends=g->blended_pixels();ad(*g,0x47,0x4000);vertex(*g,0,0,0x80442211);
    check("DATE rejection occurs before blending and mask handling even for a fully masked sample",g->pixel_writes()==count && g->blended_pixels()==blends && g->pixels()[0]==0xff000000);
    g->reset();ad(*g,0,0);ad(*g,0x47,0xc000);vertex(*g,0,0,0x00705030);vertex(*g,0,0,0x80ffffff);
    check("A successful DATE write can clear the alpha MSB and reject the next write",g->pixel_writes()==1 && g->pixels()[0]==0x00705030 && g->primitives()==2);
    bool pabe=true;for(unsigned a=0;a<256;++a)for(bool abe:{false,true})for(bool enable:{false,true}){g->reset();const u32 src=(a<<24)|0x00e0a040,dst=0x405080b0;const bool work=abe && (!enable || a>=128);pabe &= paint(*g,src,dst,0,abe,enable)==(work ? blend(src,dst):src) && g->blended_pixels()==unsigned(work);}
    check("PABE gates ABE using every raw source alpha byte, with the exact 127/128 transition",pabe);
    bool equations=true;for(unsigned a:{0u,1u,127u,128u,129u,255u})for(u64 eq:{u64(0x44),u64(0x54),u64(0x98),u64(0xa8)|(u64(64)<<32)})for(bool clamp:{false,true}){
        g->reset();ad(*g,0x46,clamp);const u32 src=(a<<24)|0x0001f080,dst=0x408010f0;
        equations &= paint(*g,src,dst,0,true,true,false,0,eq)==(a<128 ? src:blend(src,dst,eq,clamp));
    }
    check("PABE bypasses equations below 128 and preserves source/destination/FIX and clamp/wrap equations above it",equations);
    bool fba=true;for(unsigned a=0;a<256;++a){g->reset();const u32 src=(a<<24)|0x00705030;fba &= paint(*g,src,0x00201080,0,false,false,true)==(src|0x80000000u) && g->registers()[1]==color(src);}
    check("FBA forces only output alpha bit seven for all 256 source bytes without changing RGBAQ",fba);
    bool order=true;for(unsigned a:{0u,1u,63u,64u,127u,128u,129u,255u}){g->reset();const u32 src=(a<<24)|0x00e0a040,dst=0x405080b0;order &= paint(*g,src,dst,0,true,true,true)==((a<128 ? src:blend(src,dst))|0x80000000u) && g->blended_pixels()==unsigned(a>=128);}
    check("FBA is applied after PABE; forcing output alpha cannot enable a bypassed blend",order);
    bool source_test=true;for(unsigned a:{0u,1u,127u,128u,129u,255u}){g->reset();const u32 src=(a<<24)|0x00705030;source_test &= paint(*g,src,0x20201080,1|(2<<1)|(128<<4),false,false,true)==(a<128 ? src|0x80000000u:0x20201080u);}
    check("FBA does not alter source-alpha test inputs or force alpha on a KEEP rejection",source_test);
    bool dest_test=true;for(unsigned datm=0;datm<2;++datm)for(unsigned da:{0u,127u,128u,255u}){g->reset();const u32 src=0x00705030,dst=(da<<24)|0x00201080;dest_test &= paint(*g,src,dst,0x4000|(datm<<15),false,false,true)==((da>=128)==bool(datm) ? src|0x80000000u:dst);}
    check("FBA cannot alter the old destination alpha used by DATE",dest_test);
    bool masks=true;for(u32 mask:{0u,0xffffffffu,0x80000000u,0x7fffffffu,0xff00ff00u,0x00ff00ffu})for(unsigned fail=0;fail<4;++fail)for(bool pass:{false,true}){g->reset();const u32 src=0x40e0a040,dst=0x205080b0;const bool write=pass || fail==1 || fail==3;u32 expected=write ? blend(src,dst)|0x80000000u:dst;if(!pass && fail==3)expected=(expected&0xffffff)|(dst&0xff000000);expected=(dst&mask)|(expected&~mask);
        masks &= paint(*g,src,dst,1|(unsigned(pass)<<1)|(fail<<12),true,false,true,mask)==expected && g->blended_pixels()==unsigned(write);}
    check("FBA combines with FRAME masks while RGB_ONLY preserves alpha and KEEP/ZB_ONLY suppress work",masks);
    g->reset();ad(*g,0,0);ad(*g,0x4a,1);vertex(*g,0,0,0x00442211);ad(*g,0x4a,0);ad(*g,0x47,0xc000);vertex(*g,0,0,0x80553322);
    check("A prior FBA write supplies the alpha bit observed by the next DATE test",g->pixel_writes()==2 && g->pixels()[0]==0x80553322);
    bool shaded=true;for(unsigned prim:{9u,11u}){g->reset();GifGs plain;for(GifGs* out:{g.get(),&plain}){ad(*out,0,prim|(out==g.get() ? 0x40:0));if(out==g.get()){ad(*out,0x49,1);ad(*out,0x4a,1);}vertex(*out,2,2,0x004080c0);vertex(*out,10,2,0xffc04080);if(prim==11)vertex(*out,2,10,0xff40c080);}
        unsigned work=0;for(unsigned n=0;n<4096;++n){const u32 src=plain.pixels()[n];const bool hit=src!=0xff000000;shaded &= g->pixels()[n]==(hit ? ((src>>24)<128 ? src:blend(src,0xff000000u))|0x80000000u:src);work+=hit && (src>>24)>=128;}shaded &= g->blended_pixels()==work;}
    check("IIP interpolation feeds PABE before FBA for both lines and triangles",shaded);
    bool paths=true;for(unsigned prim:{0u,1u,2u,3u,4u,5u,6u,9u,10u,11u,12u,13u}){g->reset();GifGs plain;for(GifGs* out:{g.get(),&plain}){ad(*out,0,prim|(out==g.get() ? 0x40:0));if(out==g.get()){ad(*out,0x49,1);ad(*out,0x4a,1);ad(*out,0x42,0x20);}vertex(*out,2,2,0x204080c0);vertex(*out,10,10,0x60c04080);vertex(*out,2,10,0x8040c080);vertex(*out,10,2,0xff808080);}
        for(unsigned n=0;n<4096;++n)paths &= g->pixels()[n]==(plain.pixels()[n]|0x80000000u);
        paths &= g->pixel_writes()==plain.pixel_writes() && g->pending_vertices()==plain.pending_vertices();}
    check("Identity blend with PABE/FBA preserves coverage and assembly for every supported primitive",paths);
    g->reset();ad(*g,0,11);vertex(*g,2,2,0x004080c0);vertex(*g,10,2,0xffc04080);const auto pending=g->pending_vertices();ad(*g,0x49,1);ad(*g,0x4a,1);ad(*g,0x47,0x4000);vertex(*g,2,10,0xff40c080);
    check("DATE/PABE/FBA changes preserve pending vertices and apply at draw completion",pending==2 && !g->pending_vertices() && g->primitives()==1 && !g->pixel_writes());
    c.attach_gif(g);const auto retained=state(*g);c.reset();bool lifecycle=state(*g)==retained;g->reset();
    check("CPU reset retains alpha controls while explicit GS reset clears all three",lifecycle && !g->registers()[0x47] && !g->registers()[0x49] && !g->registers()[0x4a]);
    ad(*g,0x49,1);ad(*g,0x4a,1);ad(*g,1,color(0x00442211));g->push(tag(1,2,1),0x05);auto before=state(*g);bool atomic=!g->push(xy(2,2),7) && state(*g)==before && g->push(xy(2,2),0);
    check("REGLIST rejection leaves PABE/FBA output and parser state unchanged for retry",atomic && g->pixels()[2*64+2]==0x80442211 && g->pixel_writes()==1);
    g->reset();ad(*g,0,0x4a);vertex(*g,2,2,0x00442211);g->push(tag(),0xe);before=state(*g);atomic=!g->push(2,0x49) && state(*g)==before && g->push(1,0x49);vertex(*g,10,2,0xffc04080);
    check("Invalid alpha control preserves a colored strip prefix for corrected control/endpoint retry",atomic && g->primitives()==1 && g->pixel_writes()==8 && g->pending_vertices()==1);
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,1,color(0x00442211));put(c,data,tag(5),0xe);put(c,data+16,1,0x4a);put(c,data+32,xy(2,2),5);put(c,data+48,0xc000,0x47);put(c,data+64,1,0x49);put(c,data+80,2,0x4a);
    c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,6);const auto staged=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+80,8,0);
    check("DMA rollback/retry includes DATE/PABE/FBA, forced alpha and stream diagnostics",atomic && c.write(GifDma::chcr_address,4,0x101) && g->pixels()[2*64+2]==0x80442211 && g->pixel_writes()==1 && g->registers()[0x47]==0xc000 && g->registers()[0x49]==1 && !g->registers()[0x4a]);
    bool slots=true;for(unsigned reg:{0x49u,0x4au}){g->reset();c.reset();c.attach_gif(g);g->push(tag(),0xe);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=1;c.GPR.r[2].UD[1]=reg;c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);c.run(8);slots &= c.stop==Stop::Break && c.instructions==3 && !c.exception_count && g->registers()[reg]==1 && g->ad_writes()==1;}
    check("Guest SQ delay slots commit PABE/FBA control writes through the CPU/GIF port",slots);
    g->reset();ad(*g,0x49,1);ad(*g,0x4a,1);ad(*g,0,0x40);ad(*g,0x40,(u64(3)<<16)|(u64(3)<<48));vertex(*g,8,8,0x80442211);ad(*g,1,color(0x80442211));kick(*g,2,2,true);
    check("Scissor and ADC suppression do not write forced alpha or evaluate blending",!g->pixel_writes() && !g->blended_pixels() && g->skipped_primitives()==1 && g->pixels()[2*64+2]==0xff000000);
    prepare_gif_destination_alpha_smoke(c,g,d);c.run(1000);check("Nested destination-alpha guest matches all 4096 independent mask/PABE/FBA reference words",verify_gif_destination_alpha_smoke(c,*g,*d));
    prepare_gif_destination_alpha_smoke(c,g,d);c.write(last+48,8,u64(1)<<32);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xy(60,60));
    check("Late nested-DMA failure rolls back destination alpha and control state; corrected replay succeeds",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_destination_alpha_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_destination_alpha_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_destination_alpha_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_destination_alpha_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Destination-alpha guest matches step/budgets 1..20 and zero/stopped device work",budgets && full(c,*g,*d)==expected);
    bool negative=verify_gif_destination_alpha_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_destination_alpha_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_destination_alpha_smoke(c,*g,*d);c.attach_gif_dma(d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[4*64+40]^=0x80000000u;negative &= !verify_gif_destination_alpha_smoke(c,*g,*d);pixels[4*64+40]^=0x80000000u;
    prepare_gif_destination_alpha_smoke(c,g,d);c.write(data+16*16,8,0);c.run(1000);negative &= !verify_gif_destination_alpha_smoke(c,*g,*d);check("Verifier rejects wrong work, missing DMA, altered saved alpha and a disabled FBA stamp",negative);
    return stats;
}
} // namespace vitasx2

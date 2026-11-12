// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
using Quad=std::array<u64,2>;
constexpr u32 base=0x100000,data=base+0x4000,root=base+0x1400,last=root+0x100,sub2=root+0x300;
constexpr u32 fog_color=0x00c08040;
u64 tag(unsigned n=1,unsigned nr=1,unsigned fmt=0,bool eop=true){return n|(eop?0x8000:0)|(u64(nr)<<60)|(u64(fmt)<<58);}
u64 xyz(unsigned x,unsigned y,u32 z=0){return x*16|(u64(y*16)<<16)|(u64(z)<<32);}
u64 xyzf(unsigned x,unsigned y,u32 z,unsigned f){return xyz(x,y,z&0xffffff)|(u64(f)<<56);}
u64 uv(unsigned u,unsigned v){return u|(u64(v)<<16);}
u64 fog(unsigned f){return u64(f)<<56;}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tex0(unsigned mode=1,bool tcc=true){return 128|(u64(1)<<14)|(u64(4)<<26)|(u64(4)<<30)|(u64(tcc)<<34)|(u64(mode)<<35);}
bool ad(GifGs& g,unsigned r,u64 v){return g.push(tag(),0xe)&&g.push(v,r);}
// Independent signed difference equation, including negative floor division.
u32 reference_fog(u32 c,u32 fc,unsigned f){u32 out=c&0xff000000u;for(unsigned sh=0;sh<24;sh+=8){const int a=(c>>sh)&255,b=(fc>>sh)&255,p=(a-b)*int(f);out|=u32(b+(p>=0?p/256:-((-p+255)/256)))<<sh;}return out;}
u32 pattern(unsigned u,unsigned v){return 0x80000000u|(16+15*u)|((16+15*v)<<8)|((((u/2+v/2)&1)?224u:48u)<<16);}
std::vector<u64> state(const GifGs& g){std::vector<u64> s={g.remaining(),g.packet_open(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining()};for(auto x:g.registers())s.push_back(x);for(auto x:g.pixels())s.push_back(x);for(auto x:g.depth())s.push_back(x);for(auto x:g.texture())s.push_back(x);return s;}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 v=0;c.read(from+n*8,8,v);c.write(to+n*8,8,v);}}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
std::vector<Quad> packet(){
    std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{fog_color,0x3d},{tex0(),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{(u64(128)<<32)|(u64(1)<<48),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(pattern(n%16,n/16))|(u64(pattern((n+1)%16,(n+1)/16))<<32),u64(pattern((n+2)%16,(n+2)/16))|(u64(pattern((n+3)%16,(n+3)/16))<<32)});
    std::vector<Quad> draw={{0x136,0},{color(0x80808080),1}};
    const unsigned modes[]={0,2,3};
    for(unsigned col=0;col<3;++col){const unsigned x=4+20*col;for(auto q:std::vector<Quad>{{modes[col],0x22},{0,3},{xyzf(x,4,100+col,255),4},{uv(256,256),3},{xyzf(x+16,24,100+col,255),4}})draw.push_back(q);}
    for(unsigned col=0;col<3;++col){const unsigned x=4+20*col;
        draw.push_back({modes[col],0x22});draw.push_back({0x133,0});draw.push_back({uv(128,128),3});
        for(auto v:std::vector<std::array<unsigned,3>>{{x,34,0},{x+16,34,255},{x,54,0},{x+16,34,255},{x+16,54,255},{x,54,0}})draw.push_back({xyzf(v[0],v[1],200+col,v[2]),4});
    }
    for(auto q:std::vector<Quad>{{3,0x22},{0,0},{color(0xff50e0f0),1},{xyzf(24,60,0xffffff,255),4},{2,0x22},{xyzf(4,60,0xffffff,255),4},{0,0x22}})draw.push_back(q);
    // Keep the first lower triangle pending across GIF tags.
    for(unsigned at=0;at<draw.size();){const unsigned n=at ? unsigned(draw.size())-at:21u;out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
std::array<u32,2> scene(unsigned x,unsigned y){
    u32 c=0xff282018,z=0;const unsigned modes[]={0,2,3};
    for(unsigned col=0;col<3;++col){const unsigned left=4+20*col;const bool visible=!modes[col]||(y%2)!=(modes[col]%2);
        if(x>=left&&x<left+16&&visible){
            if(y>=4&&y<24){c=reference_fog(pattern(x-left,2*(2*(y-4)+1)/5),fog_color,255);z=100+col;}
            if(y>=34&&y<54){c=reference_fog(pattern(8,8),fog_color,255*(2*(x-left)+1)/32);z=200+col;}
        }
    }
    if(x==24&&y==60){c=0xff50e0f0;z=0xffffff;}
    if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    if(g.qwords()!=136||g.tags()!=5||g.packets()!=1||g.writes()!=68||g.ad_writes()!=65||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=29||g.primitives()!=13||g.pixel_writes()!=5378||g.depth_writes()!=5378||g.blended_pixels()||g.texture_samples()!=1280||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(128,128);regs[5]=xyz(60,60,0xffffffff);regs[0xa]=fog(255);regs[6]=tex0();regs[8]=5;
    regs[0x3d]=fog_color;regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x50]=(u64(128)<<32)|(u64(1)<<48);regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<16&&y<16?pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_scanmask_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_scanmask_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==136&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_scanmask_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_scanmask_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[260];if(g){std::snprintf(s,sizeof(s),"GIF SCAN DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_scanmask_smoke(c,*g,*d);emit(context,ok?"GIF SCAN SMOKE PASS":"GIF SCAN SMOKE FAIL");return ok;}
TestStats gif_scanmask_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    auto kick=[](GifGs& out,unsigned x,unsigned y,u32 z=0,unsigned f=128,bool skip=false){return ad(out,skip?0xc:4,xyzf(x,y,z,f));};
    auto selected=[](unsigned mode,unsigned y){return mode==0||(y%2)!=(mode%2);};
    auto setup=[&](GifGs& out,unsigned prim=0){out.reset();return ad(out,0,prim)&&ad(out,1,color(0x8070c020))&&ad(out,0x3d,fog_color)&&ad(out,0x47,0x30000)&&ad(out,0x4e,2);};
    g->reset();bool fields=!g->registers()[0x22];for(unsigned mode:{0u,2u,3u})fields &= ad(*g,0x22,mode)&&g->registers()[0x22]==mode&&!g->vertices()&&!g->pixel_writes();
    check("Reset disables SCANMSK and selected A+D modes retain state without drawing",fields);
    bool strict=true;
    for(unsigned mode:{0u,2u,3u})for(unsigned bit=2;bit<64;++bit){g->reset();ad(*g,0x22,mode);g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(mode|(u64(1)<<bit),0x22)&&state(*g)==before&&g->push(mode,0x22);}
    g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(1,0x22)&&state(*g)==before&&g->push(3,0x22);
    check("Mode 1 and every reserved SCANMSK bit reject atomically with corrected retries",strict);
    bool rows=true;
    for(unsigned mode:{0u,2u,3u}){setup(*g);ad(*g,0x22,mode);for(unsigned y=0;y<64;++y)rows &= kick(*g,3,y,0x800000u+y)&&g->pixels()[y*64+3]==(selected(mode,y)?0x8070c020u:0xff000000u)&&g->depth()[y*64+3]==(selected(mode,y)?0x800000u+y:0);rows &= g->vertices()==64&&g->primitives()==64&&g->pixel_writes()==(mode?32:64)&&g->depth_writes()==g->pixel_writes()&&!g->skipped_primitives();}
    check("All 64 target rows select exact parity while preserving vertices and primitive counts",rows);
    bool descriptors=true;
    for(unsigned fmt:{0u,1u})for(unsigned desc:{2u,0x22u}){g->reset();const auto initial=state(*g);descriptors &= !g->push(tag(1,1,fmt),desc)&&state(*g)==initial;}
    check("SCANMSK remains A+D state rather than a new PACKED or REGLIST descriptor",descriptors);
    auto plain=std::make_shared<GifGs>();bool geometry=true;
    for(unsigned kind=0;kind<7;++kind)for(unsigned iip:{0u,8u})if(!iip||(kind>=1&&kind<=5))for(unsigned mode:{2u,3u}){
        setup(*g,kind|iip|32);setup(*plain,kind|iip|32);ad(*g,0x22,mode);unsigned n=0;
        for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}}){for(auto out:{g,plain}){ad(*out,1,color(0x80000000u|((n+1)*0x102030u)));kick(*out,xy[0],xy[1],123+n,37*n);}++n;}
        for(unsigned at=0;at<4096;++at){geometry &= g->pixels()[at]==(selected(mode,at/64)?plain->pixels()[at]:0xff000000u)&&g->depth()[at]==(selected(mode,at/64)?plain->depth()[at]:0);}
        geometry &= g->vertices()==plain->vertices()&&g->primitives()==plain->primitives()&&g->pending_vertices()==plain->pending_vertices()&&g->registers()[0xa]==plain->registers()[0xa];
    }
    check("Every selected geometry and flat/IIP fog path matches independent target-row filtering",geometry);
    // A one-texel upload makes all primitive/filter/UV combinations independent of texel addressing.
    auto upload_one=[&](GifGs& out){return ad(out,0x50,(u64(128)<<32)|(u64(1)<<48))&&ad(out,0x51,0)&&ad(out,0x52,1|(u64(1)<<32))&&ad(out,0x53,0)&&out.push(tag(1,0,2),0)&&out.push(0x804080c0,~u64(0));};
    bool texture=true;
    for(unsigned kind=0;kind<7;++kind)for(unsigned mode:{2u,3u})for(bool linear:{false,true}){
        for(auto out:{g,plain}){setup(*out,kind|0x130);upload_one(*out);ad(*out,6,128|(u64(1)<<14)|(u64(1)<<34)|(u64(1)<<35));ad(*out,0x14,linear?0x60:0);ad(*out,3,uv(16383,16383));}ad(*g,0x22,mode);
        for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}})for(auto out:{g,plain})kick(*out,xy[0],xy[1],123,128);
        u64 surviving=0;for(unsigned at=0;at<4096;++at){texture &= g->pixels()[at]==(selected(mode,at/64)?plain->pixels()[at]:0xff000000u);if(selected(mode,at/64)&&plain->pixels()[at]!=0xff000000u)++surviving;}
        // No overdraw in these six-vertex probes except independent point/line cases.
        texture &= g->texture_samples()==g->pixel_writes()&&g->texture_samples()<=plain->texture_samples()&&g->texture()==plain->texture()&&surviving>0;
    }
    check("Textured primitives and both filters skip masked rows before samples without changing upload storage",texture);
    bool offset=true;
    for(unsigned mode:{2u,3u})for(unsigned oy:{0u,1u,2u,3u}){setup(*g);ad(*g,0x22,mode);ad(*g,0x18,u64(oy*16)<<32);for(unsigned y=0;y<8;++y){kick(*g,2,y+oy,100+y);offset &= g->pixels()[y*64+2]==(selected(mode,y)?0x8070c020u:0xff000000u);}offset &= g->pixel_writes()==4;}
    check("Row parity uses target Y after XYOFFSET including odd offset values",offset);
    setup(*g);ad(*g,0x22,3);ad(*g,0x40,u64(2)|(u64(2)<<16)|(u64(3)<<32)|(u64(6)<<48));for(unsigned y=0;y<10;++y)kick(*g,2,y,99);
    check("Inclusive scissor and row masking intersect at the exact retained endpoints",g->pixel_writes()==2&&g->depth()[4*64+2]==99&&g->depth()[6*64+2]==99&&!g->depth()[3*64+2]);
    setup(*g,33);kick(*g,4,4,1,17);ad(*g,0x22,2);kick(*g,12,4,2,241);bool pending=!g->pixel_writes()&&!g->pending_vertices();ad(*g,0x22,3);kick(*g,4,6,3,17);kick(*g,12,6,4,241);
    for(unsigned n=0;n<8;++n)pending &= g->pixels()[6*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("SCANMSK changes between line vertices retain attributes and use completing-kick parity",pending&&g->pixel_writes()==8);
    setup(*g,35);kick(*g,0,0,1,0);kick(*g,8,0,2,255);ad(*g,0x22,2);bool triangle=g->pending_vertices()==2;kick(*g,0,8,3,0);
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)triangle &= g->pixels()[y*64+x]==((y%2==1&&x+y<7)?reference_fog(0x8070c020,fog_color,255*(2*x+1)/16):0xff000000u);
    check("Pending triangle fog and coverage survive mask changes without resetting assembly",triangle);
    bool afail=true;
    for(unsigned mode:{2u,3u})for(unsigned fail=0;fail<4;++fail){setup(*g);ad(*g,0x22,mode);ad(*g,0x47,0x30001|(fail<<12));for(unsigned y=0;y<2;++y)kick(*g,0,y,123);
        for(unsigned y=0;y<2;++y){const bool live=selected(mode,y);const u32 wanted=live&&fail==1?0x8070c020:live&&fail==3?0xff70c020:0xff000000;afail &= g->pixels()[64*y]==wanted&&g->depth()[64*y]==(live&&fail==2?123:0);}}
    check("Masked rows cannot be restored by any AFAIL color or depth route",afail);
    bool tests=true;
    for(u64 test:{u64(0x34000),u64(0x10000),u64(0x30000)}){setup(*g,0x130);upload_one(*g);ad(*g,0x22,2);ad(*g,0x47,test);kick(*g,0,0,0xffffffff);tests &= !g->texture_samples()&&!g->pixel_writes()&&!g->depth_writes();}
    check("Masked fragments perform no texture, DATE, alpha or depth write work",tests);
    setup(*g,96);ad(*g,0x22,2);ad(*g,0x4a,1);ad(*g,0x4c,(u64(0x00ff00ff)<<32)|0x10000);kick(*g,0,0,99);kick(*g,0,1,100);
    check("Blend, FBA and FRAME masking run only for surviving rows",g->pixels()[0]==0xff000000&&g->depth()[0]==0&&g->pixels()[64]==0x8000a000&&g->depth()[64]==100&&g->blended_pixels()==1&&g->pixel_writes()==1);
    setup(*g,33);kick(*g,4,4,1,17);ad(*g,0x22,3);before=state(*g);c.attach_gif(g);c.reset();bool lifecycle=state(*g)==before;kick(*g,12,4,2,241);lifecycle &= g->pixel_writes()==8;g->reset();lifecycle &= !g->registers()[0x22]&&!g->pending_vertices();
    check("CPU reset retains mask and pending geometry; GS reset restores unmasked state",lifecycle);
    setup(*g);ad(*g,0x50,(u64(128)<<32)|(u64(1)<<48));ad(*g,0x51,0);ad(*g,0x52,8|(u64(1)<<32));ad(*g,0x53,0);g->push(tag(1,0,2),0);g->push(1|(u64(2)<<32),3|(u64(4)<<32));ad(*g,0x22,3);bool image=g->upload_remaining()==4;g->push(tag(1,0,2),0);g->push(5|(u64(6)<<32),7|(u64(8)<<32));for(unsigned n=0;n<8;++n)image &= g->texture()[n]==n+1;
    check("Mask changes preserve a live IMAGE cursor and do not suppress texture uploads",image&&g->texture_uploads()==1&&!g->upload_active());
    setup(*g,33);ad(*g,0x22,3);kick(*g,4,4,1,17);g->push(tag(1,2,1),0x04);before=state(*g);bool atomic=!g->push(xyzf(12,4,2,241),7)&&state(*g)==before&&g->push(xyzf(12,4,2,241),0);
    check("REGLIST preflight keeps masked pending geometry atomic before a completing vertex",atomic&&g->pixel_writes()==8&&g->registers()[0x22]==3);
    setup(*g,33);d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);kick(*g,4,4,1,17);put(c,data,tag(3),0xe);put(c,data+16,3,0x22);put(c,data+32,xyzf(12,4,2,241),4);put(c,data+48,1,0x22);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);before=state(*g);
    atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+48,8,0);atomic &= c.write(GifDma::chcr_address,4,0x101);
    for(unsigned n=0;n<8;++n)atomic &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("Late normal DMA failure rolls back changed masks and pending attributes; retry draws once",atomic&&g->pixel_writes()==8&&!g->registers()[0x22]);
    prepare_gif_scanmask_smoke(c,g,d);c.run(1000);check("Nested mask guest matches independent complete color, Z, texture and exact work",verify_gif_scanmask_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_scanmask_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_scanmask_smoke(c,*g,*d);}prepare_gif_scanmask_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_scanmask_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("Mask guest agrees under step and budgets 1..20 with zero/stopped preservation",budgets);
    prepare_gif_scanmask_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);bool negative=verify_gif_scanmask_smoke(c,*g,*d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[4*64+24]^=1;negative &= !verify_gif_scanmask_smoke(c,*g,*d);pixels[4*64+24]^=1;ad(*g,0x22,3);negative &= !verify_gif_scanmask_smoke(c,*g,*d);
    check("Late nested rollback retries correctly; verifier rejects a masked pixel or changed mask",rollback&&negative);
    prepare_gif_xyzf_smoke(c,g,d);c.run(1000);check("Prior XYZF guest retains every surface, hash, parser and work counter",verify_gif_xyzf_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

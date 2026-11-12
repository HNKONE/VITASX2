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
u64 uv(unsigned u,unsigned v){return u|(u64(v)<<16);}
u64 fog(unsigned f){return u64(f)<<56;}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tex0(unsigned mode=1,bool tcc=true){return 128|(u64(1)<<14)|(u64(4)<<26)|(u64(4)<<30)|(u64(tcc)<<34)|(u64(mode)<<35);}
bool ad(GifGs& g,unsigned r,u64 v){return g.push(tag(),0xe)&&g.push(v,r);}
bool kick(GifGs& g,unsigned x,unsigned y,unsigned f,u32 z=0,bool skip=false){return ad(g,0xa,fog(f))&&ad(g,skip?0xd:5,xyz(x,y,z));}
// Independent signed difference equation, including negative floor division.
u32 reference_fog(u32 c,u32 fc,unsigned f){u32 out=c&0xff000000u;for(unsigned sh=0;sh<24;sh+=8){const int a=(c>>sh)&255,b=(fc>>sh)&255,p=(a-b)*int(f);out|=u32(b+(p>=0?p/256:-((-p+255)/256)))<<sh;}return out;}
u32 pattern(unsigned u,unsigned v){return 0x80000000u|(16+15*u)|((16+15*v)<<8)|((((u/2+v/2)&1)?224u:48u)<<16);}
bool upload(GifGs& g){bool ok=ad(g,0x50,(u64(128)<<32)|(u64(1)<<48))&&ad(g,0x51,0)&&ad(g,0x52,16|(u64(16)<<32))&&ad(g,0x53,0)&&g.push(tag(64,0,2),0);for(unsigned n=0;n<256;n+=4){u64 q[2]={};for(unsigned k=0;k<4;++k)q[k/2]|=u64(pattern((n+k)%16,(n+k)/16))<<(32*(k%2));ok &= g.push(q[0],q[1]);}return ok;}
std::vector<u64> state(const GifGs& g){std::vector<u64> s={g.remaining(),g.packet_open(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining()};for(auto x:g.registers())s.push_back(x);for(auto x:g.pixels())s.push_back(x);for(auto x:g.depth())s.push_back(x);for(auto x:g.texture())s.push_back(x);return s;}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 v=0;c.read(from+n*8,8,v);c.write(to+n*8,8,v);}}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
std::vector<Quad> packet(){
    std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{fog_color,0x3d},{tex0(),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{(u64(128)<<32)|(u64(1)<<48),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(pattern(n%16,n/16))|(u64(pattern((n+1)%16,(n+1)/16))<<32),u64(pattern((n+2)%16,(n+2)/16))|(u64(pattern((n+3)%16,(n+3)/16))<<32)});
    std::vector<Quad> draw={{0x136,0},{color(0x80808080),1}};
    const unsigned fs[]={0,64,128,255};
    for(unsigned col=0;col<4;++col){const unsigned x=4+14*col;for(auto q:std::vector<Quad>{{fog(fs[col]),0xa},{0,3},{xyz(x,4,100+col),5},{uv(256,256),3},{xyz(x+12,24,100+col),5}})draw.push_back(q);}
    draw.push_back({0x133,0});draw.push_back({uv(128,128),3});
    for(auto v:std::vector<std::array<unsigned,3>>{{4,32,0},{60,32,255},{4,56,0},{60,32,255},{60,56,255},{4,56,0}}){draw.push_back({fog(v[2]),0xa});draw.push_back({xyz(v[0],v[1],200),5});}
    // Keep a pending triangle across tag boundaries after its first vertex.
    for(unsigned at=0;at<draw.size();){unsigned n=std::min(26u,unsigned(draw.size())-at);out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff282018,z=0;const unsigned fs[]={0,64,128,255};for(unsigned col=0;col<4;++col){const unsigned left=4+14*col;if(x>=left&&x<left+12&&y>=4&&y<24){c=reference_fog(pattern(2*(2*(x-left)+1)/3,2*(2*(y-4)+1)/5),fog_color,fs[col]);z=100+col;}}
    if(x>=4&&x<60&&y>=32&&y<56){c=reference_fog(pattern(8,8),fog_color,255*(2*(x-4)+1)/112);z=200;}if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};}
bool target(const GifGs& g){
    if(g.qwords()!=121||g.tags()!=5||g.packets()!=1||g.writes()!=53||g.ad_writes()!=50||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=17||g.primitives()!=8||g.pixel_writes()!=6401||g.depth_writes()!=6401||g.blended_pixels()||g.texture_samples()!=2304||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(128,128);regs[5]=xyz(60,60,0xffffffff);regs[6]=tex0();regs[8]=5;
    regs[0x3d]=fog_color;regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x50]=(u64(128)<<32)|(u64(1)<<48);regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<16&&y<16?pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_fog_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_fog_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==121&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_fog_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_fog_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[260];if(g){std::snprintf(s,sizeof(s),"GIF FOG DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_fog_smoke(c,*g,*d);emit(context,ok?"GIF FOG SMOKE PASS":"GIF FOG SMOKE FAIL");return ok;}
TestStats gif_fog_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    g->reset();check("GS reset clears both fog registers and disables FGE",!g->registers()[0xa]&&!g->registers()[0x3d]&&!(g->registers()[0]&32));
    bool wire=true;for(unsigned f=0;f<256;++f)for(unsigned path=0;path<3;++path){g->reset();if(path==0)wire &= ad(*g,0xa,fog(f));if(path==1)wire &= g->push(tag(),0xa)&&g->push(0,u64(f)<<36);if(path==2)wire &= g->push(tag(1,1,1),0xa)&&g->push(fog(f),~u64(0));wire &= g->registers()[0xa]==fog(f)&&!g->vertices();}
    check("All 256 F values agree through A+D, PACKED and odd REGLIST",wire);
    bool strict=true;for(unsigned r:{0xau,0x3du})for(unsigned bit=0;bit<64;++bit)if(r==0xa?bit<56:bit>=24){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(u64(1)<<bit,r)&&state(*g)==before&&g->push(r==0xa?fog(200):fog_color,r);}
    check("FOG and FOGCOL reserved raw bits reject atomically with corrected retries",strict);
    strict=true;for(unsigned half=0;half<2;++half)for(unsigned bit=0;bit<64;++bit)if(!half||bit<36||bit>43){g->reset();g->push(tag(),0xa);auto before=state(*g);strict &= !g->push(half?0:u64(1)<<bit,half?u64(1)<<bit:0)&&state(*g)==before&&g->push(0,u64(255)<<36);}
    check("PACKED fog accepts only bits 100..107 and rejects every padding bit",strict);
    bool prims=true;for(unsigned kind=0;kind<7;++kind)for(unsigned iip:{0u,8u})if(!iip||(kind>=1&&kind<=5))for(unsigned textured:{0u,0x110u})for(unsigned abe:{0u,64u})for(unsigned path=0;path<4;++path){const u64 prim=kind|iip|textured|abe|32;g->reset();if(path==0)prims &= ad(*g,0,prim);if(path==1)prims &= g->push(tag(),0)&&g->push(prim,0);if(path==2)prims &= g->push(tag(1,1,1),0)&&g->push(prim,0);if(path==3)prims &= g->push(tag()|(u64(1)<<46)|(prim<<47),0xf)&&g->push(0,0);prims &= g->registers()[0]==prim;}
    check("FGE composes with every selected geometry, IIP, TME and ABE wire path",prims);
    bool corpus=true;g->reset();ad(*g,0,32);ad(*g,0x3d,0x00e08020);for(unsigned f=0;f<256;++f)for(unsigned value=0;value<256;++value){u32 src=0x7f000000|(value<<16)|((255-value)<<8)|value;corpus &= ad(*g,1,color(src))&&kick(*g,0,0,f)&&g->pixels()[0]==reference_fog(src,0x00e08020,f);}
    check("65536 point samples match signed reference with denominator 256 and unchanged alpha",corpus&&g->pixel_writes()==65536);
    g->reset();ad(*g,0,32);ad(*g,1,color(0xff000000));ad(*g,0x3d,0xffffff);kick(*g,0,0,255);kick(*g,1,0,0);check("F=255 retains a one-step fog contribution while F=0 selects exact fog RGB",g->pixels()[0]==0xff000000&&g->pixels()[1]==0xffffffff);
    bool bypass=true;for(unsigned f:{0u,127u,255u}){g->reset();ad(*g,0x3d,0xffffff);ad(*g,1,color(0x12345678));kick(*g,0,0,f);bypass &= g->pixels()[0]==0x12345678;}
    check("FGE-off ignores retained fog state without changing source color",bypass);
    bool lines=true;for(unsigned iip:{0u,8u}){g->reset();ad(*g,0,33|iip);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));kick(*g,4,4,0,100);kick(*g,12,4,255,200);for(unsigned n=0;n<8;++n)lines &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,255*n/8)&&g->depth()[4*64+4+n]==0;lines &= g->pixel_writes()==8;}
    check("Flat and IIP lines interpolate fog independently over half-open DDA coverage",lines);
    bool triangles=true;for(unsigned iip:{0u,8u})for(bool reverse:{false,true}){g->reset();ad(*g,0,35|iip);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));kick(*g,0,0,0);if(reverse){kick(*g,0,8,0);kick(*g,8,0,255);}else{kick(*g,8,0,255);kick(*g,0,8,0);}for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)triangles &= g->pixels()[y*64+x]==(x+y<7?reference_fog(0x8070c020,fog_color,255*(2*x+1)/16):0xff000000);}
    check("Fog barycentrics use pixel centers in both windings independently of color IIP",triangles);
    g->reset();ad(*g,0,38);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));kick(*g,2,2,0);kick(*g,4,4,200);check("Flat sprites use the completing vertex fog over their whole rectangle",g->pixel_writes()==4&&g->pixels()[2*64+2]==reference_fog(0x8070c020,fog_color,200));
    bool texture=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true}){g->reset();upload(*g);ad(*g,6,tex0(mode,tcc));ad(*g,0,0x130);ad(*g,0x3d,fog_color);ad(*g,1,color(0x404080c0));ad(*g,3,uv(128,128));kick(*g,0,0,128);u32 t=pattern(8,8),a=tcc?(mode==0?64:mode==2?192:128):64,out=a<<24;for(unsigned sh=0;sh<24;sh+=8){unsigned v=mode==1?(t>>sh)&255:std::min(255u,(((t>>sh)&255)*((0x404080c0u>>sh)&255))/128+(mode>=2?64:0));out|=v<<sh;}texture &= g->pixels()[0]==reference_fog(out,fog_color,128)&&g->texture_samples()==1;}
    check("Fog follows all TFX/TCC equations and retains their selected alpha",texture);
    bool pipeline=true;for(unsigned fail=0;fail<4;++fail){g->reset();ad(*g,0,32);ad(*g,1,color(0x404080c0));ad(*g,0x3d,fog_color);ad(*g,0x4e,2);ad(*g,0x47,0x30001|(fail<<12));kick(*g,0,0,128,123);const u32 src=reference_fog(0x404080c0,fog_color,128);pipeline &= g->pixels()[0]==(fail==1?src:fail==3?((src&0xffffff)|0xff000000u):0xff000000)&&g->depth()[0]==(fail==2?123:0);}
    check("Alpha rejection preserves all four AFAIL color and Z routes after fog",pipeline);
    g->reset();ad(*g,0,96);ad(*g,0x3d,fog_color);ad(*g,1,color(0x804080c0));ad(*g,0x42,0x44);ad(*g,0x4a,1);kick(*g,0,0,128);check("Source-alpha blend and FBA consume fogged RGB with original alpha",g->pixels()[0]==reference_fog(0x804080c0,fog_color,128)&&g->blended_pixels()==1);
    g->reset();ad(*g,0,32);ad(*g,0x3d,fog_color);ad(*g,0x47,0x4000);kick(*g,0,0,128);check("Destination alpha rejection suppresses fog color writes",g->pixels()[0]==0xff000000&&!g->pixel_writes());
    g->reset();ad(*g,0,33);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));kick(*g,4,4,17);ad(*g,0xa,fog(255));c.attach_gif(g);c.reset();kick(*g,12,4,241);bool retained=true;for(unsigned n=0;n<8;++n)retained &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("CPU reset retains pending per-vertex fog rather than relatching current FOG",retained);
    g->reset();ad(*g,0,33);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));kick(*g,4,4,17);g->push(tag(1,2,1),0x5a);auto before=state(*g);bool atomic=!g->push(fog(241),1)&&state(*g)==before&&g->push(fog(241),xyz(12,4));for(unsigned n=0;n<8;++n)atomic &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("REGLIST preflight preserves pending fog and pixels on a bad second half",atomic);
    bool strips=true;for(unsigned kind:{2u,4u,5u}){g->reset();ad(*g,0,kind|32);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));kick(*g,0,0,0);kick(*g,8,0,255,0,true);kick(*g,0,8,0,0,true);kick(*g,8,8,255);strips &= g->pixel_writes()>0&&g->skipped_primitives()>0;for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const bool covered=kind==2 ? y==8&&x<8 : x<8&&y<8&&(kind==4 ? x+y>=7:y>x);const unsigned f=kind==2 ? 255*x/8:255*(2*x+1)/16;strips &= g->pixels()[y*64+x]==(covered?reference_fog(0x8070c020,fog_color,f):0xff000000);}}
    check("ADC-suppressed strips and fans retain fog against independent coverage and coefficients",strips);
    g->reset();ad(*g,0,32);ad(*g,0x3d,fog_color);ad(*g,0x40,0);kick(*g,1,1,128);kick(*g,0,0,128,0,true);check("Scissor and XYZ3 suppression prevent fog writes without changing assembly",!g->pixel_writes()&&g->primitives()==2&&g->skipped_primitives()==1);
    prepare_gif_fog_smoke(c,g,d);c.run(1000);check("Nested DMA fog guest matches independent complete color, Z and texture surfaces",verify_gif_fog_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_fog_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_fog_smoke(c,*g,*d);}prepare_gif_fog_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_fog_smoke(c,*g,*d);c.stop=Stop::Cancelled;auto stopped=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==stopped;
    check("Fog guest matches step and budgets 1..20 including zero and stopped work",budgets);
    prepare_gif_fog_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags()&&d->tadr()==root&&d->chcr()==0;c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);check("Late nested DMA rejection rolls back fog registers, latches and surfaces; retry commits once",rollback&&verify_gif_fog_smoke(c,*g,*d));
    prepare_gif_fog_smoke(c,g,d);c.run(1000);bool negative=verify_gif_fog_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_fog_smoke(c,*g,*d);++c.instructions;auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[32*64+10]^=1;negative &= !verify_gif_fog_smoke(c,*g,*d);pixels[32*64+10]^=1;ad(*g,0x3d,0);negative &= !verify_gif_fog_smoke(c,*g,*d);c.attach_gif({});negative &= !verify_gif_fog_smoke(c,*g,*d);check("Fog verifier rejects changed work, gradient pixel, fog state and missing attachment",negative);
    prepare_gif_size_smoke(c,g,d);c.run(1000);check("Prior texture-size guest retains every color, Z and texture word and work count",verify_gif_size_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

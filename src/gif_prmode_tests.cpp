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
    std::vector<Quad> draw;
    for(unsigned col=0;col<3;++col){const unsigned x=4+20*col;
        draw.push_back({col?0u:1u,0x1a});
        if(col)draw.push_back({col==1?0x130u:0x40u,0x1b});
        draw.push_back({col==0?0x136u:col==1?0x46u:0x116u,0});
        draw.push_back({color(col==2?0x40e060c0:0x80808080),1});
        for(auto q:std::vector<Quad>{{0,3},{xyzf(x,4,100+col,255),4},{uv(256,256),3},{xyzf(x+16,24,100+col,255),4}})draw.push_back(q);
    }
    for(unsigned col=0;col<3;++col){const unsigned x=4+20*col;
        draw.push_back({col?0u:1u,0x1a});if(col)draw.push_back({col==1?0x130u:0x28u,0x1b});
        draw.push_back({col==0?0x133u:col==1?3u:0x113u,0});
        if(col<2){draw.push_back({color(0x80808080),1});}
        draw.push_back({uv(128,128),3});
        for(auto v:std::vector<std::array<unsigned,3>>{{x,34,0},{x+16,34,255},{x,54,0},{x+16,34,255},{x+16,54,255},{x,54,0}}){
            if(col==2){draw.push_back({color(v[2]?0x80c08020:0x802080c0),1});}
            draw.push_back({xyzf(v[0],v[1],200+col,v[2]),4});
        }
    }
    for(auto q:std::vector<Quad>{{1,0x1a},{0,0},{color(0xff50e0f0),1},{xyzf(4,60,0xffffff,255),4}})draw.push_back(q);
    // Pending triangle crosses the two A+D tags without losing attributes.
    for(unsigned at=0;at<draw.size();){const unsigned n=at?unsigned(draw.size())-at:28u;out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
std::array<u32,2> scene(unsigned x,unsigned y){
    u32 c=0xff282018,z=0;
    for(unsigned col=0;col<3;++col){const unsigned left=4+20*col;if(x>=left&&x<left+16){
        if(y>=4&&y<24){c=col==2?0x4084406c:reference_fog(pattern(x-left,2*(2*(y-4)+1)/5),fog_color,255);z=100+col;}
        if(y>=34&&y<54){u32 source=pattern(8,8);const unsigned q=2*(x-left)+1;
            if(col==2){source=0x80000000;for(unsigned sh=0;sh<24;sh+=8)source|=((((0x802080c0u>>sh)&255)*(32-q)+((0x80c08020u>>sh)&255)*q)/32)<<sh;}
            c=reference_fog(source,fog_color,255*q/32);z=200+col;
        }
    }}
    if(x==4&&y==60){c=0xff50e0f0;z=0xffffff;}if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    if(g.qwords()!=149||g.tags()!=5||g.packets()!=1||g.writes()!=81||g.ad_writes()!=78||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=28||g.primitives()!=12||g.pixel_writes()!=6018||g.depth_writes()!=6018||g.blended_pixels()!=320||g.texture_samples()!=1280||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[0x1b]=0x28;regs[1]=color(0xffe0f050);regs[3]=uv(128,128);regs[5]=xyz(60,60,0xffffffff);regs[0xa]=fog(255);regs[6]=tex0();regs[8]=5;
    regs[0x3d]=fog_color;regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x50]=(u64(128)<<32)|(u64(1)<<48);regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<16&&y<16?pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_prmode_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_prmode_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==149&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_prmode_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_prmode_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[260];if(g){std::snprintf(s,sizeof(s),"GIF PRMODE DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_prmode_smoke(c,*g,*d);emit(context,ok?"GIF PRMODE SMOKE PASS":"GIF PRMODE SMOKE FAIL");return ok;}
TestStats gif_prmode_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    auto kick=[](GifGs& out,unsigned x,unsigned y,u32 z=0,unsigned f=128){return ad(out,4,xyzf(x,y,z,f));};
    auto attrs=[](unsigned n){return (n&1?8u:0)|(n&2?32u:0)|(n&4?64u:0)|(n&8?0x110u:0);};
    g->reset();check("GS reset selects PRIM attributes with AC=1 and zero active PRMODE history",g->registers()[0x1a]==1&&!g->registers()[0x1b]&&!g->registers()[0]);
    bool fields=true;for(unsigned kind=0;kind<7;++kind)for(unsigned n=0;n<16;++n){g->reset();ad(*g,0,kind);fields &= ad(*g,0x1a,0)&&ad(*g,0x1b,attrs(n))&&g->registers()[0]==(kind|attrs(n))&&g->registers()[0x1b]==attrs(n)&&!g->vertices();}
    check("All selected PRMODE attribute combinations retain geometry independently",fields);
    bool strict=true;for(unsigned bit=0;bit<64;++bit)if(!(u64(0x178)&(u64(1)<<bit))){g->reset();ad(*g,0x1a,0);g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(u64(1)<<bit,0x1b)&&state(*g)==before&&g->push(0x130,0x1b);}
    for(unsigned bad:{0x10u,0x100u}){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(bad,0x1b)&&state(*g)==before;}
    check("Unsupported PRMODE geometry/reserved fields and unselected STQ/FST combinations reject atomically",strict);
    strict=true;for(unsigned bit=1;bit<64;++bit){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(u64(1)<<bit,0x1a)&&state(*g)==before&&g->push(0,0x1a);}
    check("Every PRMODECONT bit except AC rejects before changing effective state",strict);
    g->reset();ad(*g,0,0x133);const auto initial=g->registers();bool ignored=ad(*g,0x1b,0x40)&&g->registers()==initial;ad(*g,0x1a,0);ignored &= g->registers()[0]==0x133&&!g->registers()[0x1b];
    check("Inactive PRMODE writes are ignored and never become a latent attribute bank",ignored);
    ad(*g,0x1b,0x28);bool toggles=ad(*g,0x1a,1)&&g->registers()[0]==0x2b;ad(*g,0x1b,0x110);toggles &= g->registers()[0]==0x2b&&g->registers()[0x1b]==0x28;ad(*g,0x1a,0);toggles &= g->registers()[0]==0x2b;
    check("Changing AC alone preserves current attributes rather than restoring previous PRIM state",toggles);
    bool wires=true;for(unsigned wire=0;wire<4;++wire){g->reset();ad(*g,0x1a,0);ad(*g,0x1b,0x130);ad(*g,0,6);kick(*g,2,2);if(wire==0)wires &= ad(*g,0,0x43);if(wire==1)wires &= g->push(tag(),0)&&g->push(0x43,0);if(wire==2)wires &= g->push(tag(1,1,1),0)&&g->push(0x43,~u64(0));if(wire==3)wires &= g->push(tag()|(u64(1)<<46)|(u64(0x43)<<47),0xf)&&g->push(0,0);wires &= g->registers()[0]==0x133&&!g->pending_vertices();}
    check("A+D/PACKED/REGLIST/PRE PRIM changes only kind under AC=0 and keeps assembly reset policy",wires);
    g->reset();ad(*g,0x1a,0);ad(*g,0x1b,0x130);ad(*g,0x1a,1);ad(*g,0,0x41);check("AC=1 restores full PRIM writes while retaining last active PRMODE diagnostics",g->registers()[0]==0x41&&g->registers()[0x1b]==0x130);
    auto upload_one=[](GifGs& out){return ad(out,0x50,(u64(128)<<32)|(u64(1)<<48))&&ad(out,0x51,0)&&ad(out,0x52,1|(u64(1)<<32))&&ad(out,0x53,0)&&out.push(tag(1,0,2),0)&&out.push(0x804080c0,~u64(0));};
    auto setup=[&](GifGs& out,unsigned kind,unsigned flags,bool via){out.reset();ad(out,0x47,0x30000);ad(out,0x4e,2);ad(out,0x3d,fog_color);upload_one(out);ad(out,6,128|(u64(1)<<14)|(u64(1)<<34)|(u64(1)<<35));if(via){ad(out,0x1a,0);ad(out,0x1b,flags);ad(out,0,kind);}else ad(out,0,kind|flags);};
    auto plain=std::make_shared<GifGs>();bool geometry=true;
    for(unsigned kind=0;kind<7;++kind)for(unsigned n=0;n<16;++n)if(!(n&1)||(kind>=1&&kind<=5)){
        setup(*g,kind,attrs(n),true);setup(*plain,kind,attrs(n),false);unsigned vertex=0;
        for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}}){for(auto out:{g,plain}){ad(*out,1,color(0x40000000u|((vertex+1)*0x102030u)));ad(*out,3,uv(17*vertex,31*vertex));kick(*out,xy[0],xy[1],123+vertex,37*vertex);}++vertex;}
        geometry &= g->pixels()==plain->pixels()&&g->depth()==plain->depth()&&g->texture()==plain->texture()&&g->texture_samples()==plain->texture_samples()&&g->blended_pixels()==plain->blended_pixels()&&g->pixel_writes()==plain->pixel_writes()&&g->pending_vertices()==plain->pending_vertices()&&g->registers()[0]==plain->registers()[0];
    }
    check("PRMODE matches direct PRIM across all selected geometry and IIP/TME/FGE/ABE combinations",geometry);
    bool ignored_iip=true;for(unsigned kind:{0u,6u}){g->reset();ad(*g,0x1a,0);ad(*g,0x1b,8);ad(*g,0,kind);ad(*g,1,color(0x804080c0));kick(*g,2,2);kick(*g,4,4);ignored_iip &= g->pixels()[2*64+2]==0x804080c0&&g->registers()[0]==(kind|8);}
    check("IIP retained through PRMODE is ignored by points and flat sprites",ignored_iip);
    g->reset();ad(*g,0,1);ad(*g,1,color(0x8070c020));ad(*g,0x3d,fog_color);kick(*g,4,4,1,17);ad(*g,0x1a,0);ad(*g,0x1b,32);bool line=g->pending_vertices()==1;kick(*g,12,4,2,241);
    for(unsigned n=0;n<8;++n)line &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("Active PRMODE changes preserve a pending line's attributes until its completing kick",line&&g->pixel_writes()==8);
    g->reset();ad(*g,0,3);ad(*g,1,color(0x80000000));kick(*g,0,0);ad(*g,1,color(0x800000ff));kick(*g,8,0);ad(*g,0x1a,0);ad(*g,0x1b,8);ad(*g,1,color(0x8000ff00));kick(*g,0,8);bool triangle=true;
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)triangle &= g->pixels()[y*64+x]==(x+y<7?0x80000000u|(255*(2*x+1)/16)|((255*(2*y+1)/16)<<8):0xff000000u);
    check("PRMODE IIP can shade a pending triangle using its original cached vertex colors",triangle);
    g->reset();ad(*g,0x1a,0);ad(*g,0x1b,0x28);ad(*g,0,1);kick(*g,2,2);c.attach_gif(g);auto before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();reset &= g->registers()[0x1a]==1&&!g->registers()[0x1b]&&!g->registers()[0]&&!g->pending_vertices();
    check("CPU reset retains source control/effective state and GS reset restores AC=1",reset);
    setup(*g,6,0x130,true);setup(*plain,6,0x130,false);for(auto out:{g,plain}){ad(*out,0x22,2);ad(*out,0x14,0x60);kick(*out,4,4,123);kick(*out,12,12,123);}
    check("PRMODE texture/fog routing composes with bilinear filtering and SCANMSK",g->pixels()==plain->pixels()&&g->texture_samples()==plain->texture_samples()&&g->texture_samples()==32);
    g->reset();ad(*g,0x50,(u64(128)<<32)|(u64(1)<<48));ad(*g,0x51,0);ad(*g,0x52,8|(u64(1)<<32));ad(*g,0x53,0);g->push(tag(1,0,2),0);g->push(1|(u64(2)<<32),3|(u64(4)<<32));ad(*g,0x1a,0);ad(*g,0x1b,0x130);bool image=g->upload_remaining()==4;g->push(tag(1,0,2),0);g->push(5|(u64(6)<<32),7|(u64(8)<<32));for(unsigned n=0;n<8;++n)image &= g->texture()[n]==n+1;
    check("PRMODE and AC writes preserve a live IMAGE rectangle and cursor",image&&g->texture_uploads()==1);
    g->reset();ad(*g,0x1a,0);ad(*g,0x1b,32);ad(*g,0,6);kick(*g,2,2);g->push(tag(1,2,1),0x30);before=state(*g);bool atomic=!g->push(3,0x4000)&&state(*g)==before&&g->push(3,0);
    check("REGLIST preflight prevents an invalid second value from changing kind or pending assembly",atomic&&g->registers()[0]==35&&!g->pending_vertices());
    bool descriptor=true;for(unsigned fmt:{0u,1u})for(unsigned desc:{0x1au,0x1bu,0xbu}){g->reset();before=state(*g);descriptor &= !g->push(tag(1,1,fmt),desc)&&state(*g)==before;}
    check("PRMODE controls stay A+D state without introducing new four-bit descriptors",descriptor);
    bool afail=true;for(unsigned fail=0;fail<4;++fail){setup(*g,0,32,true);setup(*plain,0,32,false);for(auto out:{g,plain}){ad(*out,0x47,0x30001|(fail<<12));ad(*out,1,color(0x4070c020));kick(*out,0,0,0xffffff,128);}afail &= g->pixels()==plain->pixels()&&g->depth()==plain->depth();}
    check("Effective PRMODE fog retains all four independent AFAIL color and Z routes",afail);
    g->reset();d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,0,1);ad(*g,1,color(0x8070c020));ad(*g,0x3d,fog_color);kick(*g,4,4,1,17);put(c,data,tag(4),0xe);put(c,data+16,0,0x1a);put(c,data+32,32,0x1b);put(c,data+48,xyzf(12,4,2,241),4);put(c,data+64,1,0x1b);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,5);before=state(*g);
    atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+64,8,0);atomic &= c.write(GifDma::chcr_address,4,0x101);
    for(unsigned n=0;n<8;++n)atomic &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("Late normal DMA rollback restores AC, active attributes and pending vertices before retry",atomic&&g->pixel_writes()==8&&!g->registers()[0x1a]&&g->registers()[0]==1);
    prepare_gif_prmode_smoke(c,g,d);c.run(1000);check("Nested PRMODE guest matches all independent surfaces, registers and exact work",verify_gif_prmode_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_prmode_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_prmode_smoke(c,*g,*d);}prepare_gif_prmode_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_prmode_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("PRMODE guest agrees under step and budgets 1..20 including zero/stopped work",budgets);
    prepare_gif_prmode_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);
    check("Late nested failure rolls back both control registers and all staged draws before retry",rollback&&verify_gif_prmode_smoke(c,*g,*d));
    prepare_gif_prmode_smoke(c,g,d);c.run(1000);bool negative=verify_gif_prmode_smoke(c,*g,*d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[4*64+44]^=1;negative &= !verify_gif_prmode_smoke(c,*g,*d);pixels[4*64+44]^=1;ad(*g,0x1a,0);negative &= !verify_gif_prmode_smoke(c,*g,*d);ad(*g,0x1a,1);ad(*g,0,3);negative &= !verify_gif_prmode_smoke(c,*g,*d);
    check("PRMODE verifier rejects changed blend output, source control and effective kind",negative);
    prepare_gif_scanmask_smoke(c,g,d);c.run(1000);check("Prior SCANMSK guest retains every surface and counter under the new AC=1 reset",verify_gif_scanmask_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

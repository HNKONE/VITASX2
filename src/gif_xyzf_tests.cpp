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
bool kick(GifGs& g,unsigned x,unsigned y,unsigned f,u32 z=0,bool skip=false){return ad(g,0xa,fog(f))&&ad(g,skip?0xd:5,xyz(x,y,z));}
bool combined(GifGs& g,unsigned path,unsigned x,unsigned y,u32 z,unsigned f,bool skip=false,bool adc=false){
    if(path==0)return ad(g,skip?0xc:4,xyzf(x,y,z,f));
    if(path==1)return g.push(tag(),skip?0xc:4)&&g.push(u64(x*16)|(u64(y*16)<<32),(u64(z&0xffffff)<<4)|(u64(f)<<36)|(adc?u64(1)<<47:0));
    return g.push(tag(1,1,1),skip?0xc:4)&&g.push(xyzf(x,y,z,f),~u64(0));
}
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
    for(unsigned col=0;col<4;++col){const unsigned x=4+14*col;for(auto q:std::vector<Quad>{{0,3},{xyzf(x,4,100+col,fs[col]),4},{uv(256,256),3},{xyzf(x+12,24,100+col,fs[col]),4}})draw.push_back(q);}
    draw.push_back({0x133,0});draw.push_back({uv(128,128),3});
    draw.push_back({xyzf(4,32,200,0),4});
    out.push_back({tag(unsigned(draw.size()),1,0,false),0xe});for(auto q:draw)out.push_back(q);
    // Finish that pending triangle, then another, through PACKED XYZF2.
    out.push_back({tag(5,1,0,false),4});
    for(auto v:std::vector<std::array<unsigned,3>>{{60,32,255},{4,56,0},{60,32,255},{60,56,255},{4,56,0}})
        out.push_back({u64(v[0]*16)|(u64(v[1]*16)<<32),(u64(200)<<4)|(u64(v[2])<<36)});
    // Raw XYZF reaches 24-bit max; the final legacy XYZ2 keeps full 32-bit Z.
    out.push_back({tag(1,5,1),0x51410});out.push_back({0,color(0xff50e0f0)});
    out.push_back({xyzf(4,60,0xffffff,255),color(0xffe0f050)});
    out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff282018,z=0;const unsigned fs[]={0,64,128,255};for(unsigned col=0;col<4;++col){const unsigned left=4+14*col;if(x>=left&&x<left+12&&y>=4&&y<24){c=reference_fog(pattern(2*(2*(x-left)+1)/3,2*(2*(y-4)+1)/5),fog_color,fs[col]);z=100+col;}}
    if(x>=4&&x<60&&y>=32&&y<56){c=reference_fog(pattern(8,8),fog_color,255*(2*(x-4)+1)/112);z=200;}if(x==4&&y==60){c=0xff50e0f0;z=0xffffff;}if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};}
bool target(const GifGs& g){
    if(g.qwords()!=112||g.tags()!=5||g.packets()!=1||g.writes()!=45||g.ad_writes()!=35||g.reglist_writes()!=5||g.pre_updates()||g.vertices()!=18||g.primitives()!=9||g.pixel_writes()!=6402||g.depth_writes()!=6402||g.blended_pixels()||g.texture_samples()!=2304||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(128,128);regs[5]=xyz(60,60,0xffffffff);regs[0xa]=fog(255);regs[6]=tex0();regs[8]=5;
    regs[0x3d]=fog_color;regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x50]=(u64(128)<<32)|(u64(1)<<48);regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=5||g.register_index()||g.descriptors()!=0x51410||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<16&&y<16?pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_xyzf_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_xyzf_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==112&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_xyzf_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_xyzf_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[260];if(g){std::snprintf(s,sizeof(s),"GIF XYZF DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_xyzf_smoke(c,*g,*d);emit(context,ok?"GIF XYZF SMOKE PASS":"GIF XYZF SMOKE FAIL");return ok;}
TestStats gif_xyzf_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    bool fields=true;
    for(unsigned path=0;path<3;++path)for(unsigned f=0;f<256;++f)for(u32 z:{0u,1u,0x7fffffu,0x800000u,0xffffffu}){
        g->reset();ad(*g,0,32);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));ad(*g,0x47,0x30000);ad(*g,0x4e,2);
        fields &= combined(*g,path,3,5,z,f)&&g->registers()[5]==xyz(3,5,z)&&g->registers()[0xa]==fog(f)
            &&g->pixels()[5*64+3]==reference_fog(0x8070c020,fog_color,f)&&g->depth()[5*64+3]==z;
    }
    check("All F bytes and unsigned 24-bit Z boundaries agree on A+D, PACKED and REGLIST",fields);
    bool coordinates=true;
    for(unsigned path=0;path<3;++path)for(unsigned x:{0u,1u,63u,64u,4095u})for(unsigned y:{0u,1u,63u,64u,4095u}){
        g->reset();coordinates &= combined(*g,path,x,y,0xffffff,231)&&g->registers()[5]==xyz(x,y,0xffffff)
            &&g->registers()[0xa]==fog(231)&&g->pixel_writes()==unsigned(x<64&&y<64);
    }
    check("Integer XY extremes normalize the shared coordinate latch and keep bounded coverage",coordinates);
    bool padding=true;
    const u64 allowed[2]={0x0000ffff0000ffffULL,(u64(0xffffff)<<4)|(u64(255)<<36)|(u64(1)<<47)};
    for(unsigned descriptor:{4u,0xcu})for(unsigned half=0;half<2;++half)for(unsigned bit=0;bit<64;++bit)if(!(allowed[half]&(u64(1)<<bit))){
        g->reset();ad(*g,0xa,fog(19));g->push(tag(),descriptor);auto before=state(*g);
        padding &= !g->push(half?0:u64(1)<<bit,half?u64(1)<<bit:0)&&state(*g)==before
            &&g->push(16|(u64(32)<<32),(u64(0xffffff)<<4)|(u64(211)<<36));
    }
    check("Every PACKED XYZF2/3 padding bit rejects before coordinate or FOG effects",padding);
    bool fractional=true;
    for(unsigned path=0;path<3;++path)for(unsigned reg:{4u,0xcu})for(unsigned bit:{0u,1u,2u,3u,16u,17u,18u,19u}){
        g->reset();ad(*g,0xa,fog(71));g->push(tag(1,1,path==2?1:0),path==0?0xe:reg);auto before=state(*g);
        const u64 raw=xyzf(2,3,0x123456,99)|(u64(1)<<bit);
        const u64 lo=path==1?32|(u64(48)<<32)|(u64(1)<<(bit<16?bit:bit+16)):raw;
        const u64 hi=path==0?reg:path==1?(u64(0x123456)<<4)|(u64(99)<<36):0;
        fractional &= !g->push(lo,hi)&&state(*g)==before;
    }
    check("All fractional XY bits reject atomically across raw and PACKED XYZF forms",fractional);
    bool suppress=true;
    for(unsigned path=0;path<3;++path)for(bool adc:{false,true})if(!adc||path==1){
        g->reset();suppress &= combined(*g,path,3,4,0xabcdef,157,true,adc)&&!g->pixel_writes()
            &&g->vertices()==1&&g->primitives()==1&&g->skipped_primitives()==1
            &&g->registers()[0xa]==fog(157)&&g->registers()[5]==xyz(3,4,0xabcdef)&&!g->registers()[0xc];
    }
    check("XYZF3 always suppresses drawing but updates the common coordinate and fog latches",suppress);
    g->reset();bool adc=combined(*g,1,2,3,0x765432,203,false,true);
    check("PACKED XYZF2 ADC suppresses that kick while retaining F and unsigned Z",adc&&!g->pixel_writes()&&g->skipped_primitives()==1&&g->registers()[0xa]==fog(203)&&g->registers()[5]==xyz(2,3,0x765432));
    g->reset();ad(*g,0,32);ad(*g,1,color(0x8070c020));ad(*g,0x3d,fog_color);combined(*g,0,0,0,12,201,true);ad(*g,5,xyz(2,3,0xffffffff));
    check("Legacy XYZ2 preserves the latest XYZF fog and retains full 32-bit Z",g->pixels()[3*64+2]==reference_fog(0x8070c020,fog_color,201)&&g->registers()[0xa]==fog(201)&&g->registers()[5]==xyz(2,3,0xffffffff));
    bool geometry=true;
    auto plain=std::make_shared<GifGs>();
    for(unsigned kind=0;kind<7;++kind)for(unsigned path=0;path<3;++path)for(unsigned iip:{0u,8u})if(!iip||(kind>=1&&kind<=5)){
        for(auto target:{g,plain}){target->reset();ad(*target,0,kind|iip|32);ad(*target,0x3d,fog_color);ad(*target,0x47,0x30000);ad(*target,0x4e,2);}
        unsigned n=0;
        for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,4},{4,12},{12,12},{20,4},{28,12}}){
            const unsigned f=(n*53)%256;const u32 z=(n*0x345678u)&0xffffff,c=0x80000000u|(0x102030u*(n+1));
            ad(*g,1,color(c));ad(*plain,1,color(c));geometry &= combined(*g,path,xy[0],xy[1],z,f)&&kick(*plain,xy[0],xy[1],f,z);++n;
        }
        geometry &= g->pixels()==plain->pixels()&&g->depth()==plain->depth()&&g->registers()==plain->registers()
            &&g->vertices()==plain->vertices()&&g->primitives()==plain->primitives()&&g->pending_vertices()==plain->pending_vertices();
    }
    check("All selected flat/IIP geometry matches separate FOG plus XYZ2 at every target word",geometry);
    bool texture=true;
    for(unsigned kind=0;kind<7;++kind)for(bool linear:{false,true}){
        for(auto target:{g,plain}){target->reset();upload(*target);ad(*target,0,kind|0x130);ad(*target,6,tex0());ad(*target,0x14,linear?0x60:0);ad(*target,0x3d,fog_color);ad(*target,1,color(0x80808080));}
        unsigned n=0;for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,4},{4,12},{12,12},{20,4},{28,12}}){
            ad(*g,3,uv(13+31*n,7+17*n));ad(*plain,3,uv(13+31*n,7+17*n));texture &= combined(*g,n%3,xy[0],xy[1],123+n,37*n)&&kick(*plain,xy[0],xy[1],37*n,123+n);++n;
        }
        texture &= g->pixels()==plain->pixels()&&g->depth()==plain->depth()&&g->texture()==plain->texture()&&g->texture_samples()==plain->texture_samples();
    }
    check("Textured geometry and both filters retain identical UV, TFX, fog and sampling work",texture);
    bool strips=true;
    for(unsigned kind:{2u,4u,5u})for(unsigned path=0;path<3;++path){
        for(auto target:{g,plain}){target->reset();ad(*target,0,kind|32);ad(*target,0x3d,fog_color);ad(*target,1,color(0x8070c020));}
        unsigned n=0;for(auto xy:std::vector<std::array<unsigned,2>>{{0,0},{8,0},{0,8},{8,8},{16,8}}){const bool skip=n==1||n==2;strips &= combined(*g,path,xy[0],xy[1],19*n,53*n,skip)&&kick(*plain,xy[0],xy[1],53*n,19*n,skip);++n;}
        strips &= g->pixels()==plain->pixels()&&g->registers()==plain->registers()&&g->skipped_primitives()==plain->skipped_primitives()&&g->pixel_writes()>0;
    }
    check("Suppressed XYZF strip/fan vertices carry F and Z into later primitives",strips);
    bool pairing=true;
    for(unsigned descriptor:{0x44u,0xc4u,0x4cu,0xccu}){g->reset();g->push(tag(1,2,1),descriptor);pairing &= g->push(xyzf(2,3,0x800001,19),xyzf(4,5,0xffffff,213))&&g->writes()==2&&g->reglist_writes()==2&&g->registers()[0xa]==fog(213)&&g->registers()[5]==xyz(4,5,0xffffff);}
    check("REGLIST pairs mixed XYZF2/3 values in order and keeps final common latches",pairing);
    g->reset();ad(*g,0,33);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));combined(*g,0,4,4,1,17);g->push(tag(1,2,1),0x44);auto before=state(*g);
    bool atomic=!g->push(xyzf(12,4,2,241),1)&&state(*g)==before&&g->push(xyzf(12,4,2,241),xyzf(20,4,3,63));
    for(unsigned n=0;n<8;++n)atomic &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("Bad second REGLIST value prevents first-half fog updates and completing raster writes",atomic&&g->pending_vertices()==1);
    g->reset();g->push(tag(1,2,1),0x44);before=state(*g);atomic=!g->push(1,xyzf(2,3,1,99))&&state(*g)==before&&g->push(xyzf(0,0,0,1),xyzf(2,3,1,99));
    check("Bad first REGLIST value preserves the valid second kick for a corrected retry",atomic&&g->registers()[0xa]==fog(99));
    bool lifecycle=true;g->reset();ad(*g,0,33);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));combined(*g,1,4,4,0x123456,17);before=state(*g);c.attach_gif(g);c.reset();lifecycle &= state(*g)==before;ad(*g,0xa,fog(99));combined(*g,2,12,4,0xffffff,241);
    for(unsigned n=0;n<8;++n)lifecycle &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    g->reset();lifecycle &= !g->registers()[0xa]&&!g->registers()[5]&&!g->pending_vertices();
    check("CPU reset retains pending XYZF attributes while GS reset clears shared latches",lifecycle);
    bool clipping=true;
    for(unsigned path=0;path<3;++path){g->reset();ad(*g,0,32);ad(*g,0x3d,fog_color);ad(*g,0x18,u64(32)|(u64(48)<<32));ad(*g,0x40,u64(1)|(u64(1)<<16)|(u64(1)<<32)|(u64(1)<<48));clipping &= combined(*g,path,3,4,77,128)&&g->pixel_writes()==1&&g->pixels()[65]==reference_fog(0xff000000,fog_color,128);combined(*g,path,2,3,88,255);clipping &= g->pixel_writes()==1;}
    check("XYOFFSET and inclusive scissor apply after XYZF decoding without extra writes",clipping);
    bool pipeline=true;
    for(unsigned fail=0;fail<4;++fail){g->reset();ad(*g,0,32);ad(*g,1,color(0x404080c0));ad(*g,0x3d,fog_color);ad(*g,0x4e,2);ad(*g,0x47,0x30001|(fail<<12));combined(*g,1,0,0,0xffffff,128);const u32 src=reference_fog(0x404080c0,fog_color,128);pipeline &= g->pixels()[0]==(fail==1?src:fail==3?((src&0xffffff)|0xff000000u):0xff000000)&&g->depth()[0]==(fail==2?0xffffff:0);}
    check("XYZF depth and fog retain all independent AFAIL color and Z routes",pipeline);
    g->reset();ad(*g,0x47,0x70000);ad(*g,0x4e,2);combined(*g,0,0,0,0xffffff,255);ad(*g,5,xyz(0,0,0xffffffff));ad(*g,1,color(0xffeeddcc));combined(*g,2,0,0,0xffffff,0);
    check("24-bit XYZF depth compares unsigned against full-width existing Z",g->depth()[0]==0xffffffff&&g->pixels()[0]==0xff000000&&g->depth_writes()==2);
    // A malformed normal DMA after a pending line must preserve its cached F.
    g->reset();d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);ad(*g,0,33);ad(*g,0x3d,fog_color);ad(*g,1,color(0x8070c020));combined(*g,0,4,4,1,17);
    put(c,data,tag(2),0xe);put(c,data+16,xyzf(12,4,2,241),4);put(c,data+32,1,4);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,3);before=state(*g);
    atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+32,8,xyzf(20,4,3,63));atomic &= c.write(GifDma::chcr_address,4,0x101);
    for(unsigned n=0;n<8;++n)atomic &= g->pixels()[4*64+4+n]==reference_fog(0x8070c020,fog_color,17+28*n);
    check("Late normal DMA failure restores pending XYZF fog and retries the line exactly once",atomic&&g->pixel_writes()==8&&g->pending_vertices()==1);
    prepare_gif_xyzf_smoke(c,g,d);c.run(1000);check("Mixed-wire nested DMA guest matches every independent surface and exact work",verify_gif_xyzf_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_xyzf_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_xyzf_smoke(c,*g,*d);}
    prepare_gif_xyzf_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_xyzf_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("XYZF guest matches step and budgets 1..20 with zero/stopped preservation",budgets);
    prepare_gif_xyzf_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);
    check("Late nested DMA failure rolls back mixed XYZF formats and all surfaces before retry",rollback&&verify_gif_xyzf_smoke(c,*g,*d));
    prepare_gif_xyzf_smoke(c,g,d);c.run(1000);bool negative=verify_gif_xyzf_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_xyzf_smoke(c,*g,*d);++c.instructions;auto& depth=const_cast<std::array<u32,4096>&>(g->depth());depth[60*64+4]^=1;negative &= !verify_gif_xyzf_smoke(c,*g,*d);depth[60*64+4]^=1;ad(*g,0xa,0);negative &= !verify_gif_xyzf_smoke(c,*g,*d);c.attach_gif({});negative &= !verify_gif_xyzf_smoke(c,*g,*d);
    check("XYZF verifier rejects altered CPU work, max-depth point, FOG latch and attachment",negative);
    prepare_gif_fog_smoke(c,g,d);c.run(1000);check("Prior separate-FOG guest retains every color, Z, texture and work counter",verify_gif_fog_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

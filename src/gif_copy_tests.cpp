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
u64 tag(unsigned n=1,unsigned nr=1,unsigned fmt=0,bool eop=true){return n|(eop?0x8000:0)|(u64(nr)<<60)|(u64(fmt)<<58);}
u64 xyz(unsigned x,unsigned y,u32 z=0){return x*16|(u64(y*16)<<16)|(u64(z)<<32);}
u64 uv(unsigned u,unsigned v){return u|(u64(v)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tex0(unsigned mode=1,bool tcc=true){return 128|(u64(1)<<14)|(u64(5)<<26)|(u64(5)<<30)|(u64(tcc)<<34)|(u64(mode)<<35);}
bool ad(GifGs& g,unsigned r,u64 v){return g.push(tag(),0xe)&&g.push(v,r);}
u32 pattern(unsigned u,unsigned v){return 0x80000000u|(16+15*u)|((16+15*v)<<8)|((((u/2+v/2)&1)?224u:48u)<<16);}
std::vector<u64> state(const GifGs& g){std::vector<u64> s={g.remaining(),g.packet_open(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining(),g.texture_copies(),g.copied_texels()};for(auto x:g.registers())s.push_back(x);for(auto x:g.pixels())s.push_back(x);for(auto x:g.depth())s.push_back(x);for(auto x:g.texture())s.push_back(x);return s;}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 v=0;c.read(from+n*8,8,v);c.write(to+n*8,8,v);}}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
constexpr u64 upload_config=(u64(128)<<32)|(u64(1)<<48);
constexpr u64 copy_config=upload_config|128|(u64(1)<<16);
u64 position(unsigned sx,unsigned sy,unsigned dx,unsigned dy){return sx|(u64(sy)<<16)|(u64(dx)<<32)|(u64(dy)<<48);}
bool local_copy(GifGs& g,unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h){return ad(g,0x50,copy_config)&&ad(g,0x51,position(sx,sy,dx,dy))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,2);}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{tex0(),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{upload_config,0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(pattern(n%16,n/16))|(u64(pattern((n+1)%16,(n+1)/16))<<32),u64(pattern((n+2)%16,(n+2)/16))|(u64(pattern((n+3)%16,(n+3)/16))<<32)});
    std::vector<Quad> draw={{copy_config,0x50}};
    for(auto p:std::vector<std::array<unsigned,4>>{{0,0,16,0},{16,0,0,16},{0,16,16,16}}){draw.push_back({position(p[0],p[1],p[2],p[3]),0x51});draw.push_back({16|(u64(16)<<32),0x52});draw.push_back({2,0x53});}
    for(auto q:std::vector<Quad>{{0x116,0},{color(0x80808080),1},{0,3},{xyz(4,4,100),5},{uv(512,512),3},{xyz(60,26,100),5},{0x60,0x14},{0,3},{xyz(4,34,200),5},{uv(512,512),3},{xyz(60,56,200),5}})draw.push_back(q);
    // Keep the lower sprite pending across GIF tags after its first kick.
    for(unsigned at=0;at<draw.size();){const unsigned n=at?unsigned(draw.size())-at:19u;out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
u32 sampled(unsigned u,unsigned v,bool linear){
    if(!linear)return pattern((u/16)%16,(v/16)%16);
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned fu=(u+8)%16,fv=(v+8)%16;
    const unsigned x0=unsigned(std::clamp(x,0,31))%16,x1=unsigned(std::clamp(x+1,0,31))%16,y0=unsigned(std::clamp(y,0,31))%16,y1=unsigned(std::clamp(y+1,0,31))%16;
    const u32 p[]={pattern(x0,y0),pattern(x1,y0),pattern(x0,y1),pattern(x1,y1)};u32 c=0;
    for(unsigned sh=0;sh<32;sh+=8){const unsigned a=(((p[0]>>sh)&255)*(16-fu)+((p[1]>>sh)&255)*fu)/16,b=(((p[2]>>sh)&255)*(16-fu)+((p[3]>>sh)&255)*fu)/16;c|=((a*(16-fv)+b*fv)/16)<<sh;}return c;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff282018,z=0;
    for(unsigned row=0;row<2;++row){const unsigned top=row?34:4;if(x>=4&&x<60&&y>=top&&y<top+22){c=sampled(32*(2*(x-4)+1)/7,128*(2*(y-top)+1)/11,row!=0);z=row?200:100;}}
    if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    if(g.qwords()!=105||g.tags()!=5||g.packets()!=1||g.writes()!=37||g.ad_writes()!=34||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=7||g.primitives()!=4||g.pixel_writes()!=6561||g.depth_writes()!=6561||g.blended_pixels()||g.texture_samples()!=2464||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.texture_copies()!=3||g.copied_texels()!=768||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(512,512);regs[5]=xyz(60,60,0xffffffff);regs[6]=tex0();regs[8]=5;
    regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x14]=0x60;regs[0x50]=copy_config;regs[0x51]=position(0,16,16,16);regs[0x53]=2;regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<32&&y<32?pattern(x%16,y%16):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_copy_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_copy_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==105&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_copy_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_copy_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[320];if(g){std::snprintf(s,sizeof(s),"GIF COPY DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu copies=%llu copied=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),(unsigned long long)g->texture_copies(),(unsigned long long)g->copied_texels(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_copy_smoke(c,*g,*d);emit(context,ok?"GIF COPY SMOKE PASS":"GIF COPY SMOKE FAIL");return ok;}
TestStats gif_copy_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    auto image=[](GifGs& out,const std::vector<u32>& p){unsigned at=0;while(at<p.size()){const unsigned n=std::min(64u,unsigned((p.size()-at+3)/4));if(!out.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){u64 q[2]={};for(unsigned t=0;t<4;++t){const u32 v=at<p.size()?p[at++]:0xdeadbeef;q[t/2]|=u64(v)<<(32*(t%2));}if(!out.push(q[0],q[1]))return false;}}return true;};
    auto begin=[](GifGs& out,unsigned x,unsigned y,unsigned w,unsigned h){return ad(out,0x50,upload_config)&&ad(out,0x51,position(0,0,x,y))&&ad(out,0x52,w|(u64(h)<<32))&&ad(out,0x53,0);};
    auto upload=[&](GifGs& out,unsigned x,unsigned y,unsigned w,unsigned h,const std::vector<u32>& p){return p.size()==w*h&&begin(out,x,y,w,h)&&image(out,p);};
    std::vector<u32> original(4096);for(unsigned n=0;n<4096;++n)original[n]=0x80000000u|n|((n%64)<<16);
    auto fresh=[&](){g->reset();return upload(*g,0,0,64,64,original);};
    auto reference=[&](unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h){auto v=original;for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)v[(dy+y)*64+dx+x]=original[(sy+y)*64+sx+x];return v;};
    auto texture_equals=[](const GifGs& out,const std::vector<u32>& v){return std::equal(v.begin(),v.end(),out.texture().begin());};
    g->reset();check("GS reset clears copy counters independently of IMAGE and raster work",!g->texture_copies()&&!g->copied_texels()&&!g->image_qwords()&&!g->texture_uploads()&&!g->texture_samples());
    bool fields=true;for(unsigned axis=0;axis<4;++axis)for(unsigned value=0;value<64;++value){g->reset();fields &= ad(*g,0x50,copy_config)&&ad(*g,0x51,u64(value)<<(16*axis))&&g->registers()[0x51]==(u64(value)<<(16*axis))&&!g->texture_copies();}
    check("All four six-bit source/destination axes and fixed copy BITBLTBUF fields retain state",fields);
    bool strict=true;for(unsigned bit=0;bit<64;++bit){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(copy_config^(u64(1)<<bit),0x50)&&state(*g)==before&&g->push(copy_config,0x50);}
    check("Every changed copy base/stride/format/reserved bit rejects atomically",strict);
    strict=true;for(unsigned bit=0;bit<64;++bit)if(bit%16>=6 && bit!=59 && bit!=60){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(u64(1)<<bit,0x51)&&state(*g)==before&&g->push(0,0x51);}
    check("TRXPOS rejects out-of-slot coordinates and every reserved bit around selected directions",strict);
    bool rectangles=true;
    for(auto r:std::vector<std::array<unsigned,6>>{{0,0,32,32,16,16},{48,48,0,0,16,16},{0,0,0,63,64,1},{0,0,63,0,1,64},{63,63,0,0,1,1},{0,63,63,0,1,1},{0,0,16,0,16,64},{0,0,0,32,64,32}}){
        fresh();rectangles &= local_copy(*g,r[0],r[1],r[2],r[3],r[4],r[5])&&texture_equals(*g,reference(r[0],r[1],r[2],r[3],r[4],r[5]))&&g->texture_copies()==1&&g->copied_texels()==r[4]*r[5];
    }
    check("Disjoint rectangles copy every source word exactly with source/destination edge bounds",rectangles);
    bool bounds=true;for(auto r:std::vector<std::array<unsigned,6>>{{63,0,0,32,2,1},{0,63,32,0,1,2},{0,0,63,32,2,1},{0,0,32,63,1,2}}){fresh();ad(*g,0x50,copy_config);ad(*g,0x51,position(r[0],r[1],r[2],r[3]));ad(*g,0x52,r[4]|(u64(r[5])<<32));g->push(tag(),0xe);auto before=state(*g);bounds &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);}
    g->reset();ad(*g,0x50,copy_config);g->push(tag(),0xe);auto before=state(*g);bounds &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);
    check("Incomplete or overflowing source/destination spans reject before any copy or counter",bounds);
    bool overlap=true;for(auto p:std::vector<std::array<unsigned,4>>{{8,8,9,8},{8,8,8,9},{8,8,9,9},{8,8,7,9}}){fresh();ad(*g,0x50,copy_config);ad(*g,0x51,position(p[0],p[1],p[2],p[3]));ad(*g,0x52,16|(u64(16)<<32));g->push(tag(),0xe);before=state(*g);overlap &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);}
    check("Unsafe overlapping forward copies reject atomically without changing source or destination",overlap);
    fresh();const auto unchanged=g->texture();bool self=local_copy(*g,0,0,0,0,64,64);
    check("Exact full-slot self copy preserves all texels and counts one bounded 4096-word transfer",self&&g->texture()==unchanged&&g->texture_copies()==1&&g->copied_texels()==4096);
    g->reset();std::vector<u32> tile;for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)tile.push_back(pattern(x,y));upload(*g,0,0,16,16,tile);
    bool chain=local_copy(*g,0,0,16,0,16,16)&&local_copy(*g,16,0,0,16,16,16)&&local_copy(*g,0,16,16,16,16,16);
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)chain &= g->texture()[y*64+x]==(x<32&&y<32?pattern(x%16,y%16):0);
    check("Chained copies read freshly copied source data and leave every unrelated texture word intact",chain&&g->texture_copies()==3&&g->copied_texels()==768);
    fresh();ad(*g,6,128|(u64(1)<<14)|(u64(1)<<34)|(u64(1)<<35));bool sizes=local_copy(*g,63,63,0,0,1,1);ad(*g,0,0x110);ad(*g,3,uv(0,0));ad(*g,5,xyz(1,2));
    check("Copy bounds use the fixed slot independently of TEX0 logical width/height",sizes&&g->pixels()[2*64+1]==original[4095]&&g->texture_samples()==1);
    fresh();ad(*g,0x47,0x30000);ad(*g,0x4e,2);ad(*g,0,6);ad(*g,1,color(0xffeeddcc));ad(*g,5,xyz(0,0,123));ad(*g,5,xyz(64,64,123));const auto colors=g->pixels(),depths=g->depth();const auto raster=g->pixel_writes();bool separate=local_copy(*g,0,0,32,32,16,16);
    check("Local texture copy never aliases color/depth targets or performs raster work",separate&&g->pixels()==colors&&g->depth()==depths&&g->pixel_writes()==raster&&g->depth_writes()==raster);
    fresh();const auto uploads=g->texture_uploads(),words=g->image_qwords(),pixels=g->uploaded_pixels();local_copy(*g,0,0,32,32,16,16);
    check("Copy counters are independent of IMAGE payloads, upload count and sampled texels",g->texture_copies()==1&&g->copied_texels()==256&&g->texture_uploads()==uploads&&g->image_qwords()==words&&g->uploaded_pixels()==pixels&&!g->texture_samples());
    bool directions=true;g->reset();ad(*g,0x50,copy_config);ad(*g,0x52,1|(u64(1)<<32));g->push(tag(),0xe);before=state(*g);directions &= !g->push(0,0x53)&&state(*g)==before&&g->push(2,0x53);g->reset();ad(*g,0x50,upload_config);ad(*g,0x51,position(1,0,0,0));ad(*g,0x52,1|(u64(1)<<32));g->push(tag(),0xe);before=state(*g);directions &= !g->push(0,0x53)&&state(*g)==before&&g->push(3,0x53);g->push(tag(),0xe);before=state(*g);directions &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);
    check("Upload/copy configuration roles and zero upload-source fields stay strict",directions);
    g->reset();begin(*g,0,0,8,1);image(*g,{1,2,3,4});bool busy=true;for(auto q:std::vector<Quad>{{copy_config,0x50},{position(0,0,8,0),0x51},{1|(u64(1)<<32),0x52},{2,0x53}}){g->push(tag(),0xe);before=state(*g);busy &= !g->push(q[0],q[1])&&state(*g)==before&&g->push(0,0xf);}image(*g,{5,6,7,8});busy &= local_copy(*g,0,0,8,0,8,1);
    check("Busy IMAGE rejects copy reconfiguration/trigger without losing its prefix or cursor",busy&&g->texture_uploads()==1&&g->texture_copies()==1&&g->texture()[15]==8);
    g->reset();upload(*g,0,0,16,16,tile);ad(*g,0,0x111);ad(*g,6,tex0());ad(*g,3,uv(256,0));ad(*g,5,xyz(4,4));bool pending=g->pending_vertices()==1&&local_copy(*g,0,0,16,0,16,16)&&g->pending_vertices()==1;ad(*g,3,uv(384,0));ad(*g,5,xyz(12,4));for(unsigned n=0;n<8;++n)pending &= g->pixels()[4*64+4+n]==pattern(n,0);
    check("Copying texture between line vertices preserves cached UV and samples updated data on completion",pending&&g->texture_samples()==8);
    auto plain=std::make_shared<GifGs>();bool geometry=true;for(unsigned kind=0;kind<7;++kind)for(bool linear:{false,true}){for(auto out:{g,plain}){out->reset();upload(*out,0,0,16,16,tile);ad(*out,0,0x110|kind);ad(*out,6,tex0());ad(*out,0x14,linear?0x60:0);ad(*out,3,uv(300,80));}local_copy(*g,0,0,16,0,16,16);upload(*plain,16,0,16,16,tile);for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}})for(auto out:{g,plain})ad(*out,5,xyz(xy[0],xy[1]));geometry &= g->pixels()==plain->pixels()&&g->depth()==plain->depth()&&g->texture()==plain->texture()&&g->texture_samples()==plain->texture_samples();}
    check("Copied texels match direct uploads for all selected geometry and both filters",geometry);
    fresh();local_copy(*g,0,0,32,32,16,16);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();reset &= !g->texture_copies()&&!g->copied_texels();
    check("CPU reset retains copy history/data while GS reset clears copy counters and texture",reset&&std::all_of(g->texture().begin(),g->texture().end(),[](u32 p){return p==0;}));
    fresh();local_copy(*g,0,0,32,32,16,16);g->push(tag(1,2,1),0x51);before=state(*g);bool atomic=!g->push(color(0xffeeddcc),1)&&state(*g)==before&&g->push(color(0xffeeddcc),xyz(2,3));
    check("REGLIST failure before drawing preserves copied texture, counters and registers",atomic&&g->texture_copies()==1);
    fresh();d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);put(c,data,tag(5),0xe);put(c,data+16,copy_config,0x50);put(c,data+32,position(0,0,32,32),0x51);put(c,data+48,16|(u64(16)<<32),0x52);put(c,data+64,2,0x53);put(c,data+80,u64(1)<<63,0x51);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,6);before=state(*g);atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+80,8,position(0,0,32,32));atomic &= c.write(GifDma::chcr_address,4,0x101);
    check("Late normal DMA failure rolls back copied texels and copy counters before a single retry",atomic&&g->texture_copies()==1&&g->copied_texels()==256&&texture_equals(*g,reference(0,0,32,32,16,16)));
    prepare_gif_copy_smoke(c,g,d);c.run(1000);check("Nested copy guest matches every independent surface, copy statistic and exact work",verify_gif_copy_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_copy_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_copy_smoke(c,*g,*d);}prepare_gif_copy_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_copy_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("Copy guest agrees under step and budgets 1..20 including zero/stopped preservation",budgets);
    prepare_gif_copy_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);
    check("Late nested failure restores IMAGE and all three local copies before a corrected request",rollback&&verify_gif_copy_smoke(c,*g,*d));
    prepare_gif_copy_smoke(c,g,d);c.run(1000);bool negative=verify_gif_copy_smoke(c,*g,*d);auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[63*64+63]^=1;negative &= !verify_gif_copy_smoke(c,*g,*d);tex[63*64+63]^=1;local_copy(*g,0,0,0,0,1,1);negative &= !verify_gif_copy_smoke(c,*g,*d);c.attach_gif({});negative &= !verify_gif_copy_smoke(c,*g,*d);
    check("Copy verifier rejects unseen texture corruption, extra copy work and missing attachment",negative);
    prepare_gif_prmode_smoke(c,g,d);c.run(1000);check("Prior PRMODE scene retains every surface/counter with zero local-copy work",verify_gif_prmode_smoke(c,*g,*d)&&!g->texture_copies()&&!g->copied_texels());
    return stats;
}
} // namespace vitasx2

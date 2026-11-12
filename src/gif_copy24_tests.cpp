// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
#include <vector>

namespace vitasx2 {
namespace {
using Quad=std::array<u64,2>;
constexpr u32 base=0x100000,data=base+0x4000,root=base+0x1400,last=root+0x100,sub2=root+0x300;
u64 tag(unsigned n=1,unsigned nr=1,unsigned fmt=0,bool eop=true){return n|(eop?0x8000:0)|(u64(nr)<<60)|(u64(fmt)<<58);}
u64 xyz(unsigned x,unsigned y,u32 z=0){return x*16|(u64(y*16)<<16)|(u64(z)<<32);}
u64 uv(unsigned u,unsigned v){return u|(u64(v)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
bool ad(GifGs& g,unsigned r,u64 v){return g.push(tag(),0xe)&&g.push(v,r);}
u32 pattern(unsigned u,unsigned v){const u32 rgb=((u/4+v/4)&1) ? (16+15*u)|((16+15*v)<<8)|(224u<<16):0;return rgb|0x80000000u;}
u64 view(unsigned psm=1,unsigned tfx=1,bool tcc=true,unsigned log=4){return 128|(u64(1)<<14)|(u64(psm)<<20)|(u64(log)<<26)|(u64(log)<<30)|(u64(tcc)<<34)|(u64(tfx)<<35);}
u64 texa(unsigned a=128,bool aem=false,unsigned a1=192){return a|(u64(aem)<<15)|(u64(a1)<<32);}
u32 over(u32 src,u32 dst){u32 out=src&0xff000000u;for(unsigned sh=0;sh<24;sh+=8){const int a=(src>>sh)&255,b=(dst>>sh)&255;out|=u32(std::clamp(int(std::floor(double(a-b)*(src>>24)/128.0))+b,0,255))<<sh;}return out;}
std::vector<u64> state(const GifGs& g){std::vector<u64> s={g.remaining(),g.packet_open(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining(),g.upload_pending_bytes(),g.upload_pending_rgb(),g.texture_copies(),g.copied_texels()};for(auto x:g.registers())s.push_back(x);for(auto x:g.pixels())s.push_back(x);for(auto x:g.depth())s.push_back(x);for(auto x:g.texture())s.push_back(x);return s;}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 v=0;c.read(from+n*8,8,v);c.write(to+n*8,8,v);}}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
constexpr u64 upload_config=(u64(128)<<32)|(u64(1)<<48);
constexpr u64 upload24_config=upload_config|(u64(1)<<56);
constexpr u64 copy_config=upload_config|128|(u64(1)<<16);
constexpr u64 copy24_config=copy_config|(u64(1)<<24)|(u64(1)<<56);
u64 position(unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned direction=0){return sx|(u64(sy)<<16)|(u64(dx)<<32)|(u64(dy)<<48)|(u64(direction&1)<<60)|(u64((direction>>1)&1)<<59);}
bool local_copy24(GifGs& g,unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h,unsigned direction=0){return ad(g,0x50,copy24_config)&&ad(g,0x51,position(sx,sy,dx,dy,direction))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,2);}
std::vector<Quad> packed24(const std::vector<u32>& words,unsigned pad=0xa5){
    std::vector<Quad> out((words.size()*3+15)/16,Quad{0,0});
    for(unsigned n=0;n<out.size()*16;++n){const unsigned byte=n<words.size()*3 ? unsigned((words[n/3]>>(8*(n%3)))&255):pad;out[n/16][(n%16)/8]|=u64(byte)<<(8*(n%8));}return out;
}
unsigned retained_alpha(unsigned x,unsigned y){return (y<16?32u:128u)*(x<16?1u:2u)-(y>=16&&x>=16?64u:0u);}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{view(0,1,true,5),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{upload_config,0x50},{0,0x51},{32|(u64(32)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    for(unsigned block=0;block<4;++block){out.push_back({tag(64,0,2,false),0});for(unsigned n=block*256;n<(block+1)*256;n+=4){u64 q[2]={};for(unsigned k=0;k<4;++k)q[k/2]|=u64(retained_alpha((n+k)%32,(n+k)/32))<<(24+32*(k%2));out.push_back({q[0],q[1]});}}
    out.push_back({tag(4,1,0,false),0xe});for(auto q:std::vector<Quad>{{upload24_config,0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}})out.push_back(q);
    std::vector<u32> words;for(unsigned n=0;n<256;++n)words.push_back(pattern(n%16,n/16));const auto rgb=packed24(words);
    out.push_back({tag(1,0,2,false),0});out.push_back(rgb[0]);out.push_back({tag(47,0,2,false),0});for(unsigned n=1;n<48;++n)out.push_back(rgb[n]);
    std::vector<Quad> draw={{copy24_config,0x50}};
    for(auto p:std::vector<std::array<unsigned,4>>{{0,0,16,0},{16,0,0,16},{0,16,16,16}}){draw.push_back({position(p[0],p[1],p[2],p[3]),0x51});draw.push_back({16|(u64(16)<<32),0x52});draw.push_back({2,0x53});}
    for(auto q:std::vector<Quad>{{view(0,1,true,5),6},{0x156,0},{color(0x80808080),1},{0,3},{xyz(4,4,100),5},{uv(512,512),3},{xyz(60,26,100),5},
        {position(0,0,4,0,1),0x51},{28|(u64(32)<<32),0x52},{2,0x53},{position(0,0,0,4,2),0x51},{32|(u64(28)<<32),0x52},{2,0x53},
        {view(1,1,true,5),6},{texa(128),0x3b},{0x60,0x14},{0,3},{xyz(4,34,200),5},{uv(512,512),3},{xyz(60,56,200),5}})draw.push_back(q);
    for(unsigned at=0;at<draw.size();){const unsigned n=at?unsigned(draw.size())-at:28u;out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
u32 sampled(unsigned u,unsigned v,bool linear){
    if(!linear){const unsigned x=u/16,y=v/16;return (pattern(x%16,y%16)&0xffffff)|(retained_alpha(x,y)<<24);}
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned fu=(u+8)%16,fv=(v+8)%16;
    const auto source=[](int x,int y){const unsigned a=unsigned(std::clamp(x,0,31)),b=unsigned(std::clamp(y,0,31));return (pattern((a>=4?a-4:a)%16,(b>=4?b-4:b)%16)&0xffffff)|0x80000000u;};
    const u32 p[]={source(x,y),source(x+1,y),source(x,y+1),source(x+1,y+1)};u32 c=0;
    for(unsigned sh=0;sh<32;sh+=8){const unsigned a=(((p[0]>>sh)&255)*(16-fu)+((p[1]>>sh)&255)*fu)/16,b=(((p[2]>>sh)&255)*(16-fu)+((p[3]>>sh)&255)*fu)/16;c|=((a*(16-fv)+b*fv)/16)<<sh;}return c;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff282018,z=0;
    for(unsigned row=0;row<2;++row){const unsigned top=row?34:4;if(x>=4&&x<60&&y>=top&&y<top+22){c=over(sampled(32*(2*(x-4)+1)/7,128*(2*(y-top)+1)/11,row!=0),c);z=row?200:100;}}
    if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    if(g.qwords()!=364||g.tags()!=11||g.packets()!=1||g.writes()!=50||g.ad_writes()!=47||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=7||g.primitives()!=4||g.pixel_writes()!=6561||g.depth_writes()!=6561||g.blended_pixels()!=2464||g.texture_samples()!=2464||g.image_qwords()!=304||g.uploaded_pixels()!=1280||g.texture_uploads()!=2||g.texture_copies()!=5||g.copied_texels()!=2560||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active()||g.upload_pending_bytes()||g.upload_pending_rgb())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(512,512);regs[5]=xyz(60,60,0xffffffff);regs[6]=view(1,1,true,5);regs[8]=5;regs[0x3b]=texa(128);
    regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x14]=0x60;regs[0x50]=copy24_config;regs[0x51]=position(0,0,0,4,2);regs[0x53]=2;regs[0x52]=32|(u64(28)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);const u32 tex=x<32&&y<32?(pattern((x>=4?x-4:x)%16,(y>=4?y-4:y)%16)&0xffffff)|(retained_alpha(x,y)<<24):0;if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=tex)return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
bool upload(GifGs& g,unsigned w,unsigned h,const std::vector<u32>& p){
    if(!ad(g,0x50,upload_config)||!ad(g,0x51,0)||!ad(g,0x52,w|(u64(h)<<32))||!ad(g,0x53,0))return false;
    for(unsigned at=0;at<p.size();){const unsigned n=std::min(64u,unsigned((p.size()-at+3)/4));if(!g.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){u64 q[2]={};for(unsigned t=0;t<4;++t){const u32 v=at<p.size()?p[at++]:0;q[t/2]|=u64(v)<<(32*(t%2));}if(!g.push(q[0],q[1]))return false;}}return true;
}
bool begin24(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h){return ad(g,0x50,upload24_config)&&ad(g,0x51,position(0,0,x,y))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,0);}
bool send24(GifGs& g,const std::vector<Quad>& p,unsigned chunk=64){for(unsigned at=0;at<p.size();){const unsigned n=std::min(chunk,unsigned(p.size())-at);if(!g.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){const auto q=p[at++];if(!g.push(q[0],q[1]))return false;}}return true;}

}
bool prepare_gif_copy24_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_copy24_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==364&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_copy24_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_copy24_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[440];if(g){std::snprintf(s,sizeof(s),"GIF COPY24 DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu blend=%llu copies=%llu copied=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),(unsigned long long)g->blended_pixels(),(unsigned long long)g->texture_copies(),(unsigned long long)g->copied_texels(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);std::snprintf(s,sizeof(s),"GIF COPY24 UPLOAD image=%llu texels=%llu uploads=%llu pending=%u rgb=%06x",(unsigned long long)g->image_qwords(),(unsigned long long)g->uploaded_pixels(),(unsigned long long)g->texture_uploads(),g->upload_pending_bytes(),g->upload_pending_rgb());emit(context,s);}bool ok=ready&&verify_gif_copy24_smoke(c,*g,*d);emit(context,ok?"GIF COPY24 SMOKE PASS":"GIF COPY24 SMOKE FAIL");return ok;}
TestStats gif_copy24_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    std::vector<u32> original(4096);for(unsigned n=0;n<4096;++n)original[n]=((n*37u&255)<<24)|((n*0x12c5u+0x010304)&0xffffff);
    g->reset();upload(*g,64,64,original);auto seeded=std::make_shared<GifGs>(*g);auto fresh=[&](){*g=*seeded;};
    auto apply=[](const std::vector<u32>& in,unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h,bool rgb24=true){auto out=in;for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){const unsigned dst=(dy+y)*64+dx+x,src=(sy+y)*64+sx+x;out[dst]=rgb24?(in[dst]&0xff000000u)|(in[src]&0xffffff):in[src];}return out;};
    auto reference=[&](unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h){return apply(original,sx,sy,dx,dy,w,h);};
    auto equal=[](const GifGs& out,const std::vector<u32>& v){return std::equal(v.begin(),v.end(),out.texture().begin());};
    bool formats=true;for(unsigned src=0;src<64;++src)for(unsigned dst=0;dst<64;++dst){g->reset();g->push(tag(),0xe);auto before=state(*g);const bool ok=g->push(copy_config|(u64(src)<<24)|(u64(dst)<<56),0x50);formats &= ok==((src==0&&dst==0)||(src==1&&dst==1))&&(ok||state(*g)==before);}
    check("Local-copy BITBLTBUF accepts matching PSMCT32/24 only; every mixed/other format rejects",formats);
    bool strict=true;for(unsigned bit=0;bit<64;++bit){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(copy24_config^(u64(1)<<bit),0x50)&&state(*g)==before&&g->push(copy24_config,0x50);}
    check("Every changed copy24 base/stride/format/reserved bit rejects atomically and can retry",strict);
    bool disjoint=true;for(auto r:std::vector<std::array<unsigned,6>>{{0,0,32,32,16,16},{48,48,0,0,16,16},{0,0,0,63,64,1},{0,0,63,0,1,64},{63,63,0,0,1,1}})for(unsigned dir=0;dir<4;++dir){fresh();disjoint &= local_copy24(*g,r[0],r[1],r[2],r[3],r[4],r[5],dir)&&equal(*g,reference(r[0],r[1],r[2],r[3],r[4],r[5]))&&g->texture_copies()==1&&g->copied_texels()==r[4]*r[5];}
    check("All disjoint directions transfer source RGB while preserving every destination high byte",disjoint);
    bool source_alpha=true;for(unsigned a=0;a<256;++a){g->reset();upload(*g,2,1,{(a<<24)|0x123456,0xad665544});source_alpha &= local_copy24(*g,0,0,1,0,1,1)&&g->texture()[0]==((a<<24)|0x123456)&&g->texture()[1]==0xad123456;}
    check("All 256 source alpha bytes are ignored rather than imported into the RGB24 destination",source_alpha);
    bool dest_alpha=true;for(unsigned a=0;a<256;++a){g->reset();upload(*g,2,1,{0x5c123456,(a<<24)|0x665544});dest_alpha &= local_copy24(*g,0,0,1,0,1,1)&&g->texture()[1]==((a<<24)|0x123456);}
    check("All 256 destination alpha bytes survive exactly, including zero and the 127/128 boundary",dest_alpha);
    bool horizontal=true;unsigned hcases=0;
    for(unsigned w=1;w<=64;++w)for(unsigned dx=0;dx+w<=64;++dx)for(unsigned dir:{0u,1u}){fresh();const bool accepted=!dx||dx>=w||dir==1;const bool ok=local_copy24(*g,0,0,dx,0,w,1,dir);horizontal &= ok==accepted&&equal(*g,accepted?reference(0,0,dx,0,w,1):original)&&g->texture_copies()==unsigned(accepted)&&g->copied_texels()==(accepted?w:0);++hcases;}
    check("Every width/rightward destination checks safe/rejected RGB24 traversal against a frozen source",horizontal&&hcases==4160);
    bool vertical=true;unsigned vcases=0;
    for(unsigned h=1;h<=64;++h)for(unsigned dy=0;dy+h<=64;++dy)for(unsigned dir:{0u,2u}){fresh();const bool accepted=!dy||dy>=h||dir==2;const bool ok=local_copy24(*g,0,0,0,dy,1,h,dir);vertical &= ok==accepted&&equal(*g,accepted?reference(0,0,0,dy,1,h):original)&&g->texture_copies()==unsigned(accepted)&&g->copied_texels()==(accepted?h:0);++vcases;}
    check("Every height/downward destination preserves destination alpha through accepted RGB overlap",vertical&&vcases==4160);
    bool matrix=true;for(unsigned w:{2u,8u,16u})for(unsigned h:{2u,8u,16u})for(unsigned dx:{7u,8u,9u})for(unsigned dy:{7u,8u,9u})for(unsigned dir=0;dir<4;++dir){fresh();const bool accepted=dy<8||(dy==8?(dx<=8||(dir&1)):(dir&2));const bool ok=local_copy24(*g,8,8,dx,dy,w,h,dir);matrix &= ok==accepted&&equal(*g,accepted?reference(8,8,dx,dy,w,h):original);}
    check("Two-dimensional size/relative-position/direction matrix keeps every original alpha byte",matrix);
    bool self=true;for(unsigned dir=0;dir<4;++dir){fresh();self &= local_copy24(*g,0,0,0,0,64,64,dir)&&equal(*g,original)&&g->copied_texels()==4096&&g->texture_copies()==1;}
    check("Exact full-slot RGB24 self copies retain all bits and count the complete rectangle",self);
    bool atomic=true;for(auto p:std::vector<std::array<unsigned,5>>{{8,8,9,8,0},{8,8,9,8,2},{8,8,8,9,0},{8,8,8,9,1},{8,8,7,9,1}}){fresh();ad(*g,0x50,copy24_config);ad(*g,0x51,position(p[0],p[1],p[2],p[3],p[4]));ad(*g,0x52,16|(u64(16)<<32));g->push(tag(),0xe);auto before=state(*g);atomic &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);}
    check("Unsafe RGB24 overlap rejects before source/destination bytes, counters or parser effects",atomic);
    fresh();ad(*g,0x50,copy24_config);ad(*g,0x51,position(8,8,12,8));ad(*g,0x52,24|(u64(16)<<32));g->push(tag(),0xe);auto before=state(*g);bool retry=!g->push(2,0x53)&&state(*g)==before&&g->push(position(8,8,12,8,1),0x51)&&ad(*g,0x53,2);
    check("Corrected direction retries exactly one RGB-only copy without importing source alpha",retry&&equal(*g,reference(8,8,12,8,24,16))&&g->texture_copies()==1);
    bool bounds=true;for(unsigned dir=0;dir<4;++dir)for(auto r:std::vector<std::array<unsigned,6>>{{63,0,0,32,2,1},{0,63,32,0,1,2},{0,0,63,32,2,1},{0,0,32,63,1,2}}){fresh();ad(*g,0x50,copy24_config);ad(*g,0x51,position(r[0],r[1],r[2],r[3],dir));ad(*g,0x52,r[4]|(u64(r[5])<<32));g->push(tag(),0xe);before=state(*g);bounds &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);}
    check("RGB24 mask does not relax complete source/destination preflight or permit wrapping",bounds);
    fresh();auto chain=original;bool mixed=true;for(auto r:std::vector<std::array<unsigned,8>>{{0,0,32,0,16,16,0,0},{32,0,32,16,16,16,0,1},{32,16,32,20,16,12,2,1},{32,20,0,32,16,12,0,0}}){mixed &= ad(*g,0x50,r[7]?copy24_config:copy_config)&&ad(*g,0x51,position(r[0],r[1],r[2],r[3],r[6]))&&ad(*g,0x52,r[4]|(u64(r[5])<<32))&&ad(*g,0x53,2);chain=apply(chain,r[0],r[1],r[2],r[3],r[4],r[5],r[7]);mixed &= equal(*g,chain);}
    check("Chained PSMCT32 and PSMCT24 copies independently replace or retain current destination alpha",mixed&&g->texture_copies()==4&&g->copied_texels()==896);
    bool independent=true;for(unsigned log=0;log<7;++log)for(unsigned psm=0;psm<2;++psm)for(unsigned mode=0;mode<4;++mode){fresh();ad(*g,6,view(psm,mode,false,log));ad(*g,0x3b,texa(219,true));independent &= local_copy24(*g,32,32,0,0,16,16)&&equal(*g,reference(32,32,0,0,16,16));}
    check("Copy format/bounds are independent of TEX0 dimensions, view, TFX/TCC and TEXA",independent);
    fresh();ad(*g,6,view(0,1,true,6));ad(*g,0,0x116);ad(*g,3,uv(12*16,8*16));ad(*g,5,xyz(0,0));bool pending=g->pending_vertices()==1&&local_copy24(*g,8,8,12,8,16,16,1)&&g->pending_vertices()==1;ad(*g,3,uv(13*16,9*16));ad(*g,5,xyz(1,1));
    check("RGB24 copy retains pending UV and the completing sprite samples destination alpha with new RGB",pending&&g->pixels()[0]==reference(8,8,12,8,16,16)[8*64+12]&&g->texture_samples()==1);
    fresh();std::vector<u32> p19;for(unsigned n=0;n<19;++n)p19.push_back(0x102030+n);const auto q19=packed24(p19);begin24(*g,0,0,19,1);g->push(tag(1,0,2),0);g->push(q19[0][0],q19[0][1]);bool carry=true;
    for(auto bad:std::vector<Quad>{{copy24_config,0x50},{2,0x53}}){g->push(tag(),0xe);before=state(*g);carry &= !g->push(bad[0],bad[1])&&state(*g)==before&&g->push(0,0xf);}
    carry &= g->upload_pending_bytes()==1&&send24(*g,std::vector<Quad>(q19.begin()+1,q19.end()),1);auto after=original;for(unsigned n=0;n<19;++n)after[n]=(after[n]&0xff000000u)|p19[n];carry &= local_copy24(*g,0,0,32,32,19,1);after=apply(after,0,0,32,32,19,1);
    check("Copy24 rejects during partial IMAGE24 without damaging carry and succeeds after completion",carry&&equal(*g,after)&&!g->upload_pending_bytes()&&!g->upload_pending_rgb());
    fresh();ad(*g,0x50,upload_config);ad(*g,0x51,0);ad(*g,0x52,8|(u64(1)<<32));ad(*g,0x53,0);g->push(tag(1,0,2),0);g->push(0x1122334455667788,0x99aabbccddeeff00);g->push(tag(),0xe);before=state(*g);bool busy=!g->push(copy24_config,0x50)&&state(*g)==before&&g->push(3,0x53);
    check("Live PSMCT32 IMAGE also rejects the newly valid copy24 configuration before state changes",busy&&g->texture()[0]==0x55667788&&g->uploaded_pixels()==4100&&!g->texture_copies());
    fresh();local_copy24(*g,32,32,0,0,1,1);const u32 high=original[0]&0xff000000u;begin24(*g,0,0,1,1);send24(*g,packed24({0x654321}));bool upload_after=g->texture()[0]==(high|0x654321);upload(*g,1,1,{0x91623344});
    check("RGB24 upload after copy retains current alpha while a later PSMCT32 upload replaces all bits",upload_after&&g->texture()[0]==0x91623344);
    auto plain=std::make_shared<GifGs>();bool geometry=true;const auto copied=reference(0,0,4,0,28,32);
    for(unsigned kind=0;kind<7;++kind)for(bool linear:{false,true})for(unsigned psm=0;psm<2;++psm){fresh();local_copy24(*g,0,0,4,0,28,32,1);plain->reset();upload(*plain,64,64,copied);for(auto out:{g,plain}){ad(*out,6,view(psm,1,true,6));ad(*out,0x3b,texa(173,true));ad(*out,0,0x110|kind);ad(*out,0x14,linear?0x60:0);ad(*out,3,uv(300,128));}for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}})for(auto out:{g,plain})ad(*out,5,xyz(xy[0],xy[1]));geometry &= g->pixels()==plain->pixels()&&g->texture()==plain->texture()&&g->texture_samples()==plain->texture_samples();}
    check("RGB24 copies match independent snapshot uploads across every geometry/filter and both views",geometry);
    fresh();local_copy24(*g,8,8,12,12,24,24,3);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();reset &= !g->texture_copies()&&!g->copied_texels()&&!g->registers()[0x50];
    check("CPU reset retains copy24 data/registers/history and GS reset clears them",reset);
    fresh();d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);put(c,data,tag(5),0xe);put(c,data+16,copy24_config,0x50);put(c,data+32,position(8,8,12,12,3),0x51);put(c,data+48,24|(u64(24)<<32),0x52);put(c,data+64,2,0x53);put(c,data+80,u64(1)<<63,0x3b);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,6);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+80,8,texa());rollback &= c.write(GifDma::chcr_address,4,0x101);
    check("Late normal DMA failure restores RGB24 source/destination bytes and counters before retry",rollback&&equal(*g,reference(8,8,12,12,24,24))&&g->texture_copies()==1);
    prepare_gif_copy24_smoke(c,g,d);c.run(1000);check("Nested copy24 guest independently verifies retained quadrant alpha and before/after RGB snapshots",verify_gif_copy24_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_copy24_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_copy24_smoke(c,*g,*d);}prepare_gif_copy24_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_copy24_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("Copy24 guest agrees under step/budgets 1..20 including zero/stopped work",budgets);
    prepare_gif_copy24_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);bool negative=verify_gif_copy24_smoke(c,*g,*d);auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[16]^=0x1000000;negative &= !verify_gif_copy24_smoke(c,*g,*d);tex[16]^=0x1000000;ad(*g,0x50,copy_config);negative &= !verify_gif_copy24_smoke(c,*g,*d);
    check("Nested late error rolls back both uploads and all copies; verifier detects retained alpha/format damage",rollback&&negative);
    prepare_gif_image24_smoke(c,g,d);c.run(1000);check("Prior RGB24 IMAGE scene retains every surface/register and work counter",verify_gif_image24_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

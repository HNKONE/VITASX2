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
u64 position(unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned direction=0){return sx|(u64(sy)<<16)|(u64(dx)<<32)|(u64(dy)<<48)|(u64(direction&1)<<60)|(u64((direction>>1)&1)<<59);}
bool local_copy(GifGs& g,unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h,unsigned direction=0){return ad(g,0x50,copy_config)&&ad(g,0x51,position(sx,sy,dx,dy,direction))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,2);}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{tex0(),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{upload_config,0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(pattern(n%16,n/16))|(u64(pattern((n+1)%16,(n+1)/16))<<32),u64(pattern((n+2)%16,(n+2)/16))|(u64(pattern((n+3)%16,(n+3)/16))<<32)});
    std::vector<Quad> draw={{copy_config,0x50}};
    for(auto p:std::vector<std::array<unsigned,4>>{{0,0,16,0},{16,0,0,16},{0,16,16,16}}){draw.push_back({position(p[0],p[1],p[2],p[3]),0x51});draw.push_back({16|(u64(16)<<32),0x52});draw.push_back({2,0x53});}
    for(auto q:std::vector<Quad>{{0x116,0},{color(0x80808080),1},{0,3},{xyz(4,4,100),5},{uv(512,512),3},{xyz(60,26,100),5},
        {position(0,0,4,0,1),0x51},{28|(u64(32)<<32),0x52},{2,0x53},{position(0,0,0,4,2),0x51},{32|(u64(28)<<32),0x52},{2,0x53},
        {0x60,0x14},{0,3},{xyz(4,34,200),5},{uv(512,512),3},{xyz(60,56,200),5}})draw.push_back(q);
    // Keep the lower sprite pending across GIF tags after its first kick.
    for(unsigned at=0;at<draw.size();){const unsigned n=at?unsigned(draw.size())-at:25u;out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
u32 sampled(unsigned u,unsigned v,bool linear){
    if(!linear)return pattern((u/16)%16,(v/16)%16);
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned fu=(u+8)%16,fv=(v+8)%16;
    const unsigned x0=unsigned(std::clamp(x,0,31)),x1=unsigned(std::clamp(x+1,0,31)),y0=unsigned(std::clamp(y,0,31)),y1=unsigned(std::clamp(y+1,0,31));
    const auto shifted=[](unsigned x,unsigned y){return pattern((x>=4?x-4:x)%16,(y>=4?y-4:y)%16);};
    const u32 p[]={shifted(x0,y0),shifted(x1,y0),shifted(x0,y1),shifted(x1,y1)};u32 c=0;
    for(unsigned sh=0;sh<32;sh+=8){const unsigned a=(((p[0]>>sh)&255)*(16-fu)+((p[1]>>sh)&255)*fu)/16,b=(((p[2]>>sh)&255)*(16-fu)+((p[3]>>sh)&255)*fu)/16;c|=((a*(16-fv)+b*fv)/16)<<sh;}return c;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff282018,z=0;
    for(unsigned row=0;row<2;++row){const unsigned top=row?34:4;if(x>=4&&x<60&&y>=top&&y<top+22){c=sampled(32*(2*(x-4)+1)/7,128*(2*(y-top)+1)/11,row!=0);z=row?200:100;}}
    if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    if(g.qwords()!=111||g.tags()!=5||g.packets()!=1||g.writes()!=43||g.ad_writes()!=40||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=7||g.primitives()!=4||g.pixel_writes()!=6561||g.depth_writes()!=6561||g.blended_pixels()||g.texture_samples()!=2464||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.texture_copies()!=5||g.copied_texels()!=2560||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(512,512);regs[5]=xyz(60,60,0xffffffff);regs[6]=tex0();regs[8]=5;
    regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x14]=0x60;regs[0x50]=copy_config;regs[0x51]=position(0,0,0,4,2);regs[0x53]=2;regs[0x52]=32|(u64(28)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<32&&y<32?pattern((x>=4?x-4:x)%16,(y>=4?y-4:y)%16):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_direction_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_direction_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==111&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_direction_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_direction_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[320];if(g){std::snprintf(s,sizeof(s),"GIF DIR DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu copies=%llu copied=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),(unsigned long long)g->texture_copies(),(unsigned long long)g->copied_texels(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_direction_smoke(c,*g,*d);emit(context,ok?"GIF DIR SMOKE PASS":"GIF DIR SMOKE FAIL");return ok;}
TestStats gif_direction_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    auto image=[](GifGs& out,const std::vector<u32>& p){unsigned at=0;while(at<p.size()){const unsigned n=std::min(64u,unsigned((p.size()-at+3)/4));if(!out.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){u64 q[2]={};for(unsigned t=0;t<4;++t){const u32 v=at<p.size()?p[at++]:0xdeadbeef;q[t/2]|=u64(v)<<(32*(t%2));}if(!out.push(q[0],q[1]))return false;}}return true;};
    auto begin=[](GifGs& out,unsigned w,unsigned h){return ad(out,0x50,upload_config)&&ad(out,0x51,0)&&ad(out,0x52,w|(u64(h)<<32))&&ad(out,0x53,0);};
    std::vector<u32> original(4096);for(unsigned n=0;n<4096;++n)original[n]=0x80000000u|n|((n%64)<<16);
    g->reset();begin(*g,64,64);image(*g,original);auto seeded=std::make_shared<GifGs>(*g);
    auto fresh=[&](){*g=*seeded;};
    auto reference=[&](unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h){auto v=original;for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)v[(dy+y)*64+dx+x]=original[(sy+y)*64+sx+x];return v;};
    auto texture_equals=[](const GifGs& out,const std::vector<u32>& v){return std::equal(v.begin(),v.end(),out.texture().begin());};
    bool fields=true;for(unsigned dir=0;dir<4;++dir){fresh();fields &= ad(*g,0x51,position(1,2,32,33,dir))&&g->registers()[0x51]==position(1,2,32,33,dir)&&!g->texture_copies();}
    check("All four DIRX/DIRY combinations retain exact raw position fields without copying",fields);
    bool strict=true;for(unsigned bit=0;bit<64;++bit)if(bit%16>=6&&bit!=59&&bit!=60){fresh();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(u64(1)<<bit,0x51)&&state(*g)==before&&g->push(position(0,0,32,32,3),0x51);}
    check("Direction support does not admit out-of-slot coordinates or other reserved bits",strict);
    bool disjoint=true;for(auto r:std::vector<std::array<unsigned,6>>{{0,0,32,32,16,16},{48,48,0,0,16,16},{0,0,0,63,64,1},{0,0,63,0,1,64},{63,63,0,0,1,1}})for(unsigned dir=0;dir<4;++dir){fresh();disjoint &= local_copy(*g,r[0],r[1],r[2],r[3],r[4],r[5],dir)&&texture_equals(*g,reference(r[0],r[1],r[2],r[3],r[4],r[5]))&&g->texture_copies()==1;}
    check("Disjoint copies keep orientation for every direction, including full-width/height edges",disjoint);
    bool self=true;for(unsigned dir=0;dir<4;++dir){fresh();self &= local_copy(*g,0,0,0,0,64,64,dir)&&texture_equals(*g,original)&&g->copied_texels()==4096;}
    check("All direction flags normalize exact full-slot self copies without extra storage",self);
    bool right=true;for(unsigned dir:{1u,3u}){fresh();right &= local_copy(*g,8,8,12,8,24,16,dir)&&texture_equals(*g,reference(8,8,12,8,24,16));}
    check("Rightward same-row overlap reads source from right to left before overwriting it",right);
    bool down=true;for(unsigned dir:{2u,3u}){fresh();down &= local_copy(*g,8,8,8,12,16,24,dir)&&texture_equals(*g,reference(8,8,8,12,16,24));}
    check("Downward overlap reads bottom rows first and preserves every source snapshot word",down);
    bool diagonal=true;for(unsigned dir:{2u,3u})for(unsigned dx:{4u,12u}){fresh();diagonal &= local_copy(*g,8,8,dx,12,24,24,dir)&&texture_equals(*g,reference(8,8,dx,12,24,24));}
    check("Bottom-first traversal safely handles both diagonal downward overlap directions",diagonal);
    bool forward=true;for(auto p:std::vector<std::array<unsigned,4>>{{12,8,8,8},{8,12,8,8},{12,12,8,8},{8,12,12,8}})for(unsigned dir=0;dir<4;++dir){fresh();forward &= local_copy(*g,p[0],p[1],p[2],p[3],24,24,dir)&&texture_equals(*g,reference(p[0],p[1],p[2],p[3],24,24));}
    check("Left/up overlapping requests normalize unnecessary reverse flags and retain snapshot data",forward);
    bool horizontal=true;unsigned horizontal_cases=0;
    for(unsigned w=1;w<=64;++w)for(unsigned dx=0;dx+w<=64;++dx)for(unsigned dir:{0u,1u}){fresh();const bool accepted=!dx||dx>=w||dir==1;const bool ok=local_copy(*g,0,0,dx,0,w,1,dir);horizontal &= ok==accepted&&texture_equals(*g,accepted?reference(0,0,dx,0,w,1):original)&&g->texture_copies()==unsigned(accepted)&&g->copied_texels()==(accepted?w:0);++horizontal_cases;}
    check("Every width 1..64 and rightward destination exhausts safe/rejected horizontal traversals",horizontal&&horizontal_cases==4160);
    bool vertical=true;unsigned vertical_cases=0;
    for(unsigned h=1;h<=64;++h)for(unsigned dy=0;dy+h<=64;++dy)for(unsigned dir:{0u,2u}){fresh();const bool accepted=!dy||dy>=h||dir==2;const bool ok=local_copy(*g,0,0,0,dy,1,h,dir);vertical &= ok==accepted&&texture_equals(*g,accepted?reference(0,0,0,dy,1,h):original)&&g->texture_copies()==unsigned(accepted)&&g->copied_texels()==(accepted?h:0);++vertical_cases;}
    check("Every height 1..64 and downward destination exhausts safe/rejected vertical traversals",vertical&&vertical_cases==4160);
    bool matrix=true;for(unsigned w:{2u,8u,16u})for(unsigned h:{2u,8u,16u})for(unsigned dx:{7u,8u,9u})for(unsigned dy:{7u,8u,9u})for(unsigned dir=0;dir<4;++dir){fresh();const bool accepted=dy<8||(dy==8?(dx<=8||(dir&1)):(dir&2));const bool ok=local_copy(*g,8,8,dx,dy,w,h,dir);matrix &= ok==accepted&&texture_equals(*g,accepted?reference(8,8,dx,dy,w,h):original);}
    check("Two-dimensional size/relative-position/direction matrix matches immutable source references",matrix);
    bool atomic=true;for(auto p:std::vector<std::array<unsigned,5>>{{8,8,9,8,0},{8,8,9,8,2},{8,8,8,9,0},{8,8,8,9,1},{8,8,7,9,1}}){fresh();ad(*g,0x50,copy_config);ad(*g,0x51,position(p[0],p[1],p[2],p[3],p[4]));ad(*g,0x52,16|(u64(16)<<32));g->push(tag(),0xe);auto before=state(*g);atomic &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);}
    check("Unsafe overlap directions reject before texel, copy-count or parser changes",atomic);
    fresh();ad(*g,0x50,copy_config);ad(*g,0x51,position(8,8,12,8));ad(*g,0x52,24|(u64(16)<<32));g->push(tag(),0xe);auto before=state(*g);atomic=!g->push(2,0x53)&&state(*g)==before&&g->push(position(8,8,12,8,1),0x51)&&ad(*g,0x53,2);
    check("Correcting direction after a rejected trigger commits one copy of the original source",atomic&&g->texture_copies()==1&&texture_equals(*g,reference(8,8,12,8,24,16)));
    g->reset();begin(*g,8,1);image(*g,{1,2,3,4});g->push(tag(),0xe);before=state(*g);bool busy=!g->push(position(0,0,1,0,3),0x51)&&state(*g)==before&&g->push(0,0xf);image(*g,{5,6,7,8});
    check("Direction writes during live IMAGE reject without changing its committed prefix or cursor",busy&&g->texture_uploads()==1&&g->texture()[7]==8&&!g->texture_copies());
    bool uploads=true;for(unsigned dir:{1u,2u,3u}){g->reset();ad(*g,0x50,upload_config);ad(*g,0x51,position(0,0,0,0,dir));ad(*g,0x52,1|(u64(1)<<32));g->push(tag(),0xe);before=state(*g);uploads &= !g->push(0,0x53)&&state(*g)==before&&g->push(3,0x53);}
    check("Host-to-local upload still rejects copy direction flags before activating a cursor",uploads);
    fresh();ad(*g,0,0x111);ad(*g,6,tex0());ad(*g,3,uv(12*16,8*16));ad(*g,5,xyz(4,4));bool pending=g->pending_vertices()==1&&local_copy(*g,8,8,12,8,20,8,1)&&g->pending_vertices()==1;ad(*g,3,uv(20*16,8*16));ad(*g,5,xyz(12,4));for(unsigned n=0;n<8;++n)pending &= g->pixels()[4*64+4+n]==original[8*64+8+n];
    check("Overlapping copy preserves pending UV and samples newly shifted data at the completing kick",pending&&g->texture_samples()==8);
    auto plain=std::make_shared<GifGs>();bool geometry=true;const auto shifted=reference(0,0,4,0,28,32);
    for(unsigned kind=0;kind<7;++kind)for(bool linear:{false,true}){fresh();local_copy(*g,0,0,4,0,28,32,1);plain->reset();begin(*plain,64,64);image(*plain,shifted);for(auto out:{g,plain}){ad(*out,0,0x110|kind);ad(*out,6,tex0());ad(*out,0x14,linear?0x60:0);ad(*out,3,uv(300,128));}for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}})for(auto out:{g,plain})ad(*out,5,xyz(xy[0],xy[1]));geometry &= g->pixels()==plain->pixels()&&g->texture()==plain->texture()&&g->texture_samples()==plain->texture_samples();}
    check("Directed-overlap texels match snapshot uploads across every geometry and both filters",geometry);
    bool bounds=true;for(unsigned dir=0;dir<4;++dir)for(auto r:std::vector<std::array<unsigned,6>>{{63,0,0,32,2,1},{0,63,32,0,1,2},{0,0,63,32,2,1},{0,0,32,63,1,2}}){fresh();ad(*g,0x50,copy_config);ad(*g,0x51,position(r[0],r[1],r[2],r[3],dir));ad(*g,0x52,r[4]|(u64(r[5])<<32));g->push(tag(),0xe);before=state(*g);bounds &= !g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);}
    check("Reverse traversal never relaxes source/destination bounds or wraps past a slot edge",bounds);
    fresh();local_copy(*g,8,8,12,12,24,24,3);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();reset &= !g->texture_copies()&&!g->copied_texels()&&!g->registers()[0x51];
    check("CPU reset retains raw directions/data/history while GS reset clears all of them",reset);
    fresh();d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);put(c,data,tag(5),0xe);put(c,data+16,copy_config,0x50);put(c,data+32,position(8,8,12,12,3),0x51);put(c,data+48,24|(u64(24)<<32),0x52);put(c,data+64,2,0x53);put(c,data+80,u64(1)<<63,0x51);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,6);before=state(*g);atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+80,8,position(8,8,12,12,3));atomic &= c.write(GifDma::chcr_address,4,0x101);
    check("Late normal DMA failure restores overlapping source/destination data and counters before retry",atomic&&g->texture_copies()==1&&texture_equals(*g,reference(8,8,12,12,24,24)));
    prepare_gif_direction_smoke(c,g,d);c.run(1000);check("Nested direction guest preserves the before-copy image and verifies the shifted texture independently",verify_gif_direction_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_direction_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_direction_smoke(c,*g,*d);}prepare_gif_direction_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_direction_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("Direction guest agrees under step and budgets 1..20 including zero/stopped work",budgets);
    prepare_gif_direction_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);bool negative=verify_gif_direction_smoke(c,*g,*d);auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[8*64+8]^=1;negative &= !verify_gif_direction_smoke(c,*g,*d);tex[8*64+8]^=1;ad(*g,0x51,position(0,0,0,4,3));negative &= !verify_gif_direction_smoke(c,*g,*d);
    check("Late nested rollback retries exactly; verifier rejects shifted texel or raw direction damage",rollback&&negative);
    prepare_gif_copy_smoke(c,g,d);c.run(1000);check("Prior disjoint-copy scene retains every surface, copy counter, parser and work count",verify_gif_copy_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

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
u32 expanded(u32 word,unsigned a,bool aem){const u32 rgb=word%0x1000000u;return rgb|((aem&&rgb==0?0:a)<<24);}
u32 over(u32 src,u32 dst){u32 out=src&0xff000000u;for(unsigned sh=0;sh<24;sh+=8){const int a=(src>>sh)&255,b=(dst>>sh)&255;out|=u32(std::clamp(int(std::floor(double(a-b)*(src>>24)/128.0))+b,0,255))<<sh;}return out;}
std::vector<u64> state(const GifGs& g){std::vector<u64> s={g.remaining(),g.packet_open(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining(),g.upload_pending_bytes(),g.upload_pending_rgb(),g.texture_copies(),g.copied_texels()};for(auto x:g.registers())s.push_back(x);for(auto x:g.pixels())s.push_back(x);for(auto x:g.depth())s.push_back(x);for(auto x:g.texture())s.push_back(x);return s;}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 v=0;c.read(from+n*8,8,v);c.write(to+n*8,8,v);}}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
constexpr u64 upload_config=(u64(128)<<32)|(u64(1)<<48);
constexpr u64 upload24_config=upload_config|(u64(1)<<56);
constexpr u64 copy_config=upload_config|128|(u64(1)<<16);
u64 position(unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned direction=0){return sx|(u64(sy)<<16)|(u64(dx)<<32)|(u64(dy)<<48)|(u64(direction&1)<<60)|(u64((direction>>1)&1)<<59);}
bool local_copy(GifGs& g,unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h,unsigned direction=0){return ad(g,0x50,copy_config)&&ad(g,0x51,position(sx,sy,dx,dy,direction))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,2);}
std::vector<Quad> packed24(const std::vector<u32>& words,unsigned pad=0xa5){
    std::vector<Quad> out((words.size()*3+15)/16,Quad{0,0});
    for(unsigned n=0;n<out.size()*16;++n){const unsigned byte=n<words.size()*3 ? unsigned((words[n/3]>>(8*(n%3)))&255):pad;out[n/16][(n%16)/8]|=u64(byte)<<(8*(n%8));}return out;
}
std::vector<Quad> panel(unsigned row){
    std::vector<Quad> draw;for(unsigned col=0;col<3;++col){const unsigned x=4+20*col,y=4+30*row;
        for(auto q:std::vector<Quad>{{view(col?1:0),6},{texa(col==1?64:128,row!=0),0x3b},{row?0x60u:0u,0x14},{0x156,0},{color(0x80808080),1},{0,3},{xyz(x,y,100+100*row),5},{uv(256,256),3},{xyz(x+16,y+20,100+100*row),5}})draw.push_back(q);
    }return draw;
}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{view(0),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{upload_config,0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<64;++n)out.push_back({0x8060606080606060ULL,0x8060606080606060ULL});
    auto top=panel(0);for(auto q:std::vector<Quad>{{upload24_config,0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}})top.push_back(q);
    out.push_back({tag(unsigned(top.size()),1,0,false),0xe});for(auto q:top)out.push_back(q);
    std::vector<u32> words;for(unsigned n=0;n<256;++n)words.push_back(pattern(n%16,n/16));const auto rgb=packed24(words);
    out.push_back({tag(1,0,2,false),0});out.push_back(rgb[0]);
    out.push_back({tag(47,0,2,false),0});for(unsigned n=1;n<48;++n)out.push_back(rgb[n]);
    const auto bottom=panel(1);out.push_back({tag(unsigned(bottom.size()),1,0,false),0xe});for(auto q:bottom)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
u32 sampled(unsigned u,unsigned v,unsigned col,unsigned row){
    const auto source=[&](unsigned x,unsigned y){const u32 p=row?pattern(x,y):0x80606060u;return col?expanded(p,col==1?64:128,row!=0):p;};
    if(!row)return source(u/16,v/16);
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned fu=(u+8)%16,fv=(v+8)%16;
    const auto edge=[](int p){return unsigned(std::clamp(p,0,15));};const u32 p[]={source(edge(x),edge(y)),source(edge(x+1),edge(y)),source(edge(x),edge(y+1)),source(edge(x+1),edge(y+1))};u32 c=0;
    for(unsigned sh=0;sh<32;sh+=8){const unsigned a=(((p[0]>>sh)&255)*(16-fu)+((p[1]>>sh)&255)*fu)/16,b=(((p[2]>>sh)&255)*(16-fu)+((p[3]>>sh)&255)*fu)/16;c|=((a*(16-fv)+b*fv)/16)<<sh;}return c;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff282018,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned col=0;col<3;++col){const unsigned left=4+20*col,top=4+30*row;if(x>=left&&x<left+16&&y>=top&&y<top+20){c=over(sampled(8*(2*(x-left)+1),32*(2*(y-top)+1)/5,col,row),c);z=100+100*row;}}
    if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    if(g.qwords()!=192||g.tags()!=7||g.packets()!=1||g.writes()!=74||g.ad_writes()!=71||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=15||g.primitives()!=8||g.pixel_writes()!=6017||g.depth_writes()!=6017||g.blended_pixels()!=1920||g.texture_samples()!=1920||g.image_qwords()!=112||g.uploaded_pixels()!=512||g.texture_uploads()!=2||g.texture_copies()||g.copied_texels()||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active()||g.upload_pending_bytes()||g.upload_pending_rgb())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(256,256);regs[5]=xyz(60,60,0xffffffff);regs[6]=view();regs[8]=5;regs[0x3b]=texa(128,true);
    regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x14]=0x60;regs[0x50]=upload24_config;regs[0x53]=0;regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<16&&y<16?pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
bool upload(GifGs& g,unsigned w,unsigned h,const std::vector<u32>& p){
    if(!ad(g,0x50,upload_config)||!ad(g,0x51,0)||!ad(g,0x52,w|(u64(h)<<32))||!ad(g,0x53,0))return false;
    for(unsigned at=0;at<p.size();){const unsigned n=std::min(64u,unsigned((p.size()-at+3)/4));if(!g.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){u64 q[2]={};for(unsigned t=0;t<4;++t){const u32 v=at<p.size()?p[at++]:0;q[t/2]|=u64(v)<<(32*(t%2));}if(!g.push(q[0],q[1]))return false;}}return true;
}
bool begin24(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h){return ad(g,0x50,upload24_config)&&ad(g,0x51,position(0,0,x,y))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,0);}
bool send24(GifGs& g,const std::vector<Quad>& p,unsigned chunk=64){for(unsigned at=0;at<p.size();){const unsigned n=std::min(chunk,unsigned(p.size())-at);if(!g.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){const auto q=p[at++];if(!g.push(q[0],q[1]))return false;}}return true;}

void point(GifGs& g,unsigned u=0,unsigned v=0,u32 z=100){ad(g,3,uv(u,v));ad(g,5,xyz(0,0,z));}
void setup(GifGs& g,u32 word=0x80402010){g.reset();upload(g,1,1,{word});ad(g,6,view());ad(g,0,0x110);ad(g,1,color(0x80808080));}
}
bool prepare_gif_image24_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_image24_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==192&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_image24_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_image24_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[420];if(g){std::snprintf(s,sizeof(s),"GIF IMAGE24 DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu blend=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),(unsigned long long)g->blended_pixels(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);std::snprintf(s,sizeof(s),"GIF IMAGE24 UPLOAD image=%llu texels=%llu uploads=%llu pending=%u rgb=%06x",(unsigned long long)g->image_qwords(),(unsigned long long)g->uploaded_pixels(),(unsigned long long)g->texture_uploads(),g->upload_pending_bytes(),g->upload_pending_rgb());emit(context,s);}bool ok=ready&&verify_gif_image24_smoke(c,*g,*d);emit(context,ok?"GIF IMAGE24 SMOKE PASS":"GIF IMAGE24 SMOKE FAIL");return ok;}
TestStats gif_image24_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    std::vector<u32> seed(4096);for(unsigned n=0;n<4096;++n)seed[n]=((n*37u&255)<<24)|0x665544;
    g->reset();upload(*g,64,64,seed);auto seeded=std::make_shared<GifGs>(*g);auto fresh=[&](){*g=*seeded;};
    auto words=[](unsigned count){std::vector<u32> p;for(unsigned n=0;n<count;++n)p.push_back((n*0x035791u+0x123456u)&0xffffff);return p;};
    auto reference=[&](const std::vector<u32>& p,unsigned x,unsigned y,unsigned w){auto v=seed;for(unsigned n=0;n<p.size();++n){const unsigned at=(y+n/w)*64+x+n%w;v[at]=(seed[at]&0xff000000u)|(p[n]&0xffffff);}return v;};
    auto equal=[](const GifGs& out,const std::vector<u32>& v){return std::equal(v.begin(),v.end(),out.texture().begin());};
    g->reset();check("Reset clears both RGB24 carry fields and all upload progress",!g->upload_pending_bytes()&&!g->upload_pending_rgb()&&!g->upload_active()&&!g->uploaded_pixels());
    bool fields=true;for(unsigned bit=0;bit<64;++bit){g->reset();g->push(tag(),0xe);auto before=state(*g);const bool ok=g->push(upload_config^(u64(1)<<bit),0x50);fields &= ok==(bit==56)&&(ok||state(*g)==before);}
    check("BITBLTBUF adds only selected destination PSMCT24 while base/stride/source fields remain strict",fields);
    bool bounds=true;for(auto r:std::vector<std::array<unsigned,4>>{{63,0,2,1},{0,63,1,2},{63,63,64,64}}){fresh();ad(*g,0x50,upload24_config);ad(*g,0x51,position(0,0,r[0],r[1]));ad(*g,0x52,r[2]|(u64(r[3])<<32));g->push(tag(),0xe);auto before=state(*g);bounds &= !g->push(0,0x53)&&state(*g)==before;}
    for(auto pos:{position(1,0,0,0),position(0,1,0,0),position(0,0,0,0,1),position(0,0,0,0,2)}){fresh();ad(*g,0x50,upload24_config);ad(*g,0x51,pos);ad(*g,0x52,1|(u64(1)<<32));g->push(tag(),0xe);auto before=state(*g);bounds &= !g->push(0,0x53)&&state(*g)==before;}
    check("RGB24 start preflights both bounds and zero source/direction fields before cursor effects",bounds);
    fresh();const auto p1=std::vector<u32>{0x123456};bool single=begin24(*g,63,63,1,1)&&g->push(tag(1,0,2),0)&&g->push(0xdeadbeefab123456ULL,~u64(0));
    check("One RGB24 texel consumes low RGB bytes, ignores tail padding and preserves destination alpha",single&&equal(*g,reference(p1,63,63,1))&&g->uploaded_pixels()==4097&&g->image_qwords()==1025&&g->texture_uploads()==2&&!g->upload_active()&&!g->upload_pending_bytes()&&!g->upload_pending_rgb());
    std::vector<u32> p256;for(unsigned n=0;n<256;++n)p256.push_back(n|(u32(255-n)<<8)|((n^0x5a)<<16));fresh();bool bytes=begin24(*g,0,0,64,4)&&send24(*g,packed24(p256));
    check("Every channel byte and all 256 destination alpha values retain exact independent RGB words",bytes&&equal(*g,reference(p256,0,0,64)));
    bool rectangles=true;for(unsigned w=1;w<=64;++w)for(unsigned h:{1u,3u,64u}){fresh();const auto p=words(w*h);rectangles &= begin24(*g,64-w,64-h,w,h)&&send24(*g,packed24(p))&&equal(*g,reference(p,64-w,64-h,w))&&g->uploaded_pixels()==4096+w*h&&g->image_qwords()==1024+(w*h*3+15)/16&&g->texture_uploads()==2&&!g->upload_active()&&!g->upload_pending_bytes()&&!g->upload_pending_rgb();}
    check("Every width 1..64 and selected heights uploads packed RGB rows without padding or edge wrap",rectangles);
    fresh();const auto full=words(4096);bool all=begin24(*g,0,0,64,64)&&send24(*g,packed24(full));
    check("Full-slot RGB24 uses 768 payload quadwords across twelve bounded IMAGE packets",all&&equal(*g,reference(full,0,0,64))&&g->image_qwords()==1792&&g->uploaded_pixels()==8192&&g->texture_uploads()==2);
    bool tails=true;for(unsigned count=1;count<=32;++count)for(unsigned pad:{0u,0x55u,0xffu}){fresh();const auto p=words(count);tails &= begin24(*g,0,0,count,1)&&send24(*g,packed24(p,pad))&&equal(*g,reference(p,0,0,count))&&!g->upload_active()&&!g->upload_pending_bytes();}
    check("All final-byte alignment residues ignore arbitrary padding without starting another texel",tails);
    fresh();const auto p19=words(19);const auto q19=packed24(p19);begin24(*g,0,0,19,1);bool carries=true;
    for(unsigned n=0;n<q19.size();++n){g->push(tag(1,0,2),0);g->push(q19[n][0],q19[n][1]);const unsigned consumed=std::min(16*(n+1),57u),done=consumed/3,partial=consumed%3;u32 rgb=0;for(unsigned k=0;k<partial;++k)rgb|=((p19[done]>>(8*k))&255)<<(8*k);std::vector<u32> prefix(p19.begin(),p19.begin()+done);carries &= equal(*g,reference(prefix,0,0,19))&&g->upload_pending_bytes()==partial&&g->upload_pending_rgb()==rgb&&g->uploaded_pixels()==4096+done&&g->upload_remaining()==(n+1==q19.size()?0:19-done);}
    check("One/two/zero-byte carry phases across separate IMAGE packets commit only complete texels",carries);
    fresh();begin24(*g,0,0,6,1);g->push(tag(2,0,2),0);g->push(0x0807060504030201ULL,0x100f0e0d0c0b0a09ULL);g->push(0x18aabbccdd001211ULL,~u64(0));
    check("RGB byte order crosses both 64-bit halves and 128-bit boundaries without endian casts",equal(*g,reference({0x030201,0x060504,0x090807,0x0c0b0a,0x0f0e0d,0x121110},0,0,6)));
    fresh();const auto p35=words(35);bool rows=begin24(*g,5,7,7,5)&&send24(*g,packed24(p35),1);
    check("Non-four-wide rows share a continuous RGB stream through row and tag boundaries",rows&&equal(*g,reference(p35,5,7,7))&&g->image_qwords()==1031);
    const auto p1088=words(1088),r1088=reference(p1088,0,0,64);const auto q1088=packed24(p1088);bool chunks=true;
    for(unsigned chunk=1;chunk<=64;++chunk){fresh();chunks &= begin24(*g,0,0,64,17)&&send24(*g,q1088,chunk)&&equal(*g,r1088)&&g->image_qwords()==1228&&g->uploaded_pixels()==5184&&!g->upload_active()&&!g->upload_pending_bytes()&&!g->upload_pending_rgb();}
    check("Every IMAGE chunk size 1..64 produces the same final RGB24 surface and upload counters",chunks);
    fresh();begin24(*g,0,0,6,1);g->push(tag(1,0,2),0);const auto q6=packed24(words(6));g->push(q6[0][0],q6[0][1]);auto before=state(*g);bool bounded=!g->push(tag(2,0,2),0)&&state(*g)==before&&g->push(tag(1,0,2),0)&&g->push(q6[1][0],q6[1][1]);
    check("Oversized continuation rejects with a partial texel intact and a corrected header retries",bounded&&equal(*g,reference(words(6),0,0,6))&&!g->upload_active());
    fresh();begin24(*g,0,0,19,1);g->push(tag(1,0,2),0);g->push(q19[0][0],q19[0][1]);bool busy=true;
    for(auto bad:std::vector<Quad>{{upload_config,0x50},{0,0x51},{1|(u64(1)<<32),0x52},{0,0x53},{2,0x53}}){g->push(tag(),0xe);before=state(*g);busy &= !g->push(bad[0],bad[1])&&state(*g)==before&&g->push(0,0xf);}
    check("Busy reconfiguration/copy rejection preserves RGB carry, committed prefix and parser",busy&&g->upload_pending_bytes()==1&&g->uploaded_pixels()==4101);
    bool cancelled=ad(*g,0x53,3);auto prefix=std::vector<u32>(p19.begin(),p19.begin()+5);cancelled &= equal(*g,reference(prefix,0,0,19))&&!g->upload_active()&&!g->upload_remaining()&&!g->upload_pending_bytes()&&!g->upload_pending_rgb()&&g->texture_uploads()==1;
    check("Cancel discards only incomplete carry and retains complete texels without completing an upload",cancelled);
    bool restart=upload(*g,1,1,{0x91623344});check("A subsequent PSMCT32 start cannot inherit discarded RGB24 carry",restart&&g->texture()[0]==0x91623344&&g->texture()[5]==seed[5]&&g->texture_uploads()==2&&!g->upload_pending_bytes());
    fresh();begin24(*g,0,0,19,1);g->push(tag(1,0,2),0);g->push(q19[0][0],q19[0][1]);ad(*g,6,view(0));ad(*g,0x3b,texa(231,true));bool unrelated=send24(*g,std::vector<Quad>(q19.begin()+1,q19.end()),1);
    check("TEX0/TEXA changes between RGB fragments never reinterpret upload format or pending bytes",unrelated&&equal(*g,reference(p19,0,0,19))&&g->registers()[0x3b]==texa(231,true));
    fresh();ad(*g,0,0x116);ad(*g,3,0);ad(*g,5,xyz(0,0));begin24(*g,0,0,1,1);bool pending=g->pending_vertices()==1;send24(*g,packed24({0x402010}));ad(*g,6,view());ad(*g,0x3b,texa(77));ad(*g,3,uv(16,16));ad(*g,5,xyz(1,1));
    check("IMAGE24 retains pending UV/geometry and the completing kick samples newly committed RGB",pending&&g->pixels()[0]==0x4d402010&&g->texture_samples()==1);
    setup(*g,0x9a665544);begin24(*g,0,0,1,1);send24(*g,packed24({0x402010}));ad(*g,6,view(0));point(*g);bool views=g->pixels()[0]==0x9a402010;ad(*g,6,view());ad(*g,0x3b,texa(67));point(*g);
    check("PSMCT32 sees preserved destination alpha while PSMCT24 supplies current TEXA alpha",views&&g->pixels()[0]==0x43402010&&g->texture()[0]==0x9a402010);
    fresh();ad(*g,0x50,upload24_config);ad(*g,0x51,0);ad(*g,0x52,1|(u64(1)<<32));g->push(tag(),0xe);before=state(*g);bool copy_strict=!g->push(2,0x53)&&state(*g)==before&&g->push(3,0x53);local_copy(*g,0,0,1,0,1,1);
    check("RGB24 upload support does not silently admit 24-bit local copies; raw32 copies remain exact",copy_strict&&g->texture()[1]==seed[0]&&g->texture_copies()==1);
    fresh();begin24(*g,0,0,19,1);g->push(tag(1,0,2),0);g->push(q19[0][0],q19[0][1]);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();reset &= !g->upload_pending_bytes()&&!g->upload_pending_rgb()&&!g->upload_active()&&!g->uploaded_pixels();
    check("CPU reset retains partial RGB bytes and GS reset clears both carry fields and storage",reset);
    fresh();begin24(*g,0,0,19,1);g->push(tag(1,0,2),0);g->push(q19[0][0],q19[0][1]);d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);put(c,data,tag(1,0,2),0);put(c,data+16,q19[1][0],q19[1][1]);put(c,data+32,tag(),0xe);put(c,data+48,u64(1)<<63,0x3b);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);before=state(*g);bool atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+48,8,texa());atomic &= c.write(GifDma::chcr_address,4,0x101)&&g->upload_pending_bytes()==2&&g->uploaded_pixels()==4106;
    check("Late normal DMA error restores preexisting partial RGB carry and committed words before retry",atomic);
    prepare_gif_image24_smoke(c,g,d);c.run(1000);check("Nested RGB24 guest verifies gray before-upload panels and colored after-upload panels independently",verify_gif_image24_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_image24_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_image24_smoke(c,*g,*d);}prepare_gif_image24_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_image24_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("RGB24 guest agrees under step/budgets 1..20 including zero/stopped work",budgets);
    prepare_gif_image24_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);bool negative=verify_gif_image24_smoke(c,*g,*d);auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[0]^=0x1000000;negative &= !verify_gif_image24_smoke(c,*g,*d);tex[0]^=0x1000000;ad(*g,0x50,upload_config);negative &= !verify_gif_image24_smoke(c,*g,*d);
    check("Nested late failure rolls back both uploads; verifier rejects preserved alpha and format damage",rollback&&negative);
    prepare_gif_texa_smoke(c,g,d);c.run(1000);check("Prior TEXA scene retains every surface/register and exact work counts",verify_gif_texa_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

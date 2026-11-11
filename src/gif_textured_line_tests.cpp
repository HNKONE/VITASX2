// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x4000,root=base+0x1400,last=root+0x100,sub2=root+0x300;
using Quad=std::array<u64,2>;
u64 xyz(unsigned x,unsigned y,u32 z=0){return u64(x*16)|(u64(y*16)<<16)|(u64(z)<<32);}
u64 uv(unsigned u,unsigned v){return u64(u)|(u64(v)<<16);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
u64 tex0(unsigned mode=1,bool tcc=true){return 128|(u64(1)<<14)|(u64(6)<<26)|(u64(6)<<30)|(u64(tcc)<<34)|(u64(mode)<<35);}
u64 bitblt(){return (u64(128)<<32)|(u64(1)<<48);}
u64 tag(unsigned loops=1,unsigned nr=1,unsigned format=0,bool eop=true){return loops|(eop ? 0x8000:0)|(u64(format)<<58)|(u64(nr)<<60);}
u64 dma_tag(unsigned id,unsigned count=0,u32 addr=0){return count|(u64(id)<<28)|(u64(addr)<<32);}
bool ad(GifGs& g,unsigned reg,u64 value){return g.push(tag(),0xe) && g.push(value,reg);}
bool kick(GifGs& g,unsigned x,unsigned y,u32 z=0,bool skip=false){return ad(g,skip ? 0xd:5,xyz(x,y,z));}
bool vertex(GifGs& g,unsigned x,unsigned y,unsigned u,unsigned v,u32 z=0,bool skip=false){return ad(g,3,uv(u,v)) && kick(g,x,y,z,skip);}
bool begin(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h){return ad(g,0x50,bitblt()) && ad(g,0x51,(u64(x)<<32)|(u64(y)<<48)) && ad(g,0x52,w|(u64(h)<<32)) && ad(g,0x53,0);}
bool image(GifGs& g,const std::vector<u32>& pixels){
    unsigned at=0;
    while(at<pixels.size()){
        const unsigned count=std::min(64u,unsigned((pixels.size()-at+3)/4));if(!g.push(tag(count,0,2),0))return false;
        for(unsigned n=0;n<count;++n){u64 lo=0,hi=0;for(unsigned k=0;k<4;++k){const u32 p=at<pixels.size() ? pixels[at++]:0xdeadbeef; (k<2 ? lo:hi)|=u64(p)<<(32*(k&1));}if(!g.push(lo,hi))return false;}
    }return true;
}
bool upload(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h,const std::vector<u32>& p){return p.size()==w*h && begin(g,x,y,w,h) && image(g,p);}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 x=0;c.read(from+n*8,8,x);c.write(to+n*8,8,x);}}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.reglist_writes(),g.pre_updates(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.blended_pixels(),g.depth_writes(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining()};
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    for(auto x:g.depth())v.push_back(x);
    for(auto x:g.texture())v.push_back(x);
    return v;
}
std::vector<u64> full(const Cpu& c,const GifGs& g,const GifDma& d){
    auto v=state(g);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),c.instructions,u64(c.stop),u64(c.delay_slot),u64(c.fault_pc),u64(c.fault_address),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),u64(d.control()),u64(d.status()),u64(d.chcr()),u64(d.madr()),u64(d.qwc()),u64(d.tadr()),u64(d.asr0()),u64(d.asr1()),u64(d.stack_depth()),u64(d.peak_depth()),d.chains(),d.tags(),d.transfers(),d.qwords()})v.push_back(x);
    for(auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;
}
u32 pattern(unsigned u,unsigned v){return 0x80000000u|(16+15*u)|((16+15*v)<<8)|((((u/2+v/2)&1) ? 224u:48u)<<16);}
u32 encoded(unsigned u,unsigned v){return (((u+v)&1 ? 128u:64u)<<24)|u|(v<<8)|((u^v)<<16);}
std::vector<u32> tile(){std::vector<u32> p;for(unsigned v=0;v<16;++v)for(unsigned u=0;u<16;++u)p.push_back(pattern(u,v));return p;}
std::vector<u32> surface(){std::vector<u32> p;for(unsigned v=0;v<64;++v)for(unsigned u=0;u<64;++u)p.push_back(encoded(u,v));return p;}
u64 clamp_config(unsigned um,unsigned vm,unsigned minu=0,unsigned maxu=0,unsigned minv=0,unsigned maxv=0){return um|(u64(vm)<<2)|(u64(minu)<<4)|(u64(maxu)<<14)|(u64(minv)<<24)|(u64(maxv)<<34);}
u64 atlas_clamp(){return clamp_config(2,2,0,15,0,15);}
int down(int value){return value>=0 ? value/16:-((-value+15)/16);}
u32 blend4(u32 a,u32 b,u32 c,u32 d,unsigned fu,unsigned fv){u32 out=0;for(unsigned sh=0;sh<32;sh+=8){const int aa=(a>>sh)&255,bb=(b>>sh)&255,cc=(c>>sh)&255,dd=(d>>sh)&255;
    const int top=aa+down((bb-aa)*int(fu)),bottom=cc+down((dd-cc)*int(fu));out|=u32(top+down((bottom-top)*int(fv)))<<sh;}return out;}
unsigned address(int c,unsigned mode,unsigned lo,unsigned hi){if(mode==1)return c<0 ? 0:c>63 ? 63:unsigned(c);if(mode==2)return c<int(lo) ? lo:c>int(hi) ? hi:unsigned(c);
    const unsigned n=unsigned((c%64+64)%64);if(!mode)return n;unsigned out=0;for(unsigned bit=0;bit<6;++bit)if((hi>>bit)&1 || (((lo>>bit)&1) && ((n>>bit)&1)))out+=1u<<bit;return out;}
u32 sample_ref(unsigned u,unsigned v,bool linear=false,u64 cfg=5){const auto at=[&](int x,int y){return encoded(address(x,unsigned(cfg&3),unsigned((cfg>>4)&1023),unsigned((cfg>>14)&1023)),address(y,unsigned((cfg>>2)&3),unsigned((cfg>>24)&1023),unsigned((cfg>>34)&1023)));};
    if(!linear)return at(int(u/16),int(v/16));
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;return blend4(at(x,y),at(x+1,y),at(x,y+1),at(x+1,y+1),(u+8)%16,(v+8)%16);}
u32 shade_ref(u32 t,u32 c,unsigned mode,bool tcc){const unsigned a=c>>24,ta=t>>24,alphas[]={std::min(255u,a*ta/128),ta,std::min(255u,a+ta),ta};u32 out=(tcc ? alphas[mode]:a)<<24;
    for(unsigned sh=0;sh<24;sh+=8){const unsigned tex=(t>>sh)&255,m=tex*((c>>sh)&255)/128,channels[]={std::min(255u,m),tex,std::min(255u,m+a),std::min(255u,m+a)};out|=channels[mode]<<sh;}return out;}
u32 filtered_pattern(unsigned u,unsigned v){const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned f=(u+8)%16,h=(v+8)%16;
    const unsigned x0=unsigned(std::clamp(x,0,15)),x1=unsigned(std::clamp(x+1,0,15)),y0=unsigned(std::clamp(y,0,15)),y1=unsigned(std::clamp(y+1,0,15));
    const unsigned r=16+15*x0+15*(x1-x0)*f/16,g=16+15*y0+15*(y1-y0)*h/16;
    const auto blue=[](unsigned a,unsigned b){return ((a/2+b/2)&1) ? 224u:48u;};const unsigned top=(blue(x0,y0)*(16-f)+blue(x1,y0)*f)/16,bottom=(blue(x0,y1)*(16-f)+blue(x1,y1)*f)/16;
    return 0x80000000u|r|(g<<8)|(((top*(16-h)+bottom*h)/16)<<16);
}
struct Vtx{unsigned x,y,u,v;u32 rgba,z;};
const Vtx path[]={{34,32,8,8,0x40804080,400},{58,32,248,8,0x40808040,400},{58,40,248,88,0x40408040,400},{34,40,8,88,0x40404080,400},{34,48,8,168,0x40804080,400},{58,48,248,168,0x40808040,400},{58,56,248,248,0x40408040,400},{34,56,8,248,0x40404080,400}};
const Vtx unit_path[]={{4,4,7,13,0x80604020,100},{12,4,245,13,0xc0e0a080,200},{12,12,245,251,0x4080e060,300},{4,12,7,251,0x808040e0,400}};
bool send(GifGs& g,const Vtx& v,bool skip=false){return ad(g,1,color(v.rgba)) && vertex(g,v.x,v.y,v.u,v.v,v.z,skip);}
bool setup(GifGs& g,unsigned prim=0x111,bool linear=false,unsigned mode=1,bool tcc=true){g.reset();return upload(g,0,0,64,64,surface()) && ad(g,0,prim) && ad(g,6,tex0(mode,tcc)) && ad(g,0x14,linear ? 0x60:0) && ad(g,0x47,0x30000) && ad(g,0x4e,2);}
u32 mix_color(u32 a,u32 b,unsigned n,unsigned length){u32 out=0;for(unsigned sh=0;sh<32;sh+=8)out|=(((length-n)*((a>>sh)&255)+n*((b>>sh)&255))/length)<<sh;return out;}
std::array<u32,2> reference(unsigned x,unsigned y){u32 out=0xff282018,z=0;
    if(x>=6 && x<=20 && y>=6 && y<=20 && !(x&1) && !(y&1)){out=pattern(x-6,y-6);z=100;}
    if(x>=34 && x<=48 && y>=6 && y<=20 && !(x&1) && !(y&1)){out=filtered_pattern((x-34)*16+12,(y-6)*16+12);z=200;}
    if(x>=6 && x<30 && y>=32 && y<=52 && !(y%4)){const unsigned r=(y-32)/4,u=(8+32*(x-6)/3)/16;out=pattern(u,2*r);z=300;}
    int segment=-1;unsigned n=0,len=0;
    if(y==32 && x>=34 && x<58){segment=0;n=x-34;len=24;}
    else if(x==58 && y>=32 && y<40){segment=1;n=y-32;len=8;}
    else if(y==40 && x>34 && x<=58){segment=2;n=58-x;len=24;}
    else if(x==34 && y>=40 && y<48){segment=3;n=y-40;len=8;}
    else if(y==48 && x>=34 && x<58){segment=4;n=x-34;len=24;}
    else if(x==58 && y>=48 && y<56){segment=5;n=y-48;len=8;}
    else if(y==56 && x>34 && x<=58){segment=6;n=58-x;len=24;}
    if(segment>=0){const auto& a=path[unsigned(segment)];const auto& b=path[unsigned(segment)+1];const unsigned u=a.u==b.u ? a.u:a.u<b.u ? a.u+10*n:a.u-10*n,v=a.v==b.v ? a.v:a.v+10*n;
        const u32 t=filtered_pattern(u,v);const u32 rgba=mix_color(a.rgba,b.rgba,n,len);out=0x40000000u;
        const unsigned bg[]={24,32,40};for(unsigned sh=0;sh<24;sh+=8){const unsigned src=((t>>sh)&255)*((rgba>>sh)&255)/128;out|=((src+bg[sh/8])/2)<<sh;}z=400;
    }
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{atlas_clamp(),8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    const auto p=tile();out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});
    std::vector<Quad> draws={{0x70000,0x47}};
    const auto state=[&](u64 tex,u64 filter,u64 prim,u32 rgba){draws.push_back({tex,6});draws.push_back({filter,0x14});draws.push_back({prim,0});draws.push_back({color(rgba),1});};
    const auto v=[&](unsigned x,unsigned y,unsigned u,unsigned vv,u32 z){draws.push_back({uv(u,vv),3});draws.push_back({xyz(x,y,z),5});};
    for(unsigned row=0;row<2;++row){state(tex0(),row ? 0x60:0,0x110,0x80808080);for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)v((row ? 34:6)+2*x,6+2*y,32*x+(row ? 12:8),32*y+(row ? 12:8),row ? 200:100);}
    state(tex0(),0,0x111,0x80808080);for(unsigned row=0;row<6;++row){v(6,32+4*row,8,32*row+8,300);v(30,32+4*row,264,32*row+8,300);}
    draws.push_back({tex0(0,false),6});draws.push_back({0x60,0x14});draws.push_back({0x15a,0});for(const auto& p:path){draws.push_back({color(p.rgba),1});v(p.x,p.y,p.u,p.v,p.z);}
    for(unsigned at=0;at<draws.size();){const unsigned count=std::min(64u,unsigned(draws.size())-at);out.push_back({tag(count,1,0,false),0xe});for(unsigned n=0;n<count;++n)out.push_back(draws[at+n]);at+=count;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=414 || g.tags()!=8 || g.packets()!=1 || g.writes()!=343 || g.ad_writes()!=340 || g.reglist_writes()!=3 || g.image_qwords()!=64 || g.uploaded_pixels()!=256 || g.texture_uploads()!=1 || g.texture_samples()!=392
        || g.vertices()!=151 || g.primitives()!=143 || g.skipped_primitives() || g.pixel_writes()!=4489 || g.depth_writes()!=4489 || g.blended_pixels()!=120
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(8,248) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0(0,false) || g.registers()[8]!=atlas_clamp() || g.registers()[0x14]!=0x60
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(x<16 && y<16 ? pattern(x,y):0))return false;}
    return true;
}
const Vtx first_line={16,16,7,13,0x80604020,0xffffffff};
Vtx last_line(int dx=8,int dy=0){return {unsigned(16+dx),unsigned(16+dy),245,251,0xc0e0a080,0x80000000};}
bool line_target(const GifGs& g,int dx=8,int dy=0,bool linear=false,bool iip=false,unsigned mode=1,bool tcc=true){
    const unsigned minor[]={0,0,1,1,2,2,2,3};std::vector<u32> pixels(4096,0xff000000),depth(4096,0);const auto last=last_line(dx,dy);
    for(unsigned n=0;n<8;++n){const unsigned ax=unsigned(dx<0 ? -dx:dx),ay=unsigned(dy<0 ? -dy:dy);
        const int x=16+(dx<0 ? -1:1)*int(!ax ? 0:ax==8 ? n:minor[n]),y=16+(dy<0 ? -1:1)*int(!ay ? 0:ay==8 ? n:minor[n]);
        const unsigned u=((8-n)*7+n*245)/8,v=((8-n)*13+n*251)/8;
        pixels[unsigned(y)*64+unsigned(x)]=shade_ref(sample_ref(u,v,linear),iip ? mix_color(first_line.rgba,last.rgba,n,8):last.rgba,mode,tcc);
        depth[unsigned(y)*64+unsigned(x)]=u32((u64(8-n)*first_line.z+u64(n)*last.z)/8);
    }
    return std::equal(pixels.begin(),pixels.end(),g.pixels().begin()) && std::equal(depth.begin(),depth.end(),g.depth().begin()) && g.texture_samples()==8 && g.pixel_writes()==8 && g.depth_writes()==8;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_textured_line_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=414)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_textured_line_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==414 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_textured_line_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_textured_line_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF TEXLINE DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF TEXLINE GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF TEXLINE UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_textured_line_smoke(c,*g,*d);emit(context,ok ? "GIF TEXLINE SMOKE PASS":"GIF TEXLINE SMOKE FAIL");return ok;
}
TestStats gif_textured_line_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    bool modes=true;for(unsigned kind=0;kind<3;++kind)for(unsigned iip:{0u,8u})for(unsigned abe:{0u,64u}){if(!kind && iip)continue;for(unsigned wire=0;wire<4;++wire){g->reset();const u64 prim=0x110|kind|iip|abe;
        if(!wire)modes &= ad(*g,0,prim);else if(wire==1)modes &= g->push(tag(),0) && g->push(prim,0);else if(wire==2)modes &= g->push(tag(1,1,1),0) && g->push(prim,~u64(0));else modes &= g->push(tag()|(u64(1)<<46)|(prim<<47),0xf) && g->push(0,0);
        modes &= g->registers()[0]==prim;
    }}
    check("Textured point/list-line/line-strip PRIM flags accept A+D/PACKED/REGLIST/PRE with optional line IIP/ABE",modes);
    bool strict=true;for(u64 bad:{u64(0x10),u64(0x11),u64(0x12),u64(0x100),u64(0x101),u64(0x102),u64(0x118),u64(0x130),u64(0x191),u64(0x312),u64(0x511),u64(0x117)}){g->reset();g->push(tag(),0xe);const auto before=state(*g);strict &= !g->push(bad,0) && state(*g)==before && g->push(0x111,0);}
    check("STQ, IIP point, missing TME, fog/AA/context/FIX and reserved textured kinds remain rejected",strict);
    bool wires=true;for(bool linear:{false,true})for(unsigned wire=0;wire<3;++wire){setup(*g,0x110,linear);if(!wire)wires &= vertex(*g,6,7,17,31,0x89abcdef);else if(wire==1)wires &= g->push(tag(1,2,0),0x53) && g->push(17|(u64(31)<<32),0) && g->push(96|(u64(112)<<32),0x89abcdef);else wires &= g->push(tag(1,2,1),0x53) && g->push(uv(17,31),xyz(6,7,0x89abcdef));
        wires &= g->pixels()[7*64+6]==sample_ref(17,31,linear) && g->depth()[7*64+6]==0x89abcdef && g->texture_samples()==1 && g->vertices()==1 && g->primitives()==1 && !g->pending_vertices();}
    check("A+D/PACKED/REGLIST points use current fractional UV directly and write their own full-width Z",wires);
    bool points=true;for(bool linear:{false,true})for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm){setup(*g,0x110,linear);const u64 cfg=clamp_config(um,vm,12,43,21,53);ad(*g,8,cfg);
        for(unsigned raw:{0u,1u,7u,8u,15u,16u,17u,1007u,1008u,1015u,1016u,1023u,1024u,16383u})points &= vertex(*g,3,5,raw,16383-raw,123) && g->pixels()[5*64+3]==sample_ref(raw,16383-raw,linear,cfg);
        points &= g->texture_samples()==14 && !g->pending_vertices();}
    check("Points cover all address/filter modes at fractional, negative-neighbor and full fourteen-bit UV edges",points);
    bool point_shaders=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true})for(bool linear:{false,true}){setup(*g,0x110,linear,mode,tcc);ad(*g,1,color(0x602080c0));vertex(*g,3,5,71,91,321);point_shaders &= g->pixels()[5*64+3]==shade_ref(sample_ref(71,91,linear),0x602080c0,mode,tcc);}
    check("Current point RGBA/UV reaches all four TFX/TCC combinations before fragment stages",point_shaders);
    const int directions[][2]={{8,0},{8,3},{8,8},{3,8},{0,8},{-3,8},{-8,8},{-8,3},{-8,0},{-8,-3},{-8,-8},{-3,-8},{0,-8},{3,-8},{8,-8},{8,-3}};
    bool octants=true;for(const auto& dir:directions)for(bool linear:{false,true})for(bool iip:{false,true}){setup(*g,0x111|(iip ? 8:0),linear,iip ? 0:1);send(*g,first_line);send(*g,last_line(dir[0],dir[1]));octants &= line_target(*g,dir[0],dir[1],linear,iip,iip ? 0:1) && !g->pending_vertices() && g->primitives()==1;}
    check("Textured lines in sixteen directions match literal DDA positions with independent UV/color/Z formulas",octants);
    bool shaders=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true})for(bool linear:{false,true})for(bool iip:{false,true}){setup(*g,0x111|(iip ? 8:0),linear,mode,tcc);send(*g,first_line);send(*g,last_line());shaders &= line_target(*g,8,0,linear,iip,mode,tcc);}
    check("Line flat/IIP RGBA and affine UV combine correctly with the full TFX/TCC/filter matrix",shaders);
    for(unsigned axis=0;axis<2;++axis){setup(*g);ad(*g,8,0);bool phases=true;
        for(unsigned integral:{0u,63u,1022u})for(unsigned a=0;a<16;++a)for(unsigned b=0;b<16;++b)for(unsigned len:{1u,3u,7u,63u})for(bool reverse_xy:{false,true})for(bool reverse_uv:{false,true}){
            unsigned u0=16*integral+a,u1=16*(integral+1)+b;if(reverse_uv)std::swap(u0,u1);const unsigned p0=reverse_xy ? len:0,p1=reverse_xy ? 0:len;
            phases &= vertex(*g,axis ? 0:p0,axis ? p0:0,axis ? 15:u0,axis ? u0:15) && vertex(*g,axis ? 0:p1,axis ? p1:0,axis ? 15:u1,axis ? u1:15);
            for(unsigned n=0;n<len;++n){const unsigned p=reverse_xy ? len-n:n,t=((len-n)*u0+n*u1)/len/16;phases &= g->pixels()[axis ? p*64:p]==encoded(axis ? 0:t%64,axis ? t%64:0);}
        }
        check(axis ? "V line interpolation exhausts endpoint fractions, scales and independent XY/UV reversals":"U line interpolation exhausts endpoint fractions, scales and independent XY/UV reversals",phases && g->texture_samples()==227328);
    }
    bool strips=true;auto list=std::make_shared<GifGs>();for(bool linear:{false,true})for(bool iip:{false,true}){setup(*g,0x112|(iip ? 8:0),linear,iip ? 0:1);for(const auto& v:unit_path)send(*g,v);setup(*list,0x111|(iip ? 8:0),linear,iip ? 0:1);for(unsigned n=0;n<3;++n){send(*list,unit_path[n]);send(*list,unit_path[n+1]);}
        strips &= g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==24 && g->texture_samples()==list->texture_samples() && g->pending_vertices()==1 && g->primitives()==3;}
    check("Line strips carry endpoint UV/color/Z and match independent line lists under both filters/IIP",strips);
    setup(*g,0x11a,true,0);for(unsigned n=0;n<4;++n)send(*g,unit_path[n],n==1);setup(*list,0x119,true,0);for(unsigned n=1;n<3;++n){send(*list,unit_path[n]);send(*list,unit_path[n+1]);}
    check("ADC-suppressed line-strip segments still advance fractional endpoint UV before visible continuation",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==16 && g->skipped_primitives()==1 && g->primitives()==3);
    setup(*g,0x112,true);auto odd=unit_path[0];odd.u=16383;odd.v=777;send(*g,odd);send(*g,unit_path[0]);send(*g,unit_path[1]);setup(*list,0x111,true);send(*list,unit_path[0]);send(*list,unit_path[1]);
    check("Zero-length line-strip segments update UV instead of leaking the discarded endpoint",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==8 && g->primitives()==2);
    setup(*g,0x112,true);odd=unit_path[0];odd.x=100;odd.y=100;send(*g,odd);auto next=odd;next.x=108;next.u=245;send(*g,next);auto end=unit_path[2];end.x=32;end.y=32;send(*g,end);setup(*list,0x111,true);send(*list,next);send(*list,end);
    check("Off-target line-strip segments advance the original UV before a clipped visible continuation",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==list->texture_samples() && g->texture_samples()>0);
    bool clipping=true;for(bool linear:{false,true})for(bool reverse:{false,true}){setup(*g,0x111,linear);ad(*g,0x18,u64(4*16)|(u64(4*16)<<32));ad(*g,0x40,u64(2)|(u64(5)<<16)|(u64(4)<<32)|(u64(4)<<48));
        vertex(*g,reverse ? 20:0,8,reverse ? 323:3,13,99);vertex(*g,reverse ? 0:20,8,reverse ? 3:323,13,99);
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const bool inside=y==4 && x>=2 && x<=5;clipping &= g->pixels()[y*64+x]==(inside ? sample_ref(16*(x+4)+3,13,linear):0xff000000u) && g->depth()[y*64+x]==(inside ? 99u:0u);}
        clipping &= g->texture_samples()==4;
    }
    check("Line clipping/XYOFFSET preserve UV from original endpoints in both directed/filter cases",clipping);
    setup(*g,0x110);ad(*g,0x40,u64(3)|(u64(3)<<16)|(u64(5)<<32)|(u64(5)<<48));vertex(*g,2,5,0,0);vertex(*g,3,5,17,31);vertex(*g,4,5,16383,16383);auto skipped=unit_path[0];skipped.x=3;skipped.y=5;send(*g,skipped,true);
    check("Point scissor and XYZ3 suppression leave current UV/coordinates latched without sampling",g->texture_samples()==1 && g->pixel_writes()==1 && g->skipped_primitives()==1 && g->vertices()==4 && !g->pending_vertices());
    setup(*g);send(*g,first_line);ad(*g,0x14,0x60);g->push(tag(),0xe);auto before=state(*g);bool retry=!g->push(uv(245,251)|(u64(1)<<14),3) && state(*g)==before && g->push(uv(245,251),3);ad(*g,1,color(last_line().rgba));kick(*g,24,16,last_line().z);
    check("Rejected UV and filter changes retain the first line endpoint before a corrected completing kick",retry && line_target(*g,8,0,true));
    setup(*g);send(*g,first_line);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;send(*g,last_line());reset &= line_target(*g);g->reset();
    check("CPU reset retains pending line UV; GS reset clears assembly/filter/texture work",reset && !g->pending_vertices() && !g->texture_samples() && !g->registers()[0x14]);
    setup(*g);send(*g,first_line);ad(*g,0,0x111);send(*g,last_line());
    check("PRIM restarts line assembly so new UV cannot finish a stale endpoint",g->pending_vertices()==1 && !g->primitives() && !g->texture_samples());
    bool alpha=true;for(unsigned fail=0;fail<4;++fail){setup(*g,0x119,false,1,false);ad(*g,0x47,0x30000|1|(5<<1)|(128<<4)|(fail<<12));auto a=first_line,b=last_line();a.u=b.u=520;a.v=b.v=264;a.rgba=0x00808080;b.rgba=0xff808080;send(*g,a);send(*g,b);unsigned cw=0,zw=0;
        for(unsigned n=0;n<8;++n){const unsigned aa=255*n/8;const bool pass=aa>=128,wc=pass || fail==1 || fail==3,wz=pass || fail==2;cw+=wc;zw+=wz;const u32 src=(encoded(32,16)&0xffffffu)|(aa<<24);
            alpha &= g->pixels()[16*64+16+n]==(!wc ? 0xff000000u:!pass && fail==3 ? src|0xff000000u:src) && g->depth()[16*64+16+n]==(wz ? u32((u64(8-n)*a.z+u64(n)*b.z)/8):0u);}
        alpha &= g->texture_samples()==8 && g->pixel_writes()==cw && g->depth_writes()==zw;
    }
    check("Textured IIP lines apply ATST/AFAIL independently to color and affine depth",alpha);
    setup(*g,0x159,false,1,false);ad(*g,0x49,1);ad(*g,0x4a,1);auto a=first_line,b=last_line();a.u=b.u=520;a.v=b.v=264;a.rgba=0x00808080;b.rgba=0xff808080;send(*g,a);send(*g,b);bool pabe=true;
    for(unsigned n=0;n<8;++n){const unsigned aa=255*n/8;u32 out=(aa|128)<<24;for(unsigned sh=0;sh<24;sh+=8){const unsigned c=(encoded(32,16)>>sh)&255;out|=(aa>=128 ? c*aa/128:c)<<sh;}pabe &= g->pixels()[16*64+16+n]==out;}
    check("Line PABE gates on interpolated alpha before FBA; accepted RGB blending uses that same alpha",pabe && g->blended_pixels()==3 && g->pixel_writes()==8);
    bool gates=true;for(unsigned prim:{0x110u,0x111u})for(unsigned test:{0x10000u,0x34000u}){setup(*g,prim);ad(*g,0x47,test);if(prim==0x110)send(*g,first_line);else{send(*g,first_line);send(*g,last_line());}gates &= g->texture_samples()==(prim==0x110 ? 1u:8u) && !g->pixel_writes() && !g->depth_writes();}
    check("Points/lines honor rejecting depth and destination-alpha tests after texture sampling",gates);
    setup(*g,0x110);ad(*g,1,(u64(0x7fc00000)<<32)|0x80808080);vertex(*g,2,3,17,31,123);
    check("FST point sampling ignores retained Q payload bits without changing them",g->pixels()[3*64+2]==sample_ref(17,31) && (g->registers()[1]>>32)==0x7fc00000);
    g->reset();ad(*g,0,0x110);ad(*g,0x50,bitblt());ad(*g,0x51,0);ad(*g,0x52,4|(u64(2)<<32));ad(*g,0x53,0);image(*g,{0x40404040,0xc0c0c0c0,3,4});ad(*g,0x14,0x60);vertex(*g,2,3,16,8);ad(*g,0,0x111);vertex(*g,4,4,16,8);vertex(*g,8,4,16,8);image(*g,{5,6,7,8});
    check("Textured points and lines see live IMAGE prefixes without advancing or losing the upload cursor",g->pixels()[3*64+2]==0x80808080 && g->pixels()[4*64+4]==0x80808080 && g->texture()[67]==8 && g->texture_uploads()==1 && g->texture_samples()==5);
    bool bypass=true;for(unsigned prim:{0u,1u}){g->reset();ad(*g,0,prim);ad(*g,0x14,0x60);ad(*g,1,color(0x12345678));vertex(*g,0,0,16383,16383);if(prim)vertex(*g,8,0,0,0);bypass &= g->pixels()[0]==0x12345678 && !g->texture_samples();}
    check("TME-off point/line paths retain raw RGBA and bypass the active texture filter",bypass);
    setup(*g,0x110);g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(17,31),1) && state(*g)==before && g->push(uv(17,31),xyz(2,3,123));
    check("REGLIST preflight prevents an immediate textured point until both values validate",atomic && g->pixels()[3*64+2]==sample_ref(17,31) && g->texture_samples()==1);
    setup(*g);send(*g,first_line);ad(*g,1,color(last_line().rgba));g->push(tag(1,2,1),0x53);before=state(*g);atomic=!g->push(uv(245,251),1) && state(*g)==before && g->push(uv(245,251),xyz(24,16,last_line().z));
    check("REGLIST preflight retains pending line UV before a corrected endpoint",atomic && line_target(*g));
    setup(*g);c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);send(*g,first_line);ad(*g,1,color(last_line().rgba));put(c,data,tag(3),0xe);put(c,data+16,uv(245,251),3);put(c,data+32,xyz(24,16,last_line().z),5);put(c,data+48,0x20,0x14);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+48,8,0);
    check("Late DMA failure restores pending line UV, sampled targets and counters; retry commits once",atomic && c.write(GifDma::chcr_address,4,0x101) && line_target(*g));
    prepare_gif_textured_line_smoke(c,g,d);c.run(1000);check("Nested point/line-list/IIP-strip guest matches independent complete color/Z/texture and work counts",verify_gif_textured_line_smoke(c,*g,*d));
    prepare_gif_textured_line_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested failure rolls back upload and every new primitive kind; retry matches the scene",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_textured_line_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_textured_line_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_textured_line_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_textured_line_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Point/line guest matches step/budgets 1..20 and preserves zero/stopped device work",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_textured_line_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_textured_line_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_textured_line_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_textured_line_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[32*64+34]^=1;negative &= !verify_gif_textured_line_smoke(c,*g,*d);pix[32*64+34]^=1;auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[32*64+34]^=1;negative &= !verify_gif_textured_line_smoke(c,*g,*d);z[32*64+34]^=1;
    prepare_gif_textured_line_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_textured_line_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, modified guest data, unseen texture and visible color/Z",negative);
    prepare_gif_textured_triangle_smoke(c,g,d);c.run(1000);check("Prior textured list/strip/fan triangle guest retains all surfaces, hashes and exact counters",verify_gif_textured_triangle_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

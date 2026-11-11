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
    const int t=aa+down((bb-aa)*int(fu)),b=cc+down((dd-cc)*int(fu));out|=u32(t+down((b-t)*int(fv)))<<sh;}return out;}
unsigned address(int c,unsigned mode,unsigned lo,unsigned hi){if(mode==1)return c<0 ? 0:c>63 ? 63:unsigned(c);if(mode==2)return c<int(lo) ? lo:c>int(hi) ? hi:unsigned(c);
    const unsigned n=unsigned((c%64+64)%64);if(!mode)return n;unsigned out=0;for(unsigned bit=0;bit<6;++bit)if((hi>>bit)&1 || (((lo>>bit)&1) && ((n>>bit)&1)))out+=1u<<bit;return out;}
u32 sample_ref(unsigned u,unsigned v,bool linear=false,u64 cfg=5){const auto at=[&](int x,int y){return encoded(address(x,unsigned(cfg&3),unsigned((cfg>>4)&1023),unsigned((cfg>>14)&1023)),address(y,unsigned((cfg>>2)&3),unsigned((cfg>>24)&1023),unsigned((cfg>>34)&1023)));};
    if(!linear)return at(int(u/16),int(v/16));
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;return blend4(at(x,y),at(x+1,y),at(x,y+1),at(x+1,y+1),(u+8)%16,(v+8)%16);}
u32 filtered_pattern(unsigned u,unsigned v){const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned f=(u+8)%16,h=(v+8)%16;
    const unsigned x0=unsigned(std::clamp(x,0,15)),x1=unsigned(std::clamp(x+1,0,15)),y0=unsigned(std::clamp(y,0,15)),y1=unsigned(std::clamp(y+1,0,15));
    const unsigned r=16+15*x0+15*(x1-x0)*f/16,g=16+15*y0+15*(y1-y0)*h/16;
    const auto blue=[](unsigned a,unsigned b){return ((a/2+b/2)&1) ? 224u:48u;};
    const unsigned top=(blue(x0,y0)*(16-f)+blue(x1,y0)*f)/16,bottom=(blue(x0,y1)*(16-f)+blue(x1,y1)*f)/16;
    return 0x80000000u|r|(g<<8)|(((top*(16-h)+bottom*h)/16)<<16);
}
std::array<u32,2> reference(unsigned x,unsigned y){u32 out=0xff282018,z=0;
    if(((x>=6 && x<30) || (x>=34 && x<58)) && ((y>=4 && y<24) || (y>=32 && y<52))){
        const bool right=x>=34,bottom=y>=32;const unsigned i=x-(right ? 34:6),j=y-(bottom ? 32:4);
        const unsigned u=bottom && !right ? 16*(47-2*i)/3:16*(2*i+1)/3,v=32*(2*j+1)/5;
        if(!right)out=pattern(u/16,v/16);
        else if(!bottom){const u32 t=filtered_pattern(u,v);const unsigned r=(128*48-64*(2*i+1))/48,g=(64*48+64*(2*i+1))/48,b=(128*40-64*(2*j+1))/40;
            out=0x80000000u|(((t&255)*r/128))|((((t>>8)&255)*g/128)<<8)|((((t>>16)&255)*b/128)<<16);
        }else{const u32 t=filtered_pattern(u,v);out=0x40000000u|(((t&255)+24)/2)|(((((t>>8)&255)+32)/2)<<8)|(((((t>>16)&255)+40)/2)<<16);}
        z=bottom ? (right ? 400:300):(right ? 200:100);
    }
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> setup={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{atlas_clamp(),8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(setup.size()),1,0,false),0xe}};for(auto q:setup)out.push_back(q);
    const auto p=tile();out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});
    std::vector<Quad> draws={{0x70000,0x47}};
    const auto state=[&](u64 tex,u64 filter,u64 prim,u32 rgba){draws.push_back({tex,6});draws.push_back({filter,0x14});draws.push_back({prim,0});draws.push_back({color(rgba),1});};
    const auto v=[&](unsigned x,unsigned y,unsigned u,unsigned vv,u32 z){draws.push_back({uv(u,vv),3});draws.push_back({xyz(x,y,z),5});};
    state(tex0(),0,0x113,0x80808080);v(6,4,0,0,100);v(30,4,256,0,100);v(6,24,0,256,100);v(30,4,256,0,100);v(30,24,256,256,100);v(6,24,0,256,100);
    draws.push_back({tex0(0),6});draws.push_back({0x60,0x14});draws.push_back({0x11b,0});
    const unsigned pts[][4]={{34,4,0,0},{58,4,256,0},{34,24,0,256},{58,4,256,0},{58,24,256,256},{34,24,0,256}};
    const u32 cols[]={0x80804080,0x80808040,0x80404080,0x80808040,0x80408040,0x80404080};
    for(unsigned n=0;n<6;++n){draws.push_back({color(cols[n]),1});v(pts[n][0],pts[n][1],pts[n][2],pts[n][3],200);}
    state(tex0(),0,0x114,0x80808080);v(6,32,256,0,300);v(6,52,256,256,300);v(30,32,0,0,300);v(30,52,0,256,300);
    state(tex0(1,false),0x60,0x155,0x40000000);v(46,42,128,128,400);v(34,32,0,0,400);v(58,32,256,0,400);v(58,52,256,256,400);v(34,52,0,256,400);v(34,32,0,0,400);
    for(unsigned at=0;at<draws.size();){const unsigned count=std::min(at ? 64u:32u,unsigned(draws.size())-at);out.push_back({tag(count,1,0,false),0xe});for(unsigned n=0;n<count;++n)out.push_back(draws[at+n]);at+=count;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=157 || g.tags()!=5 || g.packets()!=1 || g.writes()!=89 || g.ad_writes()!=86 || g.reglist_writes()!=3 || g.image_qwords()!=64 || g.uploaded_pixels()!=256 || g.texture_uploads()!=1 || g.texture_samples()!=1920
        || g.vertices()!=25 || g.primitives()!=12 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.depth_writes()!=6017 || g.blended_pixels()!=480
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(0,0) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0(1,false) || g.registers()[8]!=atlas_clamp() || g.registers()[0x14]!=0x60
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(x<16 && y<16 ? pattern(x,y):0))return false;}
    return true;
}
struct Vtx{unsigned x,y,u,v;u32 rgba,z;};
const Vtx basis_vertices[]={{0,0,7,13,0x80402010,0},{8,0,231,29,0x80d08040,0xffffffff},{0,8,23,247,0x8020f0e0,0x80000000}};
const Vtx quad[]={{2,2,7,13,0x80c08040,100},{10,2,231,29,0xc0c0c080,300},{10,10,247,261,0x8080c0a0,400},{2,10,23,245,0x40808060,200},{6,6,127,137,0x80a0a070,250}};
bool send(GifGs& g,const Vtx& v,bool skip=false){return ad(g,1,color(v.rgba)) && vertex(g,v.x,v.y,v.u,v.v,v.z,skip);}
bool setup(GifGs& g,unsigned prim=0x113,bool linear=false,unsigned mode=1,bool tcc=true){g.reset();return upload(g,0,0,64,64,surface()) && ad(g,0,prim) && ad(g,6,tex0(mode,tcc)) && ad(g,0x14,linear ? 0x60:0) && ad(g,0x47,0x30000) && ad(g,0x4e,2);}
u32 color_ref(unsigned x,unsigned y){const unsigned a=14-2*x-2*y,b=2*x+1,c=2*y+1;u32 out=0;
    for(unsigned sh=0;sh<32;sh+=8){out|=((a*((basis_vertices[0].rgba>>sh)&255)+b*((basis_vertices[1].rgba>>sh)&255)+c*((basis_vertices[2].rgba>>sh)&255))/16)<<sh;}
    return out;}
u32 shade_ref(u32 t,u32 c,unsigned mode,bool tcc){const unsigned a=c>>24,ta=t>>24,alphas[]={std::min(255u,a*ta/128),ta,std::min(255u,a+ta),ta};u32 out=(tcc ? alphas[mode]:a)<<24;
    for(unsigned sh=0;sh<24;sh+=8){const unsigned tex=(t>>sh)&255,m=tex*((c>>sh)&255)/128;const unsigned channels[]={std::min(255u,m),tex,std::min(255u,m+a),std::min(255u,m+a)};out|=channels[mode]<<sh;}return out;}
bool basis_target(const GifGs& g,bool linear=false,bool iip=false,unsigned mode=1,bool tcc=true){
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){u32 out=0xff000000,z=0;if(x+y<7){const unsigned a=14-2*x-2*y,b=2*x+1,c=2*y+1;
        const unsigned u=(a*7+b*231+c*23)/16,v=(a*13+b*29+c*247)/16;
        out=shade_ref(sample_ref(u,v,linear),iip ? color_ref(x,y):basis_vertices[2].rgba,mode,tcc);
        z=u32((u64(b)*0xffffffffu+u64(c)*0x80000000u)/16);
    }if(g.pixels()[y*64+x]!=out || g.depth()[y*64+x]!=z)return false;}return g.texture_samples()==28 && g.pixel_writes()==28 && g.depth_writes()==28;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_textured_triangle_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=157)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_textured_triangle_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==157 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_textured_triangle_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_textured_triangle_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF TEXTRI DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF TEXTRI GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF TEXTRI UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_textured_triangle_smoke(c,*g,*d);emit(context,ok ? "GIF TEXTRI SMOKE PASS":"GIF TEXTRI SMOKE FAIL");return ok;
}
TestStats gif_textured_triangle_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    bool prims=true;for(unsigned kind:{3u,4u,5u})for(unsigned iip:{0u,8u})for(unsigned abe:{0u,64u})for(unsigned wire=0;wire<4;++wire){g->reset();const u64 prim=0x110|kind|iip|abe;
        if(!wire)prims &= ad(*g,0,prim);else if(wire==1)prims &= g->push(tag(),0) && g->push(prim,0);else if(wire==2)prims &= g->push(tag(1,1,1),0) && g->push(prim,~u64(0));else prims &= g->push(tag()|(u64(1)<<46)|(prim<<47),0xf) && g->push(0,0);
        prims &= g->registers()[0]==prim;
    }
    check("All textured triangle/list-strip-fan IIP/ABE combinations accept A+D/PACKED/REGLIST/PRE",prims);
    bool strict=true;for(u64 bad:{u64(0x110),u64(0x111),u64(0x112),u64(0x13),u64(0x103),u64(0x117),u64(0x133),u64(0x193),u64(0x313),u64(0x513),u64(0x11e)}){g->reset();g->push(tag(),0xe);const auto before=state(*g);strict &= !g->push(bad,0) && state(*g)==before && g->push(0x113,0);}
    check("Textured points/lines, STQ, context-2, fog/AA/FIX and IIP sprites remain rejected before effects",strict);
    setup(*g);for(const auto& v:basis_vertices)send(*g,v);
    check("Fixed-UV triangle matches closed-form pixel-center UV/Z with coverage independent of IIP",basis_target(*g) && g->primitives()==1 && !g->pending_vertices());
    bool winding=true;for(bool linear:{false,true})for(bool iip:{false,true}){std::array<unsigned,3> order={0,1,2};do{setup(*g,0x113|(iip ? 8:0),linear,iip ? 0:1);for(unsigned n:order)send(*g,basis_vertices[n]);winding &= basis_target(*g,linear,iip,iip ? 0:1);}while(std::next_permutation(order.begin(),order.end()));}
    check("All six vertex orders keep UV, IIP color and uint32 depth paired for both filters",winding);
    bool shaders=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true})for(bool linear:{false,true})for(bool iip:{false,true}){setup(*g,0x113|(iip ? 8:0),linear,mode,tcc);for(const auto& v:basis_vertices)send(*g,v);shaders &= basis_target(*g,linear,iip,mode,tcc);}
    check("Flat/IIP source RGBA is interpolated before every TFX/TCC mode on nearest/bilinear triangles",shaders);
    setup(*g);for(unsigned n=0;n<3;++n){ad(*g,1,(u64(n==0 ? 0x7fc00000u:n==1 ? 0xff800000u:0x01234567u)<<32)|basis_vertices[n].rgba);vertex(*g,basis_vertices[n].x,basis_vertices[n].y,basis_vertices[n].u,basis_vertices[n].v,basis_vertices[n].z);}
    check("FST consumes raw UV independently of retained RGBAQ Q bits, including exponent-255 payloads",basis_target(*g) && (g->registers()[1]>>32)==0x01234567);
    bool shared=true;for(bool reverse:{false,true})for(bool linear:{false,true}){setup(*g,0x113,linear);const Vtx pts[]={{0,0,0,0,0x80808080,1},{8,0,128,0,0x80808080,1},{0,8,0,128,0x80808080,1},{8,8,128,128,0x80808080,1}};
        for(const auto& tri:std::array<std::array<unsigned,3>,2>{{{{0,1,2}},{{1,3,2}}}}){for(unsigned n=0;n<3;++n)send(*g,pts[tri[reverse ? 2-n:n]]);}
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const bool inside=x<8 && y<8;shared &= g->pixels()[y*64+x]==(inside ? sample_ref(x*16+8,y*16+8,linear):0xff000000u);}
        shared &= g->texture_samples()==64 && g->pixel_writes()==64 && g->depth_writes()==64;
    }
    check("A textured two-triangle quad covers every shared-edge pixel exactly once in either winding/filter",shared);
    bool strips=true;auto list=std::make_shared<GifGs>();for(bool linear:{false,true})for(bool iip:{false,true}){setup(*g,0x114|(iip ? 8:0),linear,iip ? 0:1);for(unsigned n:{0u,3u,1u,2u})send(*g,quad[n]);setup(*list,0x113|(iip ? 8:0),linear,iip ? 0:1);for(unsigned n:{0u,3u,1u,3u,1u,2u})send(*list,quad[n]);
        strips &= g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==64 && g->texture_samples()==list->texture_samples() && g->pending_vertices()==2 && g->primitives()==2;
    }
    check("Triangle strip carries the latest two raw UV/color/Z vertices and matches independent triangle lists",strips);
    bool fans=true;for(bool linear:{false,true})for(bool iip:{false,true}){setup(*g,0x115|(iip ? 8:0),linear,iip ? 0:1);for(unsigned n:{4u,0u,1u,2u,3u,0u})send(*g,quad[n]);setup(*list,0x113|(iip ? 8:0),linear,iip ? 0:1);for(unsigned n:{4u,0u,1u,4u,1u,2u,4u,2u,3u,4u,3u,0u})send(*list,quad[n]);
        fans &= g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==64 && g->texture_samples()==list->texture_samples() && g->pending_vertices()==2 && g->primitives()==4;
    }
    check("Triangle fan retains hub UV while advancing rim UV and matches independent triangle lists",fans);
    setup(*g,0x11c,true,0);for(unsigned n:{0u,3u,1u,2u})send(*g,quad[n],n==1);setup(*list,0x11b,true,0);for(unsigned n:{3u,1u,2u})send(*list,quad[n]);
    check("ADC-suppressed strip completion advances both UV caches for the next visible triangle",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==list->texture_samples() && g->texture_samples()>0 && g->skipped_primitives()==1 && g->primitives()==2);
    setup(*g,0x11d,true,0);for(unsigned n:{4u,0u,1u,2u,3u,0u})send(*g,quad[n],n==1);setup(*list,0x11b,true,0);for(unsigned n:{4u,1u,2u,4u,2u,3u,4u,3u,0u})send(*list,quad[n]);
    check("ADC-suppressed fan completion retains hub and advances rim UV for subsequent triangles",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==list->texture_samples() && g->texture_samples()>0 && g->skipped_primitives()==1 && g->primitives()==4);
    setup(*g,0x114,true);auto odd=quad[0];odd.u=16383;odd.v=1000;send(*g,odd);for(unsigned n:{0u,1u,2u})send(*g,quad[n]);setup(*list,0x113,true);for(unsigned n:{0u,1u,2u})send(*list,quad[n]);
    check("Degenerate strip triangles still advance UV so discarded vertices do not leak into the next draw",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==list->texture_samples() && g->primitives()==2);
    setup(*g,0x115,true);send(*g,quad[4]);send(*g,quad[0]);odd=quad[0];odd.u=333;odd.v=777;send(*g,odd);send(*g,quad[1]);setup(*list,0x113,true);send(*list,quad[4]);send(*list,odd);send(*list,quad[1]);
    check("Degenerate fan triangles retain the hub and latest rim UV before the next visible draw",g->pixels()==list->pixels() && g->depth()==list->depth() && g->texture_samples()==list->texture_samples() && g->primitives()==2);
    bool clipped=true;for(bool linear:{false,true})for(bool reverse:{false,true}){setup(*g,0x113,linear);ad(*g,0x18,u64(4*16)|(u64(4*16)<<32));ad(*g,0x40,u64(1)|(u64(3)<<16)|(u64(1)<<32)|(u64(3)<<48));
        const Vtx pts[]={{0,0,3,5,0x80808080,123},{16,0,259,5,0x80808080,123},{0,16,3,261,0x80808080,123}};for(unsigned n=0;n<3;++n)send(*g,pts[reverse ? 2-n:n]);
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const bool inside=x>=1 && x<=3 && y>=1 && y<=3;clipped &= g->pixels()[y*64+x]==(inside ? sample_ref(x*16+75,y*16+77,linear):0xff000000u) && g->depth()[y*64+x]==(inside ? 123u:0u);}
        clipped &= g->texture_samples()==9;
    }
    check("XYOFFSET/scissor use UV from the original unclipped triangle in both winding/filter cases",clipped);
    bool regions=true;for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm)for(bool linear:{false,true}){setup(*g,0x113,linear);const u64 cfg=clamp_config(um,vm,12,43,21,53);ad(*g,8,cfg);for(auto v:basis_vertices){v.u=16383;v.v=0;send(*g,v);}
        for(unsigned y=0;y<7;++y)for(unsigned x=0;x+y<7;++x)regions &= g->pixels()[y*64+x]==sample_ref(16383,0,linear,cfg);
        regions &= g->texture_samples()==28;
    }
    check("Full fourteen-bit triangle UV reaches every address/filter combination including bilinear edge neighbors",regions);
    setup(*g);send(*g,basis_vertices[0]);send(*g,basis_vertices[1]);ad(*g,0x14,0x60);g->push(tag(),0xe);auto before=state(*g);bool retry=!g->push(uv(23,247)|(u64(1)<<14),3) && state(*g)==before && g->push(uv(23,247),3);ad(*g,1,color(basis_vertices[2].rgba));kick(*g,0,8,basis_vertices[2].z);
    check("State changes and rejected UV retain both cached vertices; corrected completing UV uses current filtering",retry && basis_target(*g,true));
    bool alpha=true;for(bool iip:{false,true})for(unsigned fail=0;fail<4;++fail){setup(*g,0x113|(iip ? 8:0),false,1,false);ad(*g,0x47,0x30000|1|(5<<1)|(128<<4)|(fail<<12));for(auto v:basis_vertices){v.rgba=(v.x ? 0xff000000u:v.y ? 0x80000000u:0u)|0x00808080;send(*g,v);}
        unsigned cw=0,zw=0;for(unsigned y=0;y<7;++y)for(unsigned x=0;x+y<7;++x){const unsigned a=iip ? ((2*x+1)*255+(2*y+1)*128)/16:128;const bool pass=a>=128;const bool write_c=pass || fail==1 || fail==3,write_z=pass || fail==2;cw+=write_c;zw+=write_z;
            const unsigned u=((14-2*x-2*y)*7+(2*x+1)*231+(2*y+1)*23)/16,v=((14-2*x-2*y)*13+(2*x+1)*29+(2*y+1)*247)/16;const u32 src=(sample_ref(u,v)&0xffffffu)|(a<<24);
            const u32 out=!write_c ? 0xff000000u:!pass && fail==3 ? src|0xff000000u:src;
            alpha &= g->pixels()[y*64+x]==out && g->depth()[y*64+x]==(write_z ? u32((u64(2*x+1)*0xffffffffu+u64(2*y+1)*0x80000000u)/16):0u);
        }alpha &= g->texture_samples()==28 && g->pixel_writes()==cw && g->depth_writes()==zw;
    }
    check("Textured flat/IIP alpha routes ATST/AFAIL color and interpolated depth independently",alpha);
    setup(*g,0x153,false,1,false);ad(*g,0x49,1);ad(*g,0x4a,1);for(auto v:basis_vertices){v.rgba=0x7f808080;send(*g,v);}
    bool pabe=g->blended_pixels()==0;for(unsigned y=0;y<7;++y)for(unsigned x=0;x+y<7;++x)pabe &= (g->pixels()[y*64+x]>>24)==255;
    check("Triangle PABE evaluates source alpha before FBA changes stored alpha",pabe && g->pixel_writes()==28);
    setup(*g);ad(*g,0x47,0x10000);for(const auto& v:basis_vertices)send(*g,v);
    check("Rejecting Z preserves both targets after texture sampling on covered triangle fragments",g->texture_samples()==28 && !g->pixel_writes() && !g->depth_writes());
    setup(*g);ad(*g,0x47,0x34000);for(const auto& v:basis_vertices)send(*g,v);
    check("DATE rejection uses old destination alpha independently of interpolated UV and Z",g->texture_samples()==28 && !g->pixel_writes() && !g->depth_writes());
    setup(*g);ad(*g,0x4c,0xff00000000010000ULL);for(const auto& v:basis_vertices)send(*g,v);bool mask=true;
    for(unsigned y=0;y<7;++y)for(unsigned x=0;x+y<7;++x)mask &= (g->pixels()[y*64+x]>>24)==255;
    check("FRAME alpha mask preserves destination alpha after triangle texturing",mask && g->pixel_writes()==28 && g->depth_writes()==28);
    g->reset();begin(*g,0,0,4,2);image(*g,{0x40404040,0xc0c0c0c0,3,4});ad(*g,0,0x113);ad(*g,0x14,0x60);vertex(*g,0,0,16,8);vertex(*g,2,0,16,8);vertex(*g,0,2,16,8);const u32 prefix=g->pixels()[0];image(*g,{5,6,7,8});
    check("Textured triangles read committed IMAGE prefixes without disturbing the active cursor",prefix==0x80808080 && g->texture()[67]==8 && g->texture_uploads()==1 && g->texture_samples()==1);
    setup(*g);send(*g,basis_vertices[0]);send(*g,basis_vertices[1]);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;send(*g,basis_vertices[2]);reset &= basis_target(*g);g->reset();
    check("CPU reset retains both triangle UV caches; GS reset clears assembly and all texture state",reset && !g->pending_vertices() && !g->texture_samples());
    setup(*g);send(*g,basis_vertices[0]);send(*g,basis_vertices[1]);ad(*g,0,0x113);send(*g,basis_vertices[2]);
    check("PRIM restarts textured assembly before a new UV cache can complete an old triangle",g->pending_vertices()==1 && !g->primitives() && !g->texture_samples());
    setup(*g);send(*g,basis_vertices[0]);send(*g,basis_vertices[1]);ad(*g,1,color(basis_vertices[2].rgba));g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(23,247),1) && state(*g)==before && g->push(uv(23,247),xyz(0,8,0x80000000));
    check("REGLIST preflight preserves both pending UV vertices before corrected completion",atomic && basis_target(*g));
    setup(*g);c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);send(*g,basis_vertices[0]);send(*g,basis_vertices[1]);ad(*g,1,color(basis_vertices[2].rgba));put(c,data,tag(3),0xe);put(c,data+16,uv(23,247),3);put(c,data+32,xyz(0,8,0x80000000),5);put(c,data+48,0x20,0x14);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+48,8,0);
    check("Late DMA failure restores both cached UV vertices, filtered work and targets; retry commits once",atomic && c.write(GifDma::chcr_address,4,0x101) && basis_target(*g));
    prepare_gif_textured_triangle_smoke(c,g,d);c.run(1000);check("Nested list/IIP/strip/fan guest matches independent complete color/Z/texture and exact work counts",verify_gif_textured_triangle_smoke(c,*g,*d));
    prepare_gif_textured_triangle_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested failure rolls back IMAGE and every textured topology; corrected retry matches the scene",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_textured_triangle_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_textured_triangle_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_textured_triangle_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_textured_triangle_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Textured-topology guest matches step/budgets 1..20 and preserves zero/stopped work",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_textured_triangle_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_textured_triangle_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_textured_triangle_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_textured_triangle_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[32*64+34]^=1;negative &= !verify_gif_textured_triangle_smoke(c,*g,*d);pix[32*64+34]^=1;auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[32*64+34]^=1;negative &= !verify_gif_textured_triangle_smoke(c,*g,*d);z[32*64+34]^=1;
    prepare_gif_textured_triangle_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_textured_triangle_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, altered guest data, unseen texture and visible color/Z",negative);
    prepare_gif_filter_smoke(c,g,d);c.run(1000);check("Prior nearest/bilinear sprite guest keeps every surface, checksum and exact work count",verify_gif_filter_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

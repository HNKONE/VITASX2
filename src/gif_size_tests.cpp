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
u64 tex0(unsigned tw=6,unsigned th=6,unsigned mode=1,bool tcc=true){return 128|(u64(1)<<14)|(u64(tw)<<26)|(u64(th)<<30)|(u64(tcc)<<34)|(u64(mode)<<35);}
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
int down(int value){return value>=0 ? value/16:-((-value+15)/16);}
u32 blend4(u32 a,u32 b,u32 c,u32 d,unsigned fu,unsigned fv){u32 out=0;for(unsigned sh=0;sh<32;sh+=8){const int aa=(a>>sh)&255,bb=(b>>sh)&255,cc=(c>>sh)&255,dd=(d>>sh)&255;
    const int top=aa+down((bb-aa)*int(fu)),bottom=cc+down((dd-cc)*int(fu));out|=u32(top+down((bottom-top)*int(fv)))<<sh;}return out;}
unsigned address(int c,unsigned mode,unsigned lo,unsigned hi,unsigned size){
    if(mode==1)return c<0 ? 0:c>=int(size) ? size-1:unsigned(c);
    if(mode==2)return c<int(lo) ? lo:c>int(hi) ? hi:unsigned(c);
    const unsigned n=unsigned((c%int(mode==0 ? size:64)+int(mode==0 ? size:64))%int(mode==0 ? size:64));
    if(!mode)return n;
    unsigned out=0;for(unsigned bit=0;bit<6;++bit)if((hi>>bit)&1 || (((lo>>bit)&1) && ((n>>bit)&1)))out+=1u<<bit;return out;
}
u32 sample_ref(unsigned u,unsigned v,unsigned tw=6,unsigned th=6,bool linear=false,u64 cfg=5){
    const auto at=[&](int x,int y){return encoded(address(x,unsigned(cfg&3),unsigned((cfg>>4)&1023),unsigned((cfg>>14)&1023),1u<<tw),address(y,unsigned((cfg>>2)&3),unsigned((cfg>>24)&1023),unsigned((cfg>>34)&1023),1u<<th));};
    if(!linear)return at(int(u/16),int(v/16));
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;return blend4(at(x,y),at(x+1,y),at(x,y+1),at(x+1,y+1),(u+8)%16,(v+8)%16);
}
u32 shade_ref(u32 t,u32 c,unsigned mode,bool tcc){const unsigned a=c>>24,ta=t>>24,alphas[]={std::min(255u,a*ta/128),ta,std::min(255u,a+ta),ta};u32 out=(tcc ? alphas[mode]:a)<<24;
    for(unsigned sh=0;sh<24;sh+=8){const unsigned tex=(t>>sh)&255,m=tex*((c>>sh)&255)/128,channels[]={std::min(255u,m),tex,std::min(255u,m+a),std::min(255u,m+a)};out|=channels[mode]<<sh;}return out;}
constexpr unsigned tws[]={0,1,2,4},ths[]={0,2,1,3};
u32 scene_sample(unsigned rawu,unsigned rawv,unsigned w,unsigned h,bool linear){
    if(!linear)return pattern((rawu/16)%w,(rawv/16)%h);
    const int x=int((rawu+8)/16)-1,y=int((rawv+8)/16)-1;
    const unsigned f=(rawu+8)%16,hf=(rawv+8)%16;
    const unsigned x0=unsigned(std::clamp(x,0,int(w)-1)),x1=unsigned(std::clamp(x+1,0,int(w)-1)),y0=unsigned(std::clamp(y,0,int(h)-1)),y1=unsigned(std::clamp(y+1,0,int(h)-1));
    const unsigned r=16+15*x0+15*(x1-x0)*f/16,g=16+15*y0+15*(y1-y0)*hf/16;
    const auto blue=[](unsigned a,unsigned b){return ((a/2+b/2)&1) ? 224u:48u;};
    const unsigned top=(blue(x0,y0)*(16-f)+blue(x1,y0)*f)/16,bottom=(blue(x0,y1)*(16-f)+blue(x1,y1)*f)/16;
    return 0x80000000u|r|(g<<8)|(((top*(16-hf)+bottom*hf)/16)<<16);
}
bool setup(GifGs& g,unsigned tw=6,unsigned th=6,bool linear=false,unsigned prim=0x110,unsigned mode=1,bool tcc=true){g.reset();return upload(g,0,0,64,64,surface()) && ad(g,0,prim) && ad(g,6,tex0(tw,th,mode,tcc)) && ad(g,0x14,linear ? 0x60:0) && ad(g,0x47,0x30000) && ad(g,0x4e,2);}
std::array<u32,2> reference(unsigned x,unsigned y){u32 out=0xff282018,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned col=0;col<4;++col){const unsigned left=4+14*col,top=row ? 32:4;
        if(x>=left && x<left+12 && y>=top && y<top+20){const unsigned w=1u<<tws[col],h=1u<<ths[col];
            out=scene_sample(4*w*(2*(x-left)+1)/3,4*h*(2*(y-top)+1)/5,w,h,row!=0);z=100+100*row+col;}
    }
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{5,8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    const auto p=tile();out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});
    std::vector<Quad> draws={{0x70000,0x47},{0x116,0},{color(0x80808080),1}};
    for(unsigned row=0;row<2;++row)for(unsigned col=0;col<4;++col){const unsigned x=4+14*col,y=row ? 32:4,z=100+100*row+col;
        for(const auto& q:std::vector<Quad>{{tex0(tws[col],ths[col]),6},{row ? 5u:0u,8},{row ? 0x60u:0u,0x14},{0,3},{xyz(x,y,z),5},{uv(32u<<tws[col],32u<<ths[col]),3},{xyz(x+12,y+20,z),5}})draws.push_back(q);
    }
    // Split after the first vertex of the final sprite to retain pending UV across tags.
    for(unsigned at=0;at<draws.size();){const unsigned count=std::min(57u,unsigned(draws.size())-at);out.push_back({tag(count,1,0,false),0xe});for(unsigned n=0;n<count;++n)out.push_back(draws[at+n]);at+=count;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=150 || g.tags()!=5 || g.packets()!=1 || g.writes()!=82 || g.ad_writes()!=79 || g.reglist_writes()!=3 || g.image_qwords()!=64 || g.uploaded_pixels()!=256 || g.texture_uploads()!=1 || g.texture_samples()!=1920
        || g.vertices()!=19 || g.primitives()!=10 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.depth_writes()!=6017 || g.blended_pixels()
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(512,256) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0(4,3) || g.registers()[8]!=5 || g.registers()[0x14]!=0x60
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(x<16 && y<16 ? pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_size_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=150)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_size_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==150 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_size_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_size_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF SIZE DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF SIZE GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF SIZE UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_size_smoke(c,*g,*d);emit(context,ok ? "GIF SIZE SMOKE PASS":"GIF SIZE SMOKE FAIL");return ok;
}
TestStats gif_size_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    bool fields=true;for(unsigned tw=0;tw<7;++tw)for(unsigned th=0;th<7;++th)for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true}){g->reset();fields &= ad(*g,6,tex0(tw,th,mode,tcc)) && g->registers()[6]==tex0(tw,th,mode,tcc) && !g->texture_samples();}
    check("All 49 TW/TH pairs including 1x1 and rectangular textures retain every TFX/TCC value",fields);
    bool strict=true;for(unsigned axis=0;axis<2;++axis)for(unsigned bad=7;bad<16;++bad){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(tex0(axis ? 0:bad,axis ? bad:0),6) && state(*g)==before && g->push(tex0(0,0),6);}
    check("Oversized TW/TH exponents 7..15 reject atomically and a corrected 1x1 value retries",strict);
    strict=true;for(unsigned bit=0;bit<64;++bit)if((bit<26 || bit>36) && bit!=20){g->reset();g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(tex0(0,0)^(u64(1)<<bit),6) && state(*g)==before && g->push(tex0(0,0),6);}
    check("Texture base/stride/PSM and CLUT/reserved fields remain strict around the new dimensions",strict);
    bool matrix=true;for(unsigned tw=0;tw<7;++tw)for(unsigned th=0;th<7;++th)for(bool linear:{false,true}){setup(*g,tw,th,linear);
        for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm){const u64 cfg=clamp_config(um,vm,12,43,21,53);matrix &= ad(*g,8,cfg);
            for(unsigned raw:{0u,1u,7u,8u,15u,16u,17u,1007u,1016u,1023u,1024u,16383u})matrix &= vertex(*g,3,5,raw,16383-raw,123) && g->pixels()[5*64+3]==sample_ref(raw,16383-raw,tw,th,linear,cfg);
        }
        matrix &= g->texture_samples()==192;
    }
    check("Every rectangular dimension/address/filter combination matches an independent signed-coordinate sampler",matrix);
    for(unsigned axis=0;axis<2;++axis){bool corpus=true;
        for(unsigned exponent=0;exponent<7;++exponent)for(unsigned mode=0;mode<2;++mode)for(bool linear:{false,true}){const unsigned tw=axis ? 6:exponent,th=axis ? exponent:6;setup(*g,tw,th,linear);ad(*g,8,mode|(mode<<2));
            for(unsigned raw=0;raw<16384;++raw){const unsigned u=axis ? 39:raw,v=axis ? raw:71;corpus &= vertex(*g,0,0,u,v) && g->pixels()[0]==sample_ref(u,v,tw,th,linear,mode|(mode<<2));}
            corpus &= g->texture_samples()==16384 && !g->pending_vertices();
        }
        check(axis ? "V exhausts all fourteen-bit coordinates across seven sizes, repeat/clamp and both filters":"U exhausts all fourteen-bit coordinates across seven sizes, repeat/clamp and both filters",corpus);
    }
    bool unit=true;for(bool linear:{false,true})for(unsigned mode=0;mode<2;++mode){setup(*g,0,0,linear);ad(*g,8,mode|(mode<<2));for(unsigned raw:{0u,1u,7u,8u,15u,16u,17u,1023u,16383u})unit &= vertex(*g,2,3,raw,16383-raw) && g->pixels()[3*64+2]==encoded(0,0);unit &= g->texture_samples()==9;}
    check("1x1 repeat/clamp remains the same texel for every bilinear neighbor and extreme UV",unit);
    bool region=true;for(unsigned tw=0;tw<7;++tw)for(unsigned th=0;th<7;++th){setup(*g,tw,th,true);for(unsigned mode:{2u,3u}){const u64 cfg=clamp_config(mode,mode,42,53,37,59);ad(*g,8,cfg);for(unsigned u:{0u,15u,31u,1008u,16383u})region &= vertex(*g,0,0,u,16383-u) && g->pixels()[0]==sample_ref(u,16383-u,tw,th,true,cfg);}}
    check("Region modes retain their bounded slot-space mask/fix or min/max beyond logical TW/TH",region);
    setup(*g,0,0,true);const u64 ignored=clamp_config(0,1,1023,1022,1021,1020);ad(*g,8,ignored);bool ignored_ok=vertex(*g,0,0,16383,16383) && g->pixels()[0]==encoded(0,0) && g->registers()[8]==ignored;
    g->push(tag(),0xe);auto before=state(*g);ignored_ok &= !g->push(clamp_config(2,0,0,64),8) && state(*g)==before && g->push(ignored,8);
    check("Ignored region fields remain raw while active region bounds still reject outside the 64x64 slot",ignored_ok);
    bool shaders=true;for(unsigned tw:{0u,2u,6u})for(unsigned th:{0u,3u,6u})for(bool linear:{false,true})for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true}){setup(*g,tw,th,linear,0x110,mode,tcc);ad(*g,1,color(0x604080c0));vertex(*g,1,2,1031,1017,0xfedcba98);shaders &= g->pixels()[2*64+1]==shade_ref(sample_ref(1031,1017,tw,th,linear),0x604080c0,mode,tcc) && g->depth()[2*64+1]==0xfedcba98;}
    check("Size-aware filtered texels feed all TFX/TCC equations and preserve independent full-width Z",shaders);
    auto plain=std::make_shared<GifGs>();bool geometry=true;
    for(unsigned kind=0;kind<7;++kind)for(bool linear:{false,true}){setup(*g,0,0,linear,0x110|kind);plain->reset();ad(*plain,0,kind);ad(*plain,0x47,0x30000);ad(*plain,0x4e,2);ad(*plain,1,color(encoded(0,0)));
        for(const auto& v:std::vector<std::array<unsigned,2>>{{4,4},{12,12},{4,12},{12,4},{20,4},{28,12}}){vertex(*g,v[0],v[1],999,777,123);kick(*plain,v[0],v[1],123);}
        geometry &= g->pixels()==plain->pixels() && g->depth()==plain->depth() && g->vertices()==plain->vertices() && g->primitives()==plain->primitives() && g->pending_vertices()==plain->pending_vertices() && g->texture_samples()==g->pixel_writes() && g->texture_samples()>0;
    }
    check("All seven textured geometry kinds use size-aware sampling with their original coverage and assembly",geometry);
    setup(*g,6,6,true,0x111);vertex(*g,4,4,7,13,100);before=state(*g);bool pending=ad(*g,6,tex0(2,3)) && g->pending_vertices()==1 && g->texture_uploads()==1;vertex(*g,12,4,245,251,200);
    for(unsigned n=0;n<8;++n)pending &= g->pixels()[4*64+4+n]==sample_ref(((8-n)*7+n*245)/8,((8-n)*13+n*251)/8,2,3,true);
    check("Changing TW/TH between line vertices keeps original fractional UV and uses the completing size",pending && g->texture_samples()==8);
    setup(*g,6,6,true,0x113);vertex(*g,4,4,31,47,123);vertex(*g,12,4,31,47,123);ad(*g,6,tex0(1,0));vertex(*g,4,12,31,47,123);bool triangle=true;for(unsigned at=0;at<4096;++at)if(g->pixels()[at]!=0xff000000)triangle &= g->pixels()[at]==sample_ref(31,47,1,0,true);
    check("Pending triangles keep both UV latches across dimension changes before their final kick",triangle && g->texture_samples()>0 && !g->pending_vertices());
    setup(*g,6,6,true,0x116);vertex(*g,4,4,7,13,100);ad(*g,6,tex0(2,1));vertex(*g,12,12,245,251,200);bool sprite=true;
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)sprite &= g->pixels()[(4+y)*64+4+x]==sample_ref((7*16+238*(2*x+1))/16,(13*16+238*(2*y+1))/16,2,1,true);
    check("Pending sprite UV interpolation uses original endpoints and the final logical size",sprite && g->texture_samples()==64);
    setup(*g,0,0,true,0x110);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();
    check("CPU reset retains dimensions and data; GS reset restores 64x64 and clears every surface/sample",reset && g->registers()[6]==tex0() && !g->texture_samples() && std::all_of(g->texture().begin(),g->texture().end(),[](u32 p){return !p;}));
    g->reset();ad(*g,0,0x110);ad(*g,6,tex0(0,0));begin(*g,63,63,1,1);image(*g,{0xaabbccdd});ad(*g,8,clamp_config(2,2,63,63,63,63));vertex(*g,1,2,0,0,123);
    check("TW/TH do not resize or clear the 64-stride upload slot; regions can still read its far corner",g->pixels()[2*64+1]==0xaabbccdd && g->texture()[4095]==0xaabbccdd && g->uploaded_pixels()==1 && g->texture_uploads()==1);
    g->reset();ad(*g,0,0x110);begin(*g,0,0,4,2);image(*g,{0x40404040,0xc0c0c0c0,3,4});ad(*g,6,tex0(1,0));ad(*g,0x14,0x60);vertex(*g,2,3,16,8);const unsigned remaining=g->upload_remaining();ad(*g,6,tex0(0,0));vertex(*g,3,3,16383,16383);image(*g,{5,6,7,8});
    check("Size changes during a live IMAGE prefix preserve its rectangle/cursor and later completion",g->pixels()[3*64+2]==0x80808080 && g->pixels()[3*64+3]==0x40404040 && remaining==4 && !g->upload_remaining() && g->texture()[67]==8 && g->texture_samples()==2);
    setup(*g,2,3);ad(*g,0x40,u64(3)|(u64(3)<<16)|(u64(5)<<32)|(u64(5)<<48));vertex(*g,2,5,0,0);vertex(*g,3,5,16383,16383);vertex(*g,4,5,0,0);vertex(*g,3,5,0,0,0,true);
    check("Size-aware points preserve inclusive scissor and XYZ3 suppression without extra samples",g->texture_samples()==1 && g->pixel_writes()==1 && g->skipped_primitives()==1);
    setup(*g,0,0,false,0x110,1,false);ad(*g,1,color(0x40808080));ad(*g,0x47,1|(5<<1)|(128<<4));vertex(*g,0,0,16383,16383);
    check("Alpha rejection sees the selected TCC alpha after size-aware sampling",g->texture_samples()==1 && !g->pixel_writes() && !g->depth_writes());
    setup(*g,0,0,true,0x150);ad(*g,0x49,1);ad(*g,0x4a,1);vertex(*g,0,0,16383,16383);const u32 expected=encoded(0,0)|0x80000000u;
    check("PABE uses selected texel alpha before FBA after size/filter resolution",g->pixels()[0]==expected && !g->blended_pixels() && g->depth_writes()==1);
    bool bypass=true;for(unsigned kind=0;kind<2;++kind){setup(*g,0,0,true,kind);ad(*g,1,color(0x12345678));vertex(*g,0,0,16383,16383);if(kind)vertex(*g,8,0,0,0);bypass &= g->pixels()[0]==0x12345678 && !g->texture_samples();}
    check("TME-off points/lines bypass dimensions and texture filtering",bypass);
    setup(*g,2,3,true);g->push(tag(),0xe);before=state(*g);bool retry=!g->push(tex0(7,3),6) && state(*g)==before && g->push(tex0(1,2),6);vertex(*g,0,0,77,91);
    check("Rejected oversized TEX0 preserves all surfaces/state; corrected size can sample once",retry && g->pixels()[0]==sample_ref(77,91,1,2,true) && g->texture_samples()==1);
    setup(*g,2,3,true);g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(77,91),1) && state(*g)==before && g->push(uv(77,91),xyz(0,0,123));
    check("REGLIST preflight remains atomic before an immediate size-aware point",atomic && g->pixels()[0]==sample_ref(77,91,2,3,true));
    setup(*g,6,6,true);c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);put(c,data,tag(4),0xe);put(c,data+16,tex0(1,2),6);put(c,data+32,uv(77,91),3);put(c,data+48,xyz(0,0,123),5);put(c,data+64,tex0(7,0),6);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,5);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+64,8,tex0(1,2));
    check("Late DMA failure rolls back changed sizes and sampled targets; corrected request commits once",atomic && c.write(GifDma::chcr_address,4,0x101) && g->texture_samples()==1 && g->pixels()[0]==sample_ref(77,91,1,2,true));
    prepare_gif_size_smoke(c,g,d);c.run(1000);check("Nested size guest matches all independent color/Z/texture words and exact CPU/DMA/GIF work",verify_gif_size_smoke(c,*g,*d));
    prepare_gif_size_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested failure restores upload, logical sizes and drawn surfaces; retry matches the whole scene",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_size_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_size_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_size_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_size_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Size guest is identical under step/budgets 1..20 and preserves zero/stopped device work",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_size_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_size_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_size_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_size_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[4*64+4]^=1;negative &= !verify_gif_size_smoke(c,*g,*d);pix[4*64+4]^=1;auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[4*64+4]^=1;negative &= !verify_gif_size_smoke(c,*g,*d);z[4*64+4]^=1;
    prepare_gif_size_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_size_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, modified guest IMAGE, unseen texture and visible color/Z",negative);
    prepare_gif_textured_line_smoke(c,g,d);c.run(1000);check("Prior point/line/strip guest retains its exact surfaces, hashes, parser and work",verify_gif_textured_line_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

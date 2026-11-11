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
u64 uv(unsigned u,unsigned v){return u64(u*16)|(u64(v*16)<<16);}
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
u32 pattern(unsigned u,unsigned v){return ((u<4 ? 32u:192u)<<24)|(16+32*u)|((16+32*v)<<8)|(((u^v)&1 ? 224u:32u)<<16);}
std::vector<u32> tile(){std::vector<u32> p;for(unsigned v=0;v<8;++v)for(unsigned u=0;u<8;++u)p.push_back(pattern(u,v));return p;}
bool sprite(GifGs& g,u32 rgba,unsigned x=0,unsigned y=0,unsigned w=1,unsigned h=1,u32 z=1){
    return ad(g,1,color(rgba)) && vertex(g,x,y,0,0,z) && vertex(g,x+w,y+h,w,h,z);
}
// Independent byte-table oracle: no renderer helpers or renderer result hashes.
u32 expected(unsigned mode,bool tcc,u32 tex,u32 vertex){
    const unsigned a=vertex>>24,t=tex>>24;
    const unsigned alpha[4]={std::min(255u,(a*t)>>7),t,std::min(255u,a+t),t};
    u32 out=(tcc ? alpha[mode]:a)<<24;
    for(unsigned sh=0;sh<24;sh+=8){
        const unsigned tc=(tex>>sh)&255,vc=(vertex>>sh)&255,m=(tc*vc)>>7;
        const unsigned channels[4]={std::min(255u,m),tc,std::min(255u,m+a),std::min(255u,m+a)};
        out|=channels[mode]<<sh;
    }return out;
}
std::array<u32,2> reference(unsigned x,unsigned y){
    u32 out=0xff282018,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned mode=0;mode<4;++mode){
        const unsigned x0=4+mode*14,y0=4+row*26;
        if(x<x0 || x>=x0+12 || y<y0 || y>=y0+20)continue;
        const unsigned u=(2*(x-x0)+1)/3,v=(2*(y-y0)+1)/5;
        // Specialize the guest's vertex (128,192,64,96) algebraically.
        const unsigned tr=16+32*u,tg=16+32*v,tb=(u^v)&1 ? 224:32,ta=u<4 ? 32:192;
        const unsigned rr[4]={tr,tr,std::min(255u,tr+96),std::min(255u,tr+96)};
        const unsigned gg[4]={std::min(255u,3*tg/2),tg,std::min(255u,3*tg/2+96),std::min(255u,3*tg/2+96)};
        const unsigned bb[4]={tb/2,tb,tb/2+96,tb/2+96};
        const unsigned aa[4]={3*ta/4,ta,std::min(255u,ta+96),ta};
        const unsigned alpha=row ? 96:aa[mode];out=alpha<<24;
        const unsigned src[]={rr[mode],gg[mode],bb[mode]},dst[]={24,32,40};
        for(unsigned ch=0;ch<3;++ch){
            // Positive weighted sum with bias replaces signed floor division.
            const int numerator=int(src[ch]*alpha)+int(dst[ch])*(128-int(alpha));
            const int q=(numerator+65536)/128-512;
            out|=u32(std::clamp(q,0,255))<<(ch*8);
        }z=10+row*4+mode;
    }
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> setup={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{5,8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{8|(u64(8)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(setup.size()),1,0,false),0xe}};for(auto q:setup)out.push_back(q);
    out.push_back({tag(16,0,2,false),0});const auto p=tile();for(unsigned n=0;n<64;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});
    std::vector<Quad> draws={{0x70000,0x47}};
    for(unsigned row=0;row<2;++row)for(unsigned mode=0;mode<4;++mode){const unsigned x=4+mode*14,y=4+row*26,z=10+row*4+mode;
        for(Quad q:std::vector<Quad>{{tex0(mode,row==0),6},{0x156,0},{color(0x6040c080),1},{uv(0,0),3},{xyz(x,y,z),5},{uv(8,8),3},{xyz(x+12,y+20,z),5}})draws.push_back(q);}
    out.push_back({tag(unsigned(draws.size()),1,0,false),0xe});for(auto q:draws)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=99 || g.tags()!=4 || g.packets()!=1 || g.writes()!=80 || g.ad_writes()!=77 || g.reglist_writes()!=3 || g.image_qwords()!=16 || g.uploaded_pixels()!=64 || g.texture_uploads()!=1 || g.texture_samples()!=1920
        || g.vertices()!=19 || g.primitives()!=10 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.depth_writes()!=6017 || g.blended_pixels()!=1920
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(8,8) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0(3,false) || g.registers()[8]!=5
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);
        if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(x<8 && y<8 ? pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_tfx_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=99)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_tfx_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==99 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_tfx_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_tfx_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF TFX DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF TFX GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF TFX UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_tfx_smoke(c,*g,*d);emit(context,ok ? "GIF TFX SMOKE PASS":"GIF TFX SMOKE FAIL");return ok;
}
TestStats gif_tfx_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    bool fields=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true}){g->reset();fields &= ad(*g,6,tex0(mode,tcc)) && g->registers()[6]==tex0(mode,tcc);}
    check("All four TEX0 texture functions and both TCC values retain without changing fixed texture layout",fields);
    // Exhaust all 65536 byte products/sums in every output lane and TCC mode.
    for(unsigned mode=0;mode<4;++mode){g->reset();std::vector<u32> tex;for(unsigned n=0;n<256;++n)tex.push_back(n*0x01010101u);bool corpus=upload(*g,0,0,64,4,tex) && ad(*g,6,tex0(mode)) && ad(*g,0,0x116);
        for(bool tcc:{false,true}){corpus &= ad(*g,6,tex0(mode,tcc));for(unsigned v=0;v<256;++v){corpus &= sprite(*g,v*0x01010101u,0,0,64,4);
            for(unsigned t=0;t<256;++t)corpus &= g->pixels()[t]==expected(mode,tcc,t*0x01010101u,v*0x01010101u);}}
        const char* names[]={"MODULATE exhausts all byte pairs: floor product/128, saturation, TCC and every RGBA lane","DECAL exhausts all byte pairs: texture RGB, texture/vertex alpha, every RGBA lane","HIGHLIGHT exhausts all byte pairs: modulated RGB plus vertex alpha, saturating texture+vertex alpha","HIGHLIGHT2 exhausts all byte pairs: highlighted RGB, texture/vertex alpha without alpha addition"};
        check(names[mode],corpus && g->texture_samples()==131072 && g->texture_uploads()==1);
    }
    const u32 literal[4][2]={{0x7f7f80ff,0x7f7f80ff},{0x7f7f80ff,0x807f80ff},{0x7ffeffff,0xfffeffff},{0x7ffeffff,0x80feffff}};
    bool vectors=true;for(unsigned mode=0;mode<4;++mode)for(unsigned tcc=0;tcc<2;++tcc){g->reset();vectors &= upload(*g,0,0,1,1,{0x807f80ff}) && ad(*g,6,tex0(mode,tcc)) && ad(*g,0,0x116) && sprite(*g,0x7f808080) && g->pixels()[0]==literal[mode][tcc];}
    check("Literal asymmetric alpha/RGB boundary vectors distinguish all four functions and TCC",vectors);
    bool saturation=true;for(unsigned mode:{0u,2u,3u})for(unsigned clamp=0;clamp<2;++clamp){g->reset();upload(*g,0,0,1,1,{0xffffffff});ad(*g,6,tex0(mode));ad(*g,0x46,clamp);ad(*g,0,0x116);sprite(*g,0xffffffff);saturation &= g->pixels()[0]==0xffffffff;}
    check("Texture products/highlight additions saturate at 255 even with framebuffer COLCLAMP disabled",saturation);
    g->reset();upload(*g,0,0,1,1,{0x7f2050fe});ad(*g,6,tex0(0));ad(*g,0,0x116);sprite(*g,0x80808080);const bool identity=g->pixels()[0]==0x7f2050fe;sprite(*g,0x01010101);
    check("MODULATE unity is 128; tiny products floor rather than round to nearest",identity && g->pixels()[0]==0x00000001);
    bool color_source=true;for(unsigned mode=0;mode<4;++mode){g->reset();upload(*g,0,0,1,1,{0x20304050});ad(*g,0,0x116);ad(*g,1,color(0xffffffff));vertex(*g,0,0,0,0);ad(*g,6,tex0(mode,false));ad(*g,1,color(0x602080c0));vertex(*g,1,1,1,1);
        color_source &= g->pixels()[0]==expected(mode,false,0x20304050,0x602080c0) && g->registers()[1]==color(0x602080c0) && g->registers()[3]==uv(1,1);}
    check("TFX changes keep pending UV and use completing vertex RGBA without mutating source registers",color_source);
    bool untextured=true;for(unsigned mode=0;mode<4;++mode){g->reset();ad(*g,6,tex0(mode));ad(*g,0,6);sprite(*g,0x12345678);untextured &= g->pixels()[0]==0x12345678 && !g->texture_samples();}
    check("TME-off primitives bypass every TEX0 function and retain their raw RGBA",untextured);
    bool alpha=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true})for(unsigned a:{0u,1u,127u,128u,255u})for(unsigned ref:{0u,127u,128u,255u})for(unsigned test=0;test<8;++test){g->reset();upload(*g,0,0,1,1,{(a<<24)|0x007f80ff});ad(*g,6,tex0(mode,tcc));ad(*g,0,0x116);ad(*g,0x47,1|(test<<1)|(ref<<4));const u32 out=expected(mode,tcc,(a<<24)|0x007f80ff,0x7f808080);const unsigned aa=out>>24;const bool pass[]={false,true,aa<ref,aa<=ref,aa==ref,aa>=ref,aa>ref,aa!=ref};sprite(*g,0x7f808080);alpha &= g->texture_samples()==1 && g->pixel_writes()==unsigned(pass[test]) && g->pixels()[0]==(pass[test] ? out:0xff000000u);}
    check("All eight alpha tests compare the computed TFX/TCC alpha at unsigned boundaries",alpha);
    bool afail=true;for(unsigned mode=0;mode<4;++mode)for(unsigned fail=0;fail<4;++fail){g->reset();upload(*g,0,0,1,1,{0x20406080});ad(*g,6,tex0(mode));ad(*g,0x4e,2);ad(*g,0x47,0x30001|(fail<<12));ad(*g,0,0x116);sprite(*g,0x60808080,0,0,1,1,99);const u32 out=expected(mode,true,0x20406080,0x60808080);
        afail &= g->pixel_writes()==unsigned(fail==1 || fail==3) && g->depth_writes()==unsigned(fail==2) && g->pixels()[0]==(fail==1 ? out:fail==3 ? (out|0xff000000u):0xff000000u) && g->depth()[0]==(fail==2 ? 99u:0u);}
    check("AFAIL KEEP/FB_ONLY/ZB_ONLY/RGB_ONLY route post-TFX color and depth independently",afail);
    bool pabe=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true})for(unsigned a:{0u,127u,128u,255u})for(unsigned fba=0;fba<2;++fba){g->reset();const u32 tex=(a<<24)|0x00204060;upload(*g,0,0,1,1,{tex});ad(*g,6,tex0(mode,tcc));ad(*g,0,0x156);ad(*g,0x49,1);ad(*g,0x4a,fba);sprite(*g,0x60808080);const u32 out=expected(mode,tcc,tex,0x60808080);const unsigned aa=out>>24;
        pabe &= g->blended_pixels()==unsigned(aa>=128) && (g->pixels()[0]>>24)==(aa|(fba ? 128:0));}
    check("PABE gates at computed alpha 128 before FBA forces the stored high bit",pabe);
    bool blending=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true}){g->reset();upload(*g,0,0,1,1,{0x604080c0});ad(*g,6,tex0(mode,tcc));ad(*g,0,0x156);sprite(*g,0x60808080);const u32 shaded=expected(mode,tcc,0x604080c0,0x60808080);u32 out=shaded&0xff000000u;
        for(unsigned sh=0;sh<24;sh+=8)out|=std::min(255u,((shaded>>sh)&255)*(shaded>>24)/128)<<sh;
        blending &= g->pixels()[0]==out && g->blended_pixels()==1;}
    check("Source-alpha blending consumes TFX alpha and shaded RGB while preserving output alpha",blending);
    bool date=true;for(unsigned mode=0;mode<4;++mode)for(unsigned datm=0;datm<2;++datm){g->reset();upload(*g,0,0,1,1,{0x20406080});ad(*g,6,tex0(mode));ad(*g,0x47,0x4000|(datm<<15));ad(*g,0,0x116);sprite(*g,0x60808080);date &= g->texture_samples()==1 && g->pixel_writes()==datm;}
    check("Destination alpha still tests the old framebuffer independently of TFX source alpha",date);
    bool depth=true;for(unsigned mode=0;mode<4;++mode){g->reset();upload(*g,0,0,1,1,{0x20406080});ad(*g,6,tex0(mode));ad(*g,0x47,0x10000);ad(*g,0x4e,2);ad(*g,0,0x156);sprite(*g,0x60808080);depth &= g->texture_samples()==1 && !g->depth_writes() && !g->pixel_writes() && !g->blended_pixels();}
    check("A rejecting Z test suppresses all color/depth/blend work after TFX sampling",depth);
    bool masks=true;for(unsigned mode=0;mode<4;++mode){g->reset();upload(*g,0,0,1,1,{0x20406080});ad(*g,6,tex0(mode));ad(*g,0x4c,0x00ff00ff00010000ULL);ad(*g,0,0x116);sprite(*g,0x60808080);masks &= g->pixels()[0]==(expected(mode,true,0x20406080,0x60808080)&0xff00ff00u);}
    check("FRAME bit masks merge the shaded output without changing the texture or vertex",masks);
    g->reset();begin(*g,0,0,8,1);image(*g,{0x20406080,2,3,4});ad(*g,6,tex0(2));ad(*g,0,0x116);sprite(*g,0x60808080);const auto prefix=g->pixels()[0];image(*g,{5,6,7,8});
    check("TFX state and drawing between IMAGE packets preserve the live upload prefix/cursor",prefix==expected(2,true,0x20406080,0x60808080) && g->texture()[7]==8 && g->texture_uploads()==1);
    g->reset();upload(*g,0,0,1,1,{0x20406080});ad(*g,6,tex0(2));ad(*g,0,0x116);ad(*g,1,color(0x60808080));vertex(*g,0,0,0,0);g->push(tag(1,2,1),0x53);auto before=state(*g);bool atomic=!g->push(uv(1,1),1) && state(*g)==before && g->push(uv(1,1),xyz(1,1));
    check("REGLIST preflight retains TFX and cached UV before a corrected completing vertex",atomic && g->pixels()[0]==expected(2,true,0x20406080,0x60808080));
    prepare_gif_tfx_smoke(c,g,d);c.run(1000);check("Nested guest compares all four TFX/TCC columns to independent color/Z/texture oracles",verify_gif_tfx_smoke(c,*g,*d));
    prepare_gif_tfx_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("A late nested DMA failure rolls back upload, TFX state and every shaded surface; retry commits once",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_tfx_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_tfx_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_tfx_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_tfx_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("TFX guest preserves zero/stopped execution and matches step/budgets 1..20",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_tfx_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_tfx_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_tfx_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_tfx_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[4*64+4]^=1;negative &= !verify_gif_tfx_smoke(c,*g,*d);pix[4*64+4]^=1;
    auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[4*64+4]^=1;negative &= !verify_gif_tfx_smoke(c,*g,*d);z[4*64+4]^=1;
    prepare_gif_tfx_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_tfx_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, unseen texture, visible color/Z and changed guest data",negative);
    prepare_gif_texture_smoke(c,g,d);c.run(1000);check("Previous DECAL guest retains its complete color/depth/texture and work counts",verify_gif_texture_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

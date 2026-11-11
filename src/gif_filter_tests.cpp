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
bool rectangle(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h,unsigned u0,unsigned v0,unsigned u1,unsigned v1,u32 z=1){return vertex(g,x,y,u0,v0,z) && vertex(g,x+w,y+h,u1,v1,z);}
u64 clamp_config(unsigned um,unsigned vm,unsigned minu=0,unsigned maxu=0,unsigned minv=0,unsigned maxv=0){return um|(u64(vm)<<2)|(u64(minu)<<4)|(u64(maxu)<<14)|(u64(minv)<<24)|(u64(maxv)<<34);}
int down(int value){return value>=0 ? value/16:-((-value+15)/16);}
// Independent signed-delta form, rather than the sampler's positive weights.
u32 blend4(u32 a,u32 b,u32 c,u32 d,unsigned fu,unsigned fv){
    u32 out=0;for(unsigned sh=0;sh<32;sh+=8){const int aa=(a>>sh)&255,bb=(b>>sh)&255,cc=(c>>sh)&255,dd=(d>>sh)&255;
        const int top=aa+down((bb-aa)*int(fu)),bottom=cc+down((dd-cc)*int(fu));
        out|=u32(top+down((bottom-top)*int(fv)))<<sh;
    }return out;
}
unsigned address(int c,unsigned mode,unsigned lo,unsigned hi){
    if(mode==1)return c<0 ? 0:c>63 ? 63:unsigned(c);
    if(mode==2)return c<int(lo) ? lo:c>int(hi) ? hi:unsigned(c);
    const unsigned wrapped=unsigned((c%64+64)%64);if(mode==0)return wrapped;
    unsigned out=0;for(unsigned bit=0;bit<6;++bit)if((hi>>bit)&1 || (((lo>>bit)&1) && ((wrapped>>bit)&1)))out+=1u<<bit;return out;
}
u32 oracle(unsigned u,unsigned v,u64 cfg){
    // Positive bias makes floor((raw-8)/16) work at raw zero as well.
    const int x=int((u+8)/16)-1,y=int((v+8)/16)-1;const unsigned fu=(u+8)%16,fv=(v+8)%16;
    const auto at=[&](int a,int b){return encoded(address(a,unsigned(cfg&3),unsigned((cfg>>4)&1023),unsigned((cfg>>14)&1023)),address(b,unsigned((cfg>>2)&3),unsigned((cfg>>24)&1023),unsigned((cfg>>34)&1023)));};
    return blend4(at(x,y),at(x+1,y),at(x,y+1),at(x+1,y+1),fu,fv);
}
std::array<u32,2> reference(unsigned x,unsigned y){
    u32 out=0xff282018,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned phase=0;phase<4;++phase){const unsigned x0=4+phase*14,y0=4+row*26,p=phase*4;
        if(x<x0 || x>=x0+12 || y<y0 || y>=y0+20)continue;
        const unsigned a=p+16*(2*(x-x0)+1)/3,b=p+16*(2*(y-y0)+1)/5;
        if(!row)out=pattern((a+8)/16,(b+8)/16);
        else {
            const unsigned u=a/16,v=b/16,fu=a%16,fv=b%16;
            const unsigned r=16+15*u+15*fu/16,g=16+15*v+15*fv/16;
            const auto blue=[](unsigned i,unsigned j){return ((i/2+j/2)&1) ? 224u:48u;};
            const unsigned t=(blue(u,v)*(16-fu)+blue(u+1,v)*fu)/16;
            const unsigned d=(blue(u,v+1)*(16-fu)+blue(u+1,v+1)*fu)/16;
            out=0x80000000u|r|(g<<8)|(((t*(16-fv)+d*fv)/16)<<16);
        }z=100+100*row+phase;
    }
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> setup={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{5,8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(setup.size()),1,0,false),0xe}};for(auto q:setup)out.push_back(q);
    const auto p=tile();out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});
    std::vector<Quad> draws={{0x70000,0x47}};
    for(unsigned row=0;row<2;++row)for(unsigned phase=0;phase<4;++phase){const unsigned x=4+phase*14,y=4+row*26,z=100+row*100+phase,p=phase*4;
        for(Quad q:std::vector<Quad>{{row ? 0x60u:0u,0x14},{0x116,0},{color(0x60808080),1},{uv(8+p,8+p),3},{xyz(x,y,z),5},{uv(136+p,136+p),3},{xyz(x+12,y+20,z),5}})draws.push_back(q);}
    out.push_back({tag(unsigned(draws.size()),1,0,false),0xe});for(auto q:draws)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=147 || g.tags()!=4 || g.packets()!=1 || g.writes()!=80 || g.ad_writes()!=77 || g.reglist_writes()!=3 || g.image_qwords()!=64 || g.uploaded_pixels()!=256 || g.texture_uploads()!=1 || g.texture_samples()!=1920
        || g.vertices()!=19 || g.primitives()!=10 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.depth_writes()!=6017 || g.blended_pixels()
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(148,148) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0() || g.registers()[8]!=5 || g.registers()[0x14]!=0x60
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);
        if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(x<16 && y<16 ? pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_filter_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=147)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_filter_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==147 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_filter_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_filter_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF FILTER DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF FILTER GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF FILTER UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_filter_smoke(c,*g,*d);emit(context,ok ? "GIF FILTER SMOKE PASS":"GIF FILTER SMOKE FAIL");return ok;
}
TestStats gif_filter_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    const auto probe=[&](unsigned u,unsigned v){return rectangle(*g,0,0,1,1,u,v,u,v);};
    g->reset();bool fields=!g->registers()[0x14];for(unsigned n=0;n<1024;++n){g->push(tag(),0xe);const auto before=state(*g);const bool ok=g->push(n,0x14),valid=n==0 || n==0x60;fields &= ok==valid;if(!valid)fields &= state(*g)==before && g->push(0x60,0x14);}
    check("TEX1 accepts only equal base-level nearest or linear min/mag profiles; reset stays nearest",fields);
    bool bits=true;for(unsigned bit=0;bit<64;++bit){g->push(tag(),0xe);const auto before=state(*g);bits &= !g->push(0x60^(u64(1)<<bit),0x14) && state(*g)==before && g->push(0x60,0x14);}
    check("Every unsupported TEX1 field/unequal filter bit rejects atomically and corrected retry succeeds",bits);
    g->reset();upload(*g,0,0,2,2,{0,0x40404040,0x80808080,0xc0c0c0c0});ad(*g,0,0x116);ad(*g,0x14,0x60);bool centers=true;
    for(unsigned n=0;n<4;++n){probe(n&1 ? 24:8,n&2 ? 24:8);centers &= g->pixels()[0]==n*0x40404040u;}
    probe(16,16);check("Half-texel adjustment selects exact centers and the literal four-corner mean",centers && g->pixels()[0]==0x60606060);
    g->reset();upload(*g,0,0,2,2,{0,0x01010101,0x01010101,0x02020202});ad(*g,0,0x116);ad(*g,0x14,0x60);probe(16,16);
    check("Bilinear floors each horizontal row before vertical interpolation; it is not one four-tap average",g->pixels()[0]==0 && g->pixel_writes()==1);
    g->reset();const u32 a=0x00ff8001,b=0xff0080fe,cc=0x7f4080a5,dd=0x80c07f5a;upload(*g,0,0,2,2,{a,b,cc,dd});ad(*g,0,0x116);ad(*g,0x14,0x60);bool fractions=true;
    for(unsigned u=0;u<16;++u)for(unsigned v=0;v<16;++v)fractions &= probe(8+u,8+v) && g->pixels()[0]==blend4(a,b,cc,dd,u,v);
    check("All 256 U/V weight pairs match a signed-delta oracle for asymmetric increasing/decreasing RGBA",fractions);
    for(unsigned axis=0;axis<2;++axis){g->reset();ad(*g,0,0x116);ad(*g,0x14,0x60);bool corpus=true;
        for(unsigned batch=0;batch<32;++batch){std::vector<u32> tex(4096);for(unsigned n=0;n<2048;++n){const unsigned pair=batch*2048+n,x=axis ? n/32:2*(n%32),y=axis ? 2*(n%32):n/32;
                tex[y*64+x]=(pair/256)*0x01010101u;tex[(y+axis)*64+x+(axis ? 0:1)]=(pair%256)*0x01010101u;}
            corpus &= upload(*g,0,0,64,64,tex);
            for(unsigned n=0;n<2048;++n){const unsigned pair=batch*2048+n,x=axis ? n/32:2*(n%32),y=axis ? 2*(n%32):n/32;
                for(unsigned f=0;f<16;++f){const u32 value=((16-f)*(pair/256)+f*(pair%256))/16;
                    corpus &= probe(x*16+8+(axis ? 0:f),y*16+8+(axis ? f:0)) && g->pixels()[0]==value*0x01010101u;}}
        }
        check(axis ? "V linear interpolation exhausts every 65536 byte pair and all sixteen weights in every RGBA lane":"U linear interpolation exhausts every 65536 byte pair and all sixteen weights in every RGBA lane",corpus && g->texture_samples()==1048576 && g->texture_uploads()==32);
    }
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,0x14,0x60);bool edges=true;
    for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm){const u64 cfg=clamp_config(um,vm,12,43,21,53);ad(*g,8,cfg);
        for(unsigned u:{0u,1u,7u,8u,9u,15u,16u,17u,1007u,1008u,1015u,1016u,1023u,1024u,16383u})for(unsigned v:{0u,1u,7u,8u,9u,15u,16u,17u,1007u,1008u,1015u,1016u,1023u,1024u,16383u})
            edges &= probe(u,v) && g->pixels()[0]==oracle(u,v,cfg);}
    check("All sixteen address combinations independently map negative half-texel and upper-edge neighbors",edges);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,0x14,0x60);ad(*g,8,0);probe(0,0);
    check("REPEAT at UV zero wraps -1 neighbors to 63 before filtering all four corners",g->pixels()[0]==0x601f1f1f);
    bool clipped=true;for(unsigned phase=0;phase<16;++phase)for(unsigned mode=0;mode<4;++mode)for(bool reverse:{false,true}){g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,0x14,0x60);const u64 cfg=clamp_config(mode,(mode+1)%4,12,43,21,53);ad(*g,8,cfg);ad(*g,0x18,u64(8*16));ad(*g,0x40,u64(2)|(u64(5)<<16)|(u64(3)<<32)|(u64(6)<<48));
        vertex(*g,reverse ? 24:8,reverse ? 16:0,3+phase,7+phase);vertex(*g,reverse ? 8:24,reverse ? 0:16,1023+phase,1001+phase);
        for(unsigned y=3;y<=6;++y)for(unsigned x=2;x<=5;++x){const unsigned k=reverse ? 15-x:x,l=reverse ? 15-y:y;
            const unsigned u=((31-2*k)*(3+phase)+(2*k+1)*(1023+phase))/32,v=((31-2*l)*(7+phase)+(2*l+1)*(1001+phase))/32;
            clipped &= g->pixels()[y*64+x]==oracle(u,v,cfg);}
        clipped &= g->texture_samples()==16;
    }
    check("Four-bit interpolation weights preserve unclipped UV across XYOFFSET/scissor/reversed XY",clipped);
    bool directions=true;for(bool xy:{false,true})for(bool tex:{false,true}){g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,0x14,0x60);vertex(*g,xy ? 16:0,xy ? 16:0,tex ? 147:3,tex ? 155:11);vertex(*g,xy ? 0:16,xy ? 0:16,tex ? 3:147,tex ? 11:155);
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){const unsigned i=(xy!=tex) ? 15-x:x,j=(xy!=tex) ? 15-y:y;
            directions &= g->pixels()[y*64+x]==oracle((3*(31-2*i)+147*(2*i+1))/32,(11*(31-2*j)+155*(2*j+1))/32,5);}}
    check("Reversing XY and UV independently preserves affine bilinear sample direction",directions);
    bool completing=true;for(unsigned filter:{0u,0x60u}){g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);ad(*g,0x14,filter);vertex(*g,1,1,17,17);
        completing &= g->pixels()[0]==(filter ? 0x60000000u:encoded(1,1));}
    check("TEX1 changes between endpoints retain fractional UV and use the completing filter",completing);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);g->push(tag(),0xe);auto before=state(*g);bool retry=!g->push(0x20,0x14) && state(*g)==before && g->push(0x60,0x14);vertex(*g,1,1,17,17);
    check("Invalid mixed TEX1 preserves cached fractions; corrected linear retry samples once",retry && g->pixels()[0]==0x60000000u && g->texture_samples()==1);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,0x14,0x60);vertex(*g,0,0,15,15);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;vertex(*g,1,1,17,17);reset &= g->pixels()[0]==0x60000000u;g->reset();
    check("CPU reset retains filter/pending fractions; GS reset restores nearest and clears texture work",reset && !g->registers()[0x14] && !g->texture_samples());
    const u32 expected[4][2]={{0xfffdfdfd,0xfdfdfdfd},{0xff7f7f7f,0x7f7f7f7f},{0xffffffff,0xffffffff},{0xffffffff,0x7fffffff}};bool shading=true;
    for(unsigned mode=0;mode<4;++mode)for(unsigned tcc=0;tcc<2;++tcc){g->reset();upload(*g,0,0,2,1,{0,0xffffffff});ad(*g,0,0x116);ad(*g,0x14,0x60);ad(*g,6,tex0(mode,tcc));ad(*g,1,color(0xffffffff));probe(16,8);shading &= g->pixels()[0]==expected[mode][tcc];}
    check("Filtering precedes all TFX/TCC shading, including nonlinear saturation and alpha selection",shading);
    bool alpha=true;for(bool tcc:{false,true})for(unsigned raw:{15u,16u,17u}){g->reset();upload(*g,0,0,2,1,{0x40404040,0xc0404040});ad(*g,0,0x156);ad(*g,0x14,0x60);ad(*g,6,tex0(1,tcc));ad(*g,1,color(0x40808080));ad(*g,0x47,1|(5<<1)|(128<<4));ad(*g,0x49,1);ad(*g,0x4a,1);probe(raw,8);const bool pass=tcc && raw>=16;const unsigned a=8*raw,rgb=64*a/128;
        alpha &= g->pixel_writes()==unsigned(pass) && g->blended_pixels()==unsigned(pass) && g->texture_samples()==1 && g->pixels()[0]==(pass ? (a<<24)|(rgb*0x010101u):0xff000000u);}
    check("ATST/PABE use filtered alpha at the 127/128 boundary before FBA and RGB blending",alpha);
    g->reset();upload(*g,0,0,2,1,{0x40404040,0xc0404040});ad(*g,0,0x156);ad(*g,0x14,0x60);ad(*g,0x47,0x10000|(1<<17)|1|(5<<1)|(128<<4)|(2<<12));ad(*g,0x4e,2);rectangle(*g,0,0,1,1,15,8,15,8,123);
    check("Filtered alpha failure with ZB_ONLY updates depth while suppressing color/blending",g->depth()[0]==123 && g->depth_writes()==1 && !g->pixel_writes() && !g->blended_pixels() && g->texture_samples()==1);
    g->reset();ad(*g,0,6);ad(*g,0x14,0x60);ad(*g,1,color(0x12345678));probe(0,0);
    check("TME-off bypasses bilinear and keeps the untextured RGBA path",g->pixels()[0]==0x12345678 && !g->texture_samples());
    g->reset();ad(*g,0,0x116);ad(*g,0x14,0x60);vertex(*g,0,0,0,0);vertex(*g,4,4,16383,16383,1,true);rectangle(*g,0,0,0,4,0,0,16383,16383);rectangle(*g,100,100,4,4,0,0,16383,16383);
    check("ADC, degenerate and off-target linear sprites skip all filtering work safely",g->skipped_primitives()==1 && g->primitives()==3 && !g->texture_samples());
    g->reset();begin(*g,0,0,4,2);image(*g,{0x40404040,0xc0c0c0c0,3,4});ad(*g,0,0x116);ad(*g,0x14,0x60);probe(16,8);const u32 prefix=g->pixels()[0];image(*g,{5,6,7,8});
    check("Bilinear reads committed IMAGE prefixes immediately without advancing the live upload cursor",prefix==0x80808080 && g->texture()[64+3]==8 && g->texture_uploads()==1);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,0x14,0x60);vertex(*g,0,0,15,15);g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(17,17),1) && state(*g)==before && g->push(uv(17,17),xyz(1,1));
    check("REGLIST preflight preserves filter and fractions before malformed XYZ; corrected data filters once",atomic && g->pixels()[0]==0x60000000u && g->texture_samples()==1);
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);
    put(c,data,tag(4),0xe);put(c,data+16,0x60,0x14);put(c,data+32,uv(17,17),3);put(c,data+48,xyz(1,1),5);put(c,data+64,0x20,0x14);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,5);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+64,8,0x60);
    check("DMA rolls back filter changes, pending UV and filtered targets after late TEX1 failure; retry succeeds",atomic && c.write(GifDma::chcr_address,4,0x101) && g->pixels()[0]==0x60000000u && g->texture_samples()==1);
    prepare_gif_filter_smoke(c,g,d);c.run(1000);check("Nested nearest/linear guest matches independent complete color/Z/texture and exact work counts",verify_gif_filter_smoke(c,*g,*d));
    prepare_gif_filter_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested failure rolls back IMAGE, mixed filtering and every target; corrected retry matches frame",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_filter_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_filter_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_filter_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_filter_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Filter guest matches step/budgets 1..20 and preserves zero/stopped device work",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_filter_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_filter_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_filter_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_filter_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[30*64+4]^=1;negative &= !verify_gif_filter_smoke(c,*g,*d);pix[30*64+4]^=1;auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[30*64+4]^=1;negative &= !verify_gif_filter_smoke(c,*g,*d);z[30*64+4]^=1;
    prepare_gif_filter_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_filter_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, changed guest data, unseen texture and visible filtered color/Z",negative);
    prepare_gif_uv_smoke(c,g,d);c.run(1000);check("Previous fractional nearest guest retains complete surfaces, hashes and exact work counts",verify_gif_uv_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

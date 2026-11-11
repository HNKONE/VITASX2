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
bool rectangle(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h,unsigned u0,unsigned v0,unsigned u1,unsigned v1,u32 z=1){
    return vertex(g,x,y,u0,v0,z) && vertex(g,x+w,y+h,u1,v1,z);
}
u64 clamp_config(unsigned um,unsigned vm,unsigned minu=0,unsigned maxu=0,unsigned minv=0,unsigned maxv=0){return um|(u64(vm)<<2)|(u64(minu)<<4)|(u64(maxu)<<14)|(u64(minv)<<24)|(u64(maxv)<<34);}
unsigned address(unsigned c,unsigned mode,unsigned lo,unsigned hi){
    if(mode==0)return c%64;
    if(mode==1)return c<64 ? c:63;
    if(mode==2)return c<lo ? lo:c>hi ? hi:c;
    unsigned out=0;for(unsigned bit=0;bit<6;++bit)if((hi>>bit)&1 || (((lo>>bit)&1) && ((c>>bit)&1)))out+=1u<<bit;return out;
}
std::array<u32,2> reference(unsigned x,unsigned y){
    u32 out=0xff282018,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned phase=0;phase<4;++phase){
        const unsigned x0=4+phase*14,y0=4+row*26,p=phase*4;
        if(x<x0 || x>=x0+12 || y<y0 || y>=y0+20)continue;
        const unsigned i=x-x0,j=y-y0;
        const unsigned u=row ? (3*(128+p)-16*(2*i+1))/48:(3*p+16*(2*i+1))/48;
        const unsigned v=row ? (5*(128+p)-16*(2*j+1))/80:(5*p+16*(2*j+1))/80;
        out=pattern(u,v);z=100+row*100+phase;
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
        for(Quad q:std::vector<Quad>{{0x116,0},{color(0x60808080),1},{uv(row ? 128+p:p,row ? 128+p:p),3},{xyz(x,y,z),5},{uv(row ? p:128+p,row ? p:128+p),3},{xyz(x+12,y+20,z),5}})draws.push_back(q);}
    out.push_back({tag(unsigned(draws.size()),1,0,false),0xe});for(auto q:draws)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=139 || g.tags()!=4 || g.packets()!=1 || g.writes()!=72 || g.ad_writes()!=69 || g.reglist_writes()!=3 || g.image_qwords()!=64 || g.uploaded_pixels()!=256 || g.texture_uploads()!=1 || g.texture_samples()!=1920
        || g.vertices()!=19 || g.primitives()!=10 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.depth_writes()!=6017 || g.blended_pixels()
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(12,12) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0() || g.registers()[8]!=5
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);
        if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(x<16 && y<16 ? pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_uv_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=139)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_uv_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==139 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_uv_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_uv_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF UV DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF UV GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF UV UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_uv_smoke(c,*g,*d);emit(context,ok ? "GIF UV SMOKE PASS":"GIF UV SMOKE FAIL");return ok;
}
TestStats gif_uv_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    for(unsigned wire=0;wire<3;++wire){g->reset();bool corpus=true;
        for(unsigned n=0;n<16384;++n){if(wire==0)corpus &= ad(*g,3,uv(n,16383-n));
            else corpus &= g->push(tag(1,1,wire==2 ? 1:0),3) && g->push(wire==2 ? uv(n,16383-n):u64(n)|(u64(16383-n)<<32),wire==2 ? ~u64(0):0);
            corpus &= g->registers()[3]==uv(n,16383-n);}
        const char* names[]={"A+D UV retains every fourteen-bit U/V value including all sixteen fractions","PACKED UV retains every fourteen-bit U/V value in separate 32-bit lanes","REGLIST UV retains every fourteen-bit U/V value and ignores odd high padding"};check(names[wire],corpus);
    }
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);bool constants=true;
    for(unsigned mode:{0u,1u}){ad(*g,8,clamp_config(mode,mode));for(unsigned n=0;n<16384;++n){constants &= rectangle(*g,0,0,1,1,n,16383-n,n,16383-n);const unsigned u=n/16,v=(16383-n)/16;constants &= g->pixels()[0]==encoded(mode ? std::min(63u,u):u%64,mode ? std::min(63u,v):v%64);}}
    check("Constant nearest UV exhausts the complete 10.4 range through REPEAT and CLAMP",constants && g->texture_samples()==32768);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);rectangle(*g,0,0,3,1,15,0,17,0);
    check("Literal 15/16 to 17/16 span samples texels 0,1,1 instead of truncating endpoints early",g->pixels()[0]==encoded(0,0) && g->pixels()[1]==encoded(1,0) && g->pixels()[2]==encoded(1,0));
    for(unsigned axis=0;axis<2;++axis){g->reset();bool phases=upload(*g,0,0,64,64,surface()) && ad(*g,0,0x116) && ad(*g,8,0);
        for(unsigned integral:{0u,63u,1022u})for(unsigned a=0;a<16;++a)for(unsigned b=0;b<16;++b)for(unsigned w:{1u,3u,7u,64u})for(bool reverse_xy:{false,true})for(bool reverse_uv:{false,true}){
            unsigned first=16*integral+a,last_uv=16*(integral+1)+b;if(reverse_uv)std::swap(first,last_uv);
            const unsigned first_xy=reverse_xy ? w:0,last_xy=reverse_xy ? 0:w;
            phases &= vertex(*g,axis ? 0:first_xy,axis ? first_xy:0,axis ? 15:first,axis ? first:15)
                && vertex(*g,axis ? 1:last_xy,axis ? last_xy:1,axis ? 15:last_uv,axis ? last_uv:15);
            for(unsigned n=0;n<w;++n){const unsigned k=reverse_xy ? w-1-n:n;
                const unsigned texel=((2*w-2*k-1)*first+(2*k+1)*last_uv)/(32*w);
                phases &= g->pixels()[axis ? n*64:n]==encoded(axis ? 0:texel%64,axis ? texel%64:0);}
        }
        check(axis ? "V fractions exhaust 16x16 endpoint phases across scale, reversed XY/UV and coordinate limits":"U fractions exhaust 16x16 endpoint phases across scale, reversed XY/UV and coordinate limits",phases && g->texture_samples()==230400);
    }
    bool regions=true;g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);
    for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm){ad(*g,8,clamp_config(um,vm,12,43,21,53));for(unsigned n:{0u,1u,7u,8u,15u,16u,17u,1007u,1008u,1023u,1024u,16383u}){
        regions &= rectangle(*g,0,0,1,1,n,16383-n,n,16383-n) && g->pixels()[0]==encoded(address(n/16,um,12,43),address((16383-n)/16,vm,21,53));}}
    check("All sixteen U/V address modes run after the final fractional nearest floor at region/texture edges",regions);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);g->push(tag(),0xe);auto before=state(*g);bool retry=!g->push(uv(17,17)|(u64(1)<<14),3) && state(*g)==before && g->push(uv(17,17),3);kick(*g,1,1);
    check("Reserved UV rejection preserves cached fractional first endpoint for a corrected retry",retry && g->pixels()[0]==encoded(1,1));
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);bool packed=g->push(tag(2,2,0),0x53) && g->push(15|(u64(15)<<32),0) && g->push(0,0)
        && g->push(17|(u64(17)<<32),0) && g->push(16|(u64(16)<<32),0);
    check("A direct PACKED UV/XYZ stream caches fractions and draws the boundary texel once",packed && g->pixels()[0]==encoded(1,1) && g->texture_samples()==1 && g->reglist_writes()==0);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);bool list=g->push(tag(2,2,1),0x53) && g->push(uv(15,15),xyz(0,0)) && g->push(uv(17,17),xyz(1,1));
    check("A direct REGLIST UV/XYZ stream preserves fractional endpoints through both values",list && g->pixels()[0]==encoded(1,1) && g->texture_samples()==1 && g->reglist_writes()==4);
    bool clipped=true;for(unsigned phase=0;phase<16;++phase)for(bool reverse:{false,true}){g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,8,0);ad(*g,0x18,u64(8*16));ad(*g,0x40,u64(2)|(u64(5)<<16)|(u64(3)<<32)|(u64(6)<<48));
        vertex(*g,reverse ? 24:8,reverse ? 16:0,15+phase,31-phase);vertex(*g,reverse ? 8:24,reverse ? 0:16,1041+phase,1071-phase);
        for(unsigned y=3;y<=6;++y)for(unsigned x=2;x<=5;++x){const unsigned k=reverse ? 15-x:x,l=reverse ? 15-y:y;
            const unsigned u=((31-2*k)*(15+phase)+(2*k+1)*(1041+phase))/512,v=((31-2*l)*(31-phase)+(2*l+1)*(1071-phase))/512;
            clipped &= g->pixels()[y*64+x]==encoded(u%64,v%64);
        }
        clipped &= g->texture_samples()==16;
    }
    check("Fractional UV keeps original XYOFFSET/scissor mapping and reversed screen directions",clipped);
    bool strict=true;g->reset();ad(*g,0,0x116);ad(*g,3,uv(15,15));for(unsigned reg:{0u,5u,0x14u}){g->push(tag(),0xe);before=state(*g);const u64 bad=reg==0 ? 0x16:reg==5 ? xyz(0,0)|1:1;
        strict &= !g->push(bad,reg) && state(*g)==before && g->push(reg==0 ? 0x116:reg==5 ? xyz(0,0):0,reg);}
    check("Fractional UV retains strict fractional XY, STQ and unsupported TEX1 profile rejection",strict);
    bool alpha=true;for(unsigned a:{15u,16u}){g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x156);ad(*g,0x47,1|(5<<1)|(128<<4));ad(*g,0x49,1);ad(*g,0x4a,1);rectangle(*g,0,0,1,1,a,0,a+1,0);const bool pass=a==16;
        alpha &= g->texture_samples()==1 && g->pixel_writes()==unsigned(pass) && g->blended_pixels()==unsigned(pass) && g->pixels()[0]==(pass ? encoded(1,0):0xff000000u);}
    check("Fractional nearest selection determines ATST/PABE alpha before FBA",alpha);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,6,tex0(0));ad(*g,1,color(0x80808080));ad(*g,0x4e,2);ad(*g,0x47,0x70000);rectangle(*g,0,0,1,1,15,15,17,17,123);
    check("Fractional nearest sample feeds the existing MODULATE and completing-vertex depth stages",g->pixels()[0]==encoded(1,1) && g->depth()[0]==123 && g->depth_writes()==1);
    g->reset();ad(*g,0,6);ad(*g,1,color(0x12345678));rectangle(*g,0,0,1,1,16383,16383,1,1);
    check("TME-off ignores all fractional UV without sampling",g->pixels()[0]==0x12345678 && !g->texture_samples());
    g->reset();ad(*g,0,0x116);vertex(*g,0,0,15,15);vertex(*g,4,4,17,17,1,true);rectangle(*g,0,0,0,4,0,0,16383,16383);rectangle(*g,100,100,4,4,0,0,16383,16383);
    check("ADC, zero-width and off-target fractional sprites do no sampling or invalid division",g->skipped_primitives()==1 && g->primitives()==3 && !g->pending_vertices() && !g->texture_samples());
    g->reset();begin(*g,0,0,8,1);image(*g,{0x80204060,0x804080c0,3,4});ad(*g,0,0x116);rectangle(*g,0,0,1,1,15,0,17,0);const auto prefix=g->pixels()[0];image(*g,{5,6,7,8});
    check("Fractional sampling sees committed IMAGE prefixes without changing the upload cursor",prefix==0x804080c0 && g->texture()[7]==8 && g->texture_uploads()==1);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;vertex(*g,1,1,17,17);reset &= g->pixels()[0]==encoded(1,1);g->reset();
    check("CPU reset retains pending fractional UV; GS reset clears it and all texture state",reset && !g->pending_vertices() && !g->texture_samples() && !g->registers()[3]);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(17,17),1) && state(*g)==before && g->push(uv(17,17),xyz(1,1));
    check("REGLIST preflight rolls back fractional UV before malformed XYZ; corrected quadword draws once",atomic && g->pixels()[0]==encoded(1,1) && g->texture_samples()==1);
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,15,15);
    put(c,data,tag(3),0xe);put(c,data+16,uv(17,17),3);put(c,data+32,xyz(1,1),5);put(c,data+48,u64(1)<<14,3);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+48,8,uv(17,17));
    check("Late DMA failure restores cached fractions, current UV, sampled targets and counters; retry commits",atomic && c.write(GifDma::chcr_address,4,0x101) && g->pixels()[0]==encoded(1,1) && g->texture_samples()==1);
    prepare_gif_uv_smoke(c,g,d);c.run(1000);check("Nested fractional guest matches independent complete color/Z/texture and exact work counts",verify_gif_uv_smoke(c,*g,*d));
    prepare_gif_uv_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested failure rolls back IMAGE, fractional drawing and targets; corrected retry matches frame",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_uv_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_uv_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_uv_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_uv_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Fractional guest matches step/budgets 1..20 and preserves zero/stopped device work",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_uv_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_uv_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_uv_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_uv_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[4*64+4]^=1;negative &= !verify_gif_uv_smoke(c,*g,*d);pix[4*64+4]^=1;auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[4*64+4]^=1;negative &= !verify_gif_uv_smoke(c,*g,*d);z[4*64+4]^=1;
    prepare_gif_uv_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_uv_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, changed guest data, unseen texture and visible color/Z",negative);
    prepare_gif_address_smoke(c,g,d);c.run(1000);check("Previous integer-UV addressing guest retains complete surfaces, hashes and work counts",verify_gif_address_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

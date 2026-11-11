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
u64 clamp_config(unsigned um,unsigned vm,unsigned minu=0,unsigned maxu=0,unsigned minv=0,unsigned maxv=0){
    return um|(u64(vm)<<2)|(u64(minu)<<4)|(u64(maxu)<<14)|(u64(minv)<<24)|(u64(maxv)<<34);
}
u64 selected(unsigned um,unsigned vm){return clamp_config(um,vm,um==2 ? 16:um==3 ? 15:0,um==2 ? 47:um==3 ? 32:0,vm==3 ? 7:0,vm==3 ? 16:0);}
u32 pattern(unsigned u,unsigned v){return 0x80000000u|(16+3*u)|((16+7*v)<<8)|((((u/8+v/4)&1) ? 224u:48u)<<16);}
u32 encoded(unsigned u,unsigned v){return (((u+v)&1 ? 128u:64u)<<24)|u|(v<<8)|((u^v)<<16);}
std::vector<u32> tile(){std::vector<u32> p;for(unsigned v=0;v<32;++v)for(unsigned u=0;u<64;++u)p.push_back(pattern(u,v));return p;}
std::vector<u32> surface(){std::vector<u32> p;for(unsigned v=0;v<64;++v)for(unsigned u=0;u<64;++u)p.push_back(encoded(u,v));return p;}
bool rectangle(GifGs& g,unsigned x,unsigned y,unsigned w,unsigned h,unsigned u0,unsigned v0,unsigned u1,unsigned v1,u32 z=1){
    return vertex(g,x,y,u0,v0,z) && vertex(g,x+w,y+h,u1,v1,z);
}
// Reference uses remainder/branches and individual bits, independently of sampler.
unsigned address(unsigned c,unsigned mode,unsigned lo,unsigned hi){
    if(mode==0)return c%64;
    if(mode==1)return c<64 ? c:63;
    if(mode==2)return c<lo ? lo:c>hi ? hi:c;
    unsigned out=0;for(unsigned bit=0;bit<6;++bit)if((hi>>bit)&1 || (((lo>>bit)&1) && ((c>>bit)&1)))out+=1u<<bit;return out;
}
std::array<u32,2> reference(unsigned x,unsigned y){
    u32 out=0xff282018,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned mode=0;mode<4;++mode){
        const unsigned x0=4+mode*14,y0=4+row*26;
        if(x<x0 || x>=x0+12 || y<y0 || y>=y0+20)continue;
        const unsigned raw=4+8*(x-x0),rv=(8*(y-y0)+4)/5;
        // Specialize the exact eight rectangles instead of calling address().
        unsigned u=raw;
        if(mode==0)u=raw%64;
        if(mode==1 && u>63)u=63;
        if(mode==2)u=raw<16 ? 16:raw>47 ? 47:raw;
        if(mode==3)u=32+raw%16;
        const unsigned v=row ? 16+rv%8:rv;
        out=pattern(u,v);z=100+100*row+mode;
    }
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> setup={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{5,8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{64|(u64(32)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(setup.size()),1,0,false),0xe}};for(auto q:setup)out.push_back(q);
    const auto p=tile();for(unsigned block=0;block<8;++block){out.push_back({tag(64,0,2,false),0});for(unsigned n=block*256;n<(block+1)*256;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});}
    std::vector<Quad> draws={{0x70000,0x47}};
    for(unsigned row=0;row<2;++row)for(unsigned mode=0;mode<4;++mode){const unsigned x=4+mode*14,y=4+row*26,z=100+100*row+mode;
        for(Quad q:std::vector<Quad>{{selected(mode,row ? 3:1),8},{0x116,0},{color(0x60808080),1},{uv(0,0),3},{xyz(x,y,z),5},{uv(96,32),3},{xyz(x+12,y+20,z),5}})draws.push_back(q);}
    out.push_back({tag(unsigned(draws.size()),1,0,false),0xe});for(auto q:draws)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=602 || g.tags()!=11 || g.packets()!=1 || g.writes()!=80 || g.ad_writes()!=77 || g.reglist_writes()!=3 || g.image_qwords()!=512 || g.uploaded_pixels()!=2048 || g.texture_uploads()!=1 || g.texture_samples()!=1920
        || g.vertices()!=19 || g.primitives()!=10 || g.skipped_primitives() || g.pixel_writes()!=6017 || g.depth_writes()!=6017 || g.blended_pixels()
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(96,32) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0() || g.registers()[8]!=selected(3,3)
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);
        if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=(y<32 ? pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_address_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=602)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_address_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==602 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_address_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_address_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF ADDRESS DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF ADDRESS GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF ADDRESS UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_address_smoke(c,*g,*d);emit(context,ok ? "GIF ADDRESS SMOKE PASS":"GIF ADDRESS SMOKE FAIL");return ok;
}
TestStats gif_address_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    g->reset();bool modes=g->registers()[8]==5;for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm){const u64 cfg=clamp_config(um,vm,12,43,5,56);modes &= ad(*g,8,cfg) && g->registers()[8]==cfg;}
    check("Reset keeps CLAMP/CLAMP; all sixteen independent U/V address-mode combinations retain",modes);
    bool latent=true;g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);
    for(unsigned n=0;n<1024;++n){const u64 cfg=clamp_config(n&1,(n>>1)&1,n,1023-n,1023-n,n);latent &= ad(*g,8,cfg) && g->registers()[8]==cfg && rectangle(*g,0,0,1,1,64,64,64,64);
        latent &= g->pixels()[0]==encoded((n&1) ? 63:0,((n>>1)&1) ? 63:0);}
    check("REPEAT/CLAMP preserve all ignored ten-bit region fields without using them as addresses",latent);
    bool bounds=true;g->reset();for(unsigned axis=0;axis<2;++axis)for(unsigned mode=2;mode<4;++mode)for(unsigned lo=0;lo<64;++lo)for(unsigned hi=0;hi<64;++hi){const u64 cfg=axis ? clamp_config(1,mode,0,0,lo,hi):clamp_config(mode,1,lo,hi);
        g->push(tag(),0xe);const auto before=state(*g);const bool ok=g->push(cfg,8),valid=mode==3 || lo<=hi;bounds &= ok==valid;if(!valid)bounds &= state(*g)==before && g->push(5,8);}
    check("Every region interval and every AND/OR pair validate independently; inverted clamp intervals reject",bounds);
    bool reserved=true;g->reset();ad(*g,0,0x116);vertex(*g,0,0,7,11);for(unsigned bit=44;bit<64;++bit){g->push(tag(),0xe);const auto before=state(*g);reserved &= !g->push(5|(u64(1)<<bit),8) && state(*g)==before && g->push(5,8);}
    check("Reserved CLAMP high bits reject atomically while retaining the pending sprite and UV",reserved && g->pending_vertices()==1);
    bool outside=true;for(unsigned axis=0;axis<2;++axis)for(unsigned mode=2;mode<4;++mode)for(unsigned field=0;field<2;++field)for(unsigned bit=6;bit<10;++bit){g->reset();const unsigned shift=(axis ? 24:4)+10*field;const u64 cfg=clamp_config(axis ? 1:mode,axis ? mode:1)|(u64(1)<<(shift+bit));g->push(tag(),0xe);const auto before=state(*g);outside &= !g->push(cfg,8) && state(*g)==before && g->push(5,8);}
    check("Active region bounds/masks/fixes beyond 63 reject before any out-of-slot texture access",outside);
    g->reset();const u64 hidden=clamp_config(0,1,900,12,700,400);ad(*g,8,hidden);g->push(tag(),0xe);auto before=state(*g);bool activation=!g->push((hidden&~u64(3))|2,8) && state(*g)==before && g->push(clamp_config(2,1,12,43,700,400),8);
    check("Activating invalid latent fields rejects the whole CLAMP write; corrected bounds retain ignored V fields",activation && g->registers()[8]==clamp_config(2,1,12,43,700,400));
    g->reset();bool corpus=upload(*g,0,0,64,64,surface()) && ad(*g,0,0x116);
    for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm){corpus &= ad(*g,8,clamp_config(um,vm,12,43,21,53));for(unsigned n=0;n<1024;++n){corpus &= rectangle(*g,0,0,1,1,n,1023-n,n,1023-n);
        corpus &= g->pixels()[0]==encoded(address(n,um,12,43),address(1023-n,vm,21,53));}}
    check("Every integer UV 0..1023 selects independent U/V texels for all sixteen mixed modes",corpus && g->texture_samples()==16384);
    for(unsigned axis=0;axis<2;++axis){g->reset();bool pairs=upload(*g,0,0,64,64,surface()) && ad(*g,0,0x116);
        for(unsigned mask=0;mask<64;++mask)for(unsigned fix=0;fix<64;++fix){pairs &= ad(*g,8,axis ? clamp_config(1,3,0,0,mask,fix):clamp_config(3,1,mask,fix));pairs &= rectangle(*g,0,0,axis ? 1:64,axis ? 64:1,0,0,axis ? 0:64,axis ? 64:0);
            for(unsigned n=0;n<64;++n){const unsigned a=address(n,3,mask,fix);pairs &= g->pixels()[axis ? n*64:n]==encoded(axis ? 0:a,axis ? a:0);}}
        check(axis ? "V REGION_REPEAT exhausts every 64x64 mask/fix pair and all 64 input residues":"U REGION_REPEAT exhausts every 64x64 mask/fix pair and all 64 input residues",pairs && g->texture_samples()==262144 && g->texture_uploads()==1);
    }
    for(unsigned axis=0;axis<2;++axis){g->reset();bool intervals=upload(*g,0,0,64,64,surface()) && ad(*g,0,0x116);
        for(unsigned lo=0;lo<64;++lo)for(unsigned hi=lo;hi<64;++hi){intervals &= ad(*g,8,axis ? clamp_config(1,2,0,0,lo,hi):clamp_config(2,1,lo,hi));intervals &= rectangle(*g,0,0,axis ? 1:64,axis ? 64:1,0,0,axis ? 0:64,axis ? 64:0);
            for(unsigned n=0;n<64;++n){const unsigned a=address(n,2,lo,hi);intervals &= g->pixels()[axis ? n*64:n]==encoded(axis ? 0:a,axis ? a:0);}}
        check(axis ? "V REGION_CLAMP exhausts all 2080 ordered intervals and every 64-texel input":"U REGION_CLAMP exhausts all 2080 ordered intervals and every 64-texel input",intervals && g->texture_samples()==133120);
    }
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,8,clamp_config(3,3,45,21,42,19));rectangle(*g,0,0,1,1,1023,1023,1023,1023);
    check("REGION_REPEAT uses bitwise OR even when mask and fix overlap; high UV bits do not leak",g->pixels()[0]==encoded(61,59));
    bool wires=true;for(unsigned fmt=0;fmt<2;++fmt){g->reset();const auto old=state(*g);wires &= !g->push(tag(1,1,fmt),8) && state(*g)==old;}
    check("CLAMP remains A+D only; direct PACKED/REGLIST descriptor 8 stays unsupported",wires);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,64,64);ad(*g,8,clamp_config(0,0));vertex(*g,1,1,64,64);
    check("Changing CLAMP between sprite endpoints retains cached UV and applies the completing state",g->pixels()[0]==encoded(0,0) && !g->pending_vertices() && g->vertices()==2);
    c.attach_gif(g);before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();
    check("CPU reset retains addressing/texture state; GS reset restores CLAMP/CLAMP and clears texture work",reset && g->registers()[8]==5 && !g->texture_samples() && !g->uploaded_pixels() && !g->pending_vertices());
    bool clipped=true;for(unsigned um=0;um<4;++um)for(unsigned vm=0;vm<4;++vm)for(bool reverse:{false,true}){g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,8,clamp_config(um,vm,12,43,21,53));ad(*g,0x18,u64(8*16));ad(*g,0x40,u64(2)|(u64(5)<<16)|(u64(3)<<32)|(u64(6)<<48));
        vertex(*g,reverse ? 24:8,reverse ? 16:0,0,0);vertex(*g,reverse ? 8:24,reverse ? 0:16,96,96);
        for(unsigned y=3;y<=6;++y)for(unsigned x=2;x<=5;++x){
            const unsigned u=reverse ? 93-6*x:3+6*x,v=reverse ? 93-6*y:3+6*y;
            clipped &= g->pixels()[y*64+x]==encoded(address(u,um,12,43),address(v,vm,21,53));
        }
        clipped &= g->texture_samples()==16;
    }
    check("XYOFFSET/scissor/reversed XY apply address modes after the original unclipped affine UV",clipped);
    g->reset();ad(*g,8,clamp_config(3,3,63,63,63,63));ad(*g,0,6);ad(*g,1,color(0x12345678));rectangle(*g,0,0,1,1,1023,1023,1023,1023);
    check("TME-off sprites do not address or sample texture regardless of current CLAMP",g->pixels()[0]==0x12345678 && !g->texture_samples());
    bool alpha=true;for(unsigned mode=0;mode<4;++mode){g->reset();upload(*g,0,0,64,64,surface());ad(*g,8,selected(mode,1));ad(*g,0,0x156);ad(*g,0x47,1|(5<<1)|(128<<4));ad(*g,0x49,1);ad(*g,0x4a,1);rectangle(*g,0,0,1,1,64,0,64,0);const bool pass=mode==1 || mode==2;
        alpha &= g->texture_samples()==1 && g->pixel_writes()==unsigned(pass) && g->blended_pixels()==unsigned(pass) && g->pixels()[0]==(pass ? encoded(mode==1 ? 63:47,0):0xff000000u);}
    check("Mapped texel alpha reaches ATST/PABE before FBA; address selection can change fragment acceptance",alpha);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,8,clamp_config(3,3,7,16,7,24));ad(*g,6,tex0(0));ad(*g,1,color(0x80808080));ad(*g,0,0x116);rectangle(*g,0,0,1,1,64,64,64,64);
    check("Texture address selection precedes TFX and uses the selected uploaded RGBA word",g->pixels()[0]==encoded(16,24));
    g->reset();begin(*g,0,0,8,1);image(*g,{0x80402010,2,3,4});ad(*g,8,clamp_config(0,0));ad(*g,0,0x116);rectangle(*g,0,0,1,1,64,64,64,64);const u32 prefix=g->pixels()[0];image(*g,{5,6,7,8});
    check("Address state changes/drawing between IMAGE packets preserve prefix visibility and the upload cursor",prefix==0x80402010 && g->texture()[7]==8 && g->texture_uploads()==1);
    g->reset();upload(*g,0,0,64,64,surface());ad(*g,0,0x116);ad(*g,8,clamp_config(0,0));vertex(*g,0,0,64,64);g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(64,64),1) && state(*g)==before && g->push(uv(64,64),xyz(1,1));
    check("REGLIST preflight keeps CLAMP and pending UV intact before corrected textured completion",atomic && g->pixels()[0]==encoded(0,0));
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);upload(*g,0,0,64,64,surface());ad(*g,0,0x116);vertex(*g,0,0,64,64);
    put(c,data,tag(3,1,0),0xe);put(c,data+16,clamp_config(0,0),8);put(c,data+32,xyz(1,1),5);put(c,data+48,clamp_config(2,1,0,64),8);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==before;c.write(data+48,8,5);
    check("DMA rolls back an addressing change and sampled pending sprite after late invalid CLAMP; retry commits",atomic && c.write(GifDma::chcr_address,4,0x101) && g->pixels()[0]==encoded(0,0) && g->registers()[8]==5);
    prepare_gif_address_smoke(c,g,d);c.run(1000);check("Nested addressing guest matches independent complete color/Z/texture and exact counters",verify_gif_address_smoke(c,*g,*d));
    prepare_gif_address_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested failure rolls back the entire multi-IMAGE upload, modes and targets; retry succeeds",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_address_smoke(c,g,d);c.run(1000);const auto final=full(c,*g,*d);bool budgets=true;prepare_gif_address_smoke(c,g,d);before=state(*g);c.run(0);budgets &= state(*g)==before && !c.instructions && !d->qwords();c.stop=Stop::Cancelled;before=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==before;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_address_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==final;}
    prepare_gif_address_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Address guest matches step/budgets 1..20 and preserves zero/stopped device work",budgets && full(c,*g,*d)==final);
    bool negative=verify_gif_address_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_address_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_address_smoke(c,*g,*d);c.attach_gif_dma(d);
    auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[4095]^=1;negative &= !verify_gif_address_smoke(c,*g,*d);tex[4095]^=1;auto& pix=const_cast<std::array<u32,4096>&>(g->pixels());pix[4*64+4]^=1;negative &= !verify_gif_address_smoke(c,*g,*d);pix[4*64+4]^=1;auto& z=const_cast<std::array<u32,4096>&>(g->depth());z[4*64+4]^=1;negative &= !verify_gif_address_smoke(c,*g,*d);z[4*64+4]^=1;
    prepare_gif_address_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_address_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, changed uploaded data, unseen texture and visible color/Z",negative);
    prepare_gif_tfx_smoke(c,g,d);c.run(1000);check("Previous four-function guest retains complete surfaces, hashes and exact work counts",verify_gif_tfx_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

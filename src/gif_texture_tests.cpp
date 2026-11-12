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
u64 tex0(bool tcc=true){return 128|(u64(1)<<14)|(u64(6)<<26)|(u64(6)<<30)|(u64(tcc)<<34)|(u64(1)<<35);}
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
u32 pattern(unsigned u,unsigned v){return (((u+v)&1 ? 128u:64u)<<24)|(16+14*u)|((16+14*v)<<8)|((((u/4+v/4)&1) ? 224u:48u)<<16);}
std::vector<u32> tile(){std::vector<u32> p;for(unsigned v=0;v<16;++v)for(unsigned u=0;u<16;++u)p.push_back(pattern(u,v));return p;}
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
std::array<u32,2> reference(unsigned x,unsigned y){
    u32 out=0xff282018,z=0;
    if(x>=8 && x<56 && y>=8 && y<40){out=pattern((2*x-15)/6,(2*y-15)/4);z=100;}
    if(x>=20 && x<60 && y>=26 && y<54){const u32 p=pattern((2*x-39)/5,2*(2*y-51)/7);u32 mixed=0x40000000;for(unsigned sh=0;sh<24;sh+=8)mixed|=((((p>>sh)&255)+((out>>sh)&255))/2)<<sh;out=mixed;z=200;}
    if(x>=8 && x<56 && y>=56 && y<60){out=0xffe0f050;z=300;}
    if(x==60 && y==60){out=0xffe0f050;z=0xffffffff;}return {out,z};
}
std::vector<Quad> packet(){
    const std::vector<Quad> setup={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0x30000,0x47},{2,0x4e},{0x44,0x42},{1,0x46},{0,0x49},{0,0x4a},{tex0(),6},{5,8},{0,0x14},
        {bitblt(),0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5}};
    std::vector<Quad> out={{tag(unsigned(setup.size()),1,0,false),0xe}};for(auto q:setup)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});auto p=tile();for(unsigned n=0;n<256;n+=4)out.push_back({u64(p[n])|(u64(p[n+1])<<32),u64(p[n+2])|(u64(p[n+3])<<32)});
    const std::vector<Quad> draws={{0x70000,0x47},{0x116,0},{color(0xff000000),1},{uv(0,0),3},{xyz(8,8,100),5},{uv(16,16),3},{xyz(56,40,100),5},
        {tex0(false),6},{0x156,0},{color(0x40abcdef),1},{uv(0,0),3},{xyz(20,26,200),5},{uv(16,16),3},{xyz(60,54,200),5},
        {(u64(63)<<32)|(u64(63)<<48),0x51},{1|(u64(1)<<32),0x52},{0,0x53}};
    out.push_back({tag(unsigned(draws.size()),1,0,false),0xe});for(auto q:draws)out.push_back(q);
    out.push_back({tag(1,0,2,false),0});out.push_back({u64(0xffe0f050)|(u64(0xdeadbeef)<<32),~u64(0)});
    const std::vector<Quad> strip={{tex0(),6},{0x116,0},{color(0xff000000),1},{uv(63,63),3},{xyz(8,56,300),5},{uv(80,80),3},{xyz(56,60,300),5}};
    out.push_back({tag(unsigned(strip.size()),1,0,false),0xe});for(auto q:strip)out.push_back(q);
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
bool target(const GifGs& g){
    if(g.remaining() || g.packet_open() || g.pending_vertices() || g.upload_active() || g.upload_remaining() || g.format()!=1 || g.register_count()!=3 || g.register_index() || g.descriptors()!=0x510 || g.pre_updates()
        || g.qwords()!=117 || g.tags()!=6 || g.packets()!=1 || g.writes()!=47 || g.ad_writes()!=44 || g.reglist_writes()!=3 || g.image_qwords()!=65 || g.uploaded_pixels()!=257 || g.texture_uploads()!=2 || g.texture_samples()!=2848
        || g.vertices()!=9 || g.primitives()!=5 || g.skipped_primitives() || g.pixel_writes()!=6945 || g.depth_writes()!=6945 || g.blended_pixels()!=1120
        || g.registers()[0] || g.registers()[1]!=color(0xffe0f050) || g.registers()[3]!=uv(80,80) || g.registers()[5]!=xyz(60,60,0xffffffff) || g.registers()[6]!=tex0() || g.registers()[8]!=5
        || g.registers()[0x18] || g.registers()[0x47]!=0x70000 || g.registers()[0x49] || g.registers()[0x4a] || g.registers()[0x4e]!=2 || g.registers()[0x42]!=0x44 || g.registers()[0x46]!=1 || g.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=reference(x,y);const u32 t=x<16 && y<16 ? pattern(x,y):x==63 && y==63 ? 0xffe0f050:0;
        if(g.pixels()[y*64+x]!=p[0] || g.depth()[y*64+x]!=p[1] || g.texture()[y*64+x]!=t)return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
}
bool prepare_gif_texture_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();if(p.size()!=117)return false;
    for(unsigned n=0;n<p.size();++n)put(c,data+n*16,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_texture_smoke(const Cpu& c,const GifGs& g,const GifDma& d){
    return c.gif().get()==&g && c.gif_dma().get()==&d && c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==13 && !c.fault_address && !c.delay_slot && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.intc_status() && !c.intc_mask()
        && c.GPR.r[2].UD[0]==0x70000005 && !c.GPR.r[2].UD[1] && c.GPR.r[3].UD[0]==last+64 && !c.GPR.r[4].UD[0] && c.GPR.r[5].UD[0]==4 && c.GPR.r[6].UD[0]==last && !c.GPR.r[7].UD[0] && !c.GPR.r[16].UD[0]
        && d.control()==1 && d.status()==4 && d.chcr()==0x70000005 && d.madr()==last+64 && d.tadr()==last && !d.qwc() && !d.asr0() && !d.asr1() && !d.stack_depth() && d.peak_depth()==2
        && d.transfers()==1 && d.qwords()==117 && d.chains()==1 && d.tags()==7 && target(g);
}
bool gif_texture_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){
    Restore restore(c);auto d=std::make_shared<GifDma>();const bool ready=prepare_gif_texture_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char line[250];
    std::snprintf(line,sizeof(line),"GIF TEXTURE DMA tags=%llu qwords=%llu peak=%u ASP=%u ASR0=%08x ASR1=%08x",static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->qwords()),d->peak_depth(),d->stack_depth(),d->asr0(),d->asr1());emit(context,line);
    if(g){std::snprintf(line,sizeof(line),"GIF TEXTURE GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",static_cast<unsigned long long>(g->tags()),static_cast<unsigned long long>(g->writes()),static_cast<unsigned long long>(g->vertices()),static_cast<unsigned long long>(g->primitives()),static_cast<unsigned long long>(g->pixel_writes()),static_cast<unsigned long long>(g->depth_writes()),static_cast<unsigned long long>(g->blended_pixels()),g->checksum(),g->depth_checksum());emit(context,line);
        std::snprintf(line,sizeof(line),"GIF TEXTURE UPLOAD image=%llu texels=%llu uploads=%llu samples=%llu pending=%u thash=%08x",static_cast<unsigned long long>(g->image_qwords()),static_cast<unsigned long long>(g->uploaded_pixels()),static_cast<unsigned long long>(g->texture_uploads()),static_cast<unsigned long long>(g->texture_samples()),g->upload_remaining(),g->texture_checksum());emit(context,line);}
    const bool ok=ready && verify_gif_texture_smoke(c,*g,*d);emit(context,ok ? "GIF TEXTURE SMOKE PASS":"GIF TEXTURE SMOKE FAIL");return ok;
}
TestStats gif_texture_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[220];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    g->reset();check("Reset clears the isolated texture/counters/cursor and selects nearest clamped DECAL",g->registers()[6]==tex0() && g->registers()[8]==5 && !g->upload_active() && !g->upload_remaining() && !g->image_qwords() && !g->uploaded_pixels() && !g->texture_uploads() && !g->texture_samples() && std::all_of(g->texture().begin(),g->texture().end(),[](u32 p){return p==0;}));
    bool controls=true;for(bool tcc:{false,true})controls &= ad(*g,6,tex0(tcc)) && g->registers()[6]==tex0(tcc);for(unsigned bit=0;bit<64;++bit)if((bit<26 || bit>36) && bit!=20){g->reset();g->push(tag(),0xe);const auto before=state(*g);controls &= !g->push(tex0()^(u64(1)<<bit),6) && state(*g)==before && g->push(tex0(),6);}
    for(unsigned reg:{8u,0x14u,0x3fu})for(unsigned bit=(reg==8 ? 44:0);bit<64;++bit){g->reset();g->push(tag(),0xe);const auto before=state(*g);const u64 good=reg==8 ? 5:0;controls &= !g->push(good^(u64(1)<<bit),reg) && state(*g)==before && g->push(good,reg);}
    check("TEX0 base/stride/format and nearest controls stay strict; CLAMP rejects reserved high bits",controls);
    bool prims=true;for(u64 prim:{u64(0x116),u64(0x156)})for(unsigned wire=0;wire<4;++wire){g->reset();if(wire==0)prims &= ad(*g,0,prim);if(wire==1)prims &= g->push(tag(),0) && g->push(prim,0);if(wire==2)prims &= g->push(tag(1,1,1),0) && g->push(prim,~u64(0));if(wire==3)prims &= g->push(tag()|(u64(1)<<46)|(prim<<47),0xf) && g->push(0,0);prims &= g->registers()[0]==prim;}
    for(u64 bad:{u64(0x16),u64(0x118),u64(0x11e),u64(0x316),u64(0x196)}){g->reset();g->push(tag(),0xe);const auto before=state(*g);prims &= !g->push(bad,0) && state(*g)==before;}
    check("Fixed-UV textured sprites retain all wire paths; STQ/IIP-point/IIP-sprite/unsupported flags reject",prims);
    bool transfer_fields=true;for(unsigned bit=0;bit<64;++bit)if(bit!=56){g->reset();g->push(tag(),0xe);auto before=state(*g);transfer_fields &= !g->push(bitblt()^(u64(1)<<bit),0x50) && state(*g)==before;}
    for(u64 bad:{u64(0),u64(65)|(u64(1)<<32),u64(1)|(u64(65)<<32),u64(1)|(u64(1)<<12)|(u64(1)<<32)}){g->reset();g->push(tag(),0xe);auto before=state(*g);transfer_fields &= !g->push(bad,0x52) && state(*g)==before;}
    for(unsigned bit=0;bit<64;++bit)if(!(bit<6) && !(bit>=16 && bit<22) && !(bit>=32 && bit<38) && !(bit>=48 && bit<54) && bit!=59 && bit!=60){g->reset();g->push(tag(),0xe);auto before=state(*g);transfer_fields &= !g->push(u64(1)<<bit,0x51) && state(*g)==before;}
    check("BITBLT/TRX fields enforce the selected destination, bounded positive sizes and forward coordinates",transfer_fields);
    g->reset();g->push(tag(),0xe);auto before=state(*g);bool start=!g->push(0,0x53) && state(*g)==before;g->push(3,0x53);ad(*g,0x50,bitblt());ad(*g,0x51,u64(63)<<32);ad(*g,0x52,2|(u64(1)<<32));g->push(tag(),0xe);before=state(*g);start &= !g->push(0,0x53) && state(*g)==before && g->push(3,0x53);
    check("TRXDIR start validates complete configuration and rectangle bounds before cursor changes",start && !g->upload_active());
    bool uv_wires=true;for(unsigned u=0;u<1024;++u)for(unsigned v:{0u,63u,64u,1023u})for(unsigned wire=0;wire<3;++wire){g->reset();if(!wire)uv_wires &= ad(*g,3,uv(u,v));else uv_wires &= g->push(tag(1,1,wire==2 ? 1:0),3) && g->push(wire==2 ? uv(u,v):u64(u*16)|(u64(v*16)<<32),wire==2 ? ~u64(0):0);uv_wires &= g->registers()[3]==uv(u,v);}
    check("All integer U coordinates and boundary V coordinates retain through raw/PACKED/REGLIST UV",uv_wires);
    bool uv_bits=true;for(unsigned wire=0;wire<2;++wire)for(unsigned half=0;half<2;++half)for(unsigned bit=0;bit<64;++bit){const bool legal=wire==0 ? half==0 && (bit<14||(bit>=16 && bit<30)):half==0 && (bit<14||(bit>=32 && bit<46));if(legal)continue;
        g->reset();g->push(tag(),wire==0 ? 0xe:3);const auto before=state(*g);const u64 lo=half==0 ? u64(1)<<bit:0,hi=wire==0 ? 3:(half==1 ? u64(1)<<bit:0);if(wire==0 && half==1)continue;uv_bits &= !g->push(lo,hi) && state(*g)==before;}
    check("UV reserved bits and packed padding reject before state or vertex effects",uv_bits);
    bool headers=true;g->reset();before=state(*g);headers &= !g->push(tag(1,0,2),0) && state(*g)==before;for(unsigned bit=16;bit<64;++bit)if(bit!=59){g->reset();begin(*g,0,0,4,1);before=state(*g);headers &= !g->push(tag(1,0,2)|(u64(1)<<bit),0) && state(*g)==before;}
    g->reset();headers &= g->push(tag(0,0,2),0) && !g->upload_active() && g->packets()==1 && g->format()==2 && !g->register_count();
    check("IMAGE headers require active data bounds and canonical fields; zero-loop EOP is harmless",headers);
    g->reset();begin(*g,3,4,4,1);const auto cw=g->pixel_writes(),zw=g->depth_writes();bool order=g->push(tag(1,0,2),0) && g->push(0x5566778811223344ULL,0xddeeff0099aabbccULL);
    check("IMAGE unpacks four little-endian RGBA words without drawing or changing depth",order && g->texture()[4*64+3]==0x11223344 && g->texture()[4*64+4]==0x55667788 && g->texture()[4*64+5]==0x99aabbcc && g->texture()[4*64+6]==0xddeeff00 && g->pixel_writes()==cw && g->depth_writes()==zw && g->image_qwords()==1 && g->uploaded_pixels()==4 && g->texture_uploads()==1);
    bool rectangles=true;for(unsigned w=1;w<=64;++w)for(unsigned h:{1u,3u,64u}){g->reset();std::vector<u32> p;for(unsigned n=0;n<w*h;++n)p.push_back(0x80000000u+n);rectangles &= upload(*g,64-w,64-h,w,h,p) && g->uploaded_pixels()==w*h && g->image_qwords()==(w*h+3)/4 && !g->upload_active();
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)rectangles &= g->texture()[y*64+x]==(x>=64-w && y>=64-h ? 0x80000000u+(y-(64-h))*w+x-(64-w):0);}
    check("Every width and odd/full heights respect linear row pitch, destination edges and final padding",rectangles);
    g->reset();begin(*g,63,63,1,1);bool pad=g->push(tag(1,0,2),0) && g->push(u64(0x12345678)|(u64(0xdeadbeef)<<32),~u64(0));
    check("One-pixel IMAGE ignores all padding words and preserves neighboring texels",pad && g->texture()[4095]==0x12345678 && !g->texture()[4094] && g->uploaded_pixels()==1 && g->image_qwords()==1 && g->texture_uploads()==1);
    g->reset();begin(*g,5,7,3,3);bool split=g->push(tag(2,0,2),0) && g->push(1|(u64(2)<<32),3|(u64(4)<<32)) && g->push(5|(u64(6)<<32),7|(u64(8)<<32));split &= g->upload_active() && g->upload_remaining()==1 && ad(*g,1,color(0x40506070)) && g->push(tag(1,0,2),0) && g->push(9,~u64(0));
    for(unsigned n=0;n<9;++n)split &= g->texture()[(7+n/3)*64+5+n%3]==n+1;
    check("Uploads resume across IMAGE packets, EOP, row boundaries and unrelated AD state",split && !g->upload_active() && g->uploaded_pixels()==9 && g->image_qwords()==3 && g->texture_uploads()==1);
    bool full_surface=true;g->reset();std::vector<u32> surface;for(unsigned n=0;n<4096;++n)surface.push_back(0x01000000u+n*0x00010203u);full_surface &= upload(*g,0,0,64,64,surface) && std::equal(surface.begin(),surface.end(),g->texture().begin()) && g->image_qwords()==1024 && g->texture_uploads()==1;
    check("A full 4096-texel transfer spans sixteen bounded IMAGE packets without truncation",full_surface);
    g->reset();begin(*g,0,0,8,1);image(*g,{1,2,3,4});bool busy=true;for(unsigned reg:{0x50u,0x51u,0x52u,0x53u}){g->push(tag(),0xe);before=state(*g);const u64 value=reg==0x50 ? bitblt():reg==0x52 ? 1|(u64(1)<<32):0;busy &= !g->push(value,reg) && state(*g)==before && g->push(0,0xf);}
    busy &= ad(*g,0x53,3) && !g->upload_active() && !g->upload_remaining() && !g->texture_uploads() && g->uploaded_pixels()==4 && upload(*g,8,0,1,1,{99});
    check("Busy transfer reconfiguration rejects atomically; cancellation retains prefix and a new start resets the cursor",busy && g->texture()[0]==1 && g->texture()[3]==4 && g->texture()[8]==99 && g->texture_uploads()==1);
    g->reset();begin(*g,0,0,6,1);image(*g,{1,2,3,4});before=state(*g);bool bounded=!g->push(tag(2,0,2),0) && state(*g)==before && g->push(tag(1,0,2),0) && g->push(5|(u64(6)<<32),~u64(0));
    check("Oversized IMAGE continuation rejects before its header; corrected final quadword commits once",bounded && g->uploaded_pixels()==6 && g->texture()[5]==6 && !g->upload_active());
    g->reset();upload(*g,0,0,64,64,surface);ad(*g,0,0x116);ad(*g,1,color(0xfffefdfc));vertex(*g,0,0,0,0);vertex(*g,64,64,64,64);
    check("Nearest DECAL at one-to-one scale reproduces every uploaded RGBA word without vertex RGB modulation",std::equal(surface.begin(),surface.end(),g->pixels().begin()) && g->texture_samples()==4096 && g->pixel_writes()==4096);
    bool scaling=true;for(unsigned scale:{1u,2u})for(bool xr:{false,true})for(bool yr:{false,true})for(bool ur:{false,true})for(bool vr:{false,true}){g->reset();upload(*g,0,0,16,16,tile());ad(*g,0,0x116);const unsigned size=scale==1 ? 8:32;
        vertex(*g,xr ? 4+size:4,yr ? 4+size:4,ur ? 16:0,vr ? 16:0);vertex(*g,xr ? 4:4+size,yr ? 4:4+size,ur ? 0:16,vr ? 0:16);
        for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x){unsigned u=scale==1 ? 2*x+1:x/2,v=scale==1 ? 2*y+1:y/2;if(xr!=ur)u=(scale==1 ? 16:15)-u;if(yr!=vr)v=(scale==1 ? 16:15)-v;scaling &= g->pixels()[(4+y)*64+4+x]==pattern(u,v);}}
    check("Nearest half/double scaling preserves pixel-center UV with reversed XY and UV axes",scaling);
    g->reset();upload(*g,63,63,1,1,{0x80553311});ad(*g,0,0x116);vertex(*g,0,0,63,63);vertex(*g,16,16,1023,1023);bool clamp=g->texture_samples()==256;for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)clamp &= g->pixels()[y*64+x]==0x80553311;
    check("CLAMP pins all UV values above the 64x64 edge to its last texel",clamp);
    bool alpha=true;for(bool tcc:{false,true})for(unsigned a:{0u,1u,127u,128u,255u}){g->reset();upload(*g,0,0,1,1,{(a<<24)|0x00553311});ad(*g,6,tex0(tcc));ad(*g,0,0x116);ad(*g,1,color(0x40abcdef));vertex(*g,0,0,0,0);vertex(*g,1,1,1,1);alpha &= g->pixels()[0]==((tcc ? a:64)<<24|0x00553311) && g->registers()[1]==color(0x40abcdef);}
    check("TCC selects texture versus vertex alpha for all byte boundaries while DECAL ignores vertex RGB",alpha);
    bool tests=true;for(bool tcc:{false,true})for(bool fba:{false,true})for(unsigned a:{0u,127u,128u,255u}){g->reset();upload(*g,0,0,1,1,{(a<<24)|0x00553311});ad(*g,6,tex0(tcc));ad(*g,0,0x116);ad(*g,1,color(0x40abcdef));ad(*g,0x4a,fba);ad(*g,0x47,1|(5<<1)|(128<<4));vertex(*g,0,0,0,0);vertex(*g,1,1,1,1);const bool pass=tcc && a>=128;tests &= g->pixel_writes()==unsigned(pass) && g->texture_samples()==1 && g->pixels()[0]==(pass ? ((a|(fba ? 128:0))<<24)|0x00553311:0xff000000u);}
    check("Source alpha testing sees the selected texture/TCC alpha before FBA",tests);
    bool blend_gate=true;for(unsigned a:{0u,127u,128u,255u}){g->reset();upload(*g,0,0,1,1,{(a<<24)|0x00000000});ad(*g,0,0x156);ad(*g,0x49,1);ad(*g,0x4a,1);vertex(*g,0,0,0,0);vertex(*g,1,1,1,1);blend_gate &= g->blended_pixels()==unsigned(a>=128) && (g->pixels()[0]>>24)==(a|128);}
    check("PABE uses sampled alpha, with the 127/128 threshold evaluated before FBA",blend_gate);
    bool depth=true;for(unsigned mode=0;mode<4;++mode){g->reset();upload(*g,0,0,1,1,{0x80553311});ad(*g,0x47,0x10000|(mode<<17));ad(*g,0x4e,2);ad(*g,0,0x116);vertex(*g,0,0,0,0,100);vertex(*g,1,1,1,1,100);const bool pass=mode!=0;depth &= g->texture_samples()==1 && g->depth_writes()==unsigned(pass) && g->depth()[0]==(pass ? 100u:0u);}
    check("Textured fragments use completing sprite Z and the common depth stage; rejected samples count no writes",depth);
    g->reset();upload(*g,0,0,1,1,{0x00553311});ad(*g,0x47,0x72001);ad(*g,0x4e,2);ad(*g,0,0x116);vertex(*g,0,0,0,0,200);vertex(*g,1,1,1,1,200);
    check("Texture alpha failure with ZB_ONLY writes depth without color or blending",g->texture_samples()==1 && g->depth()[0]==200 && g->depth_writes()==1 && !g->pixel_writes() && !g->blended_pixels() && g->pixels()[0]==0xff000000);
    g->reset();upload(*g,0,0,16,16,tile());ad(*g,0,0x116);ad(*g,0x18,u64(8*16));ad(*g,0x40,u64(10)|(u64(14)<<16)|(u64(11)<<32)|(u64(15)<<48));vertex(*g,8,0,0,0);vertex(*g,40,32,16,16);bool clipped=g->texture_samples()==25;
    for(unsigned y=11;y<=15;++y)for(unsigned x=10;x<=14;++x)clipped &= g->pixels()[y*64+x]==pattern(x/2,y/2);
    check("XYOFFSET/scissor retain UV from the unclipped original sprite",clipped);
    g->reset();upload(*g,0,0,1,1,{0x80553311});ad(*g,0,0x116);vertex(*g,0,0,0,0);vertex(*g,8,8,1,1,0,true);vertex(*g,2,2,0,0);vertex(*g,2,8,1,1);vertex(*g,100,100,0,0);vertex(*g,110,110,1,1);
    check("ADC, zero-area and off-target sprites advance assembly without sampling",!g->texture_samples() && !g->pixel_writes() && g->skipped_primitives()==1 && g->primitives()==3);
    g->reset();upload(*g,0,0,16,16,tile());ad(*g,0,0x116);vertex(*g,2,2,0,0);ad(*g,6,tex0(false));ad(*g,1,color(0x20abcdef));vertex(*g,10,10,16,16);bool cache=g->pixels()[2*64+2]==((pattern(1,1)&0xffffff)|0x20000000u);c.attach_gif(g);before=state(*g);c.reset();cache &= state(*g)==before;g->reset();
    check("TEX0 changes retain cached UV; CPU reset retains texture state and GS reset clears it",cache && !g->texture_samples() && !g->uploaded_pixels() && std::all_of(g->texture().begin(),g->texture().end(),[](u32 p){return p==0;}));
    g->reset();begin(*g,0,0,8,1);image(*g,{0x80553311,2,3,4});ad(*g,0,0x116);vertex(*g,0,0,0,0);vertex(*g,1,1,1,1);image(*g,{5,6,7,8});ad(*g,0x3f,0);upload(*g,0,0,1,1,{0x80664422});vertex(*g,0,0,0,0);vertex(*g,1,1,1,1);
    check("Committed IMAGE prefixes are immediately visible and TEXFLUSH requires no cache invalidation",g->pixels()[0]==0x80664422 && g->texture_uploads()==2);
    g->reset();upload(*g,0,0,16,16,tile());ad(*g,0,0x116);vertex(*g,2,2,0,0);g->push(tag(),0xe);before=state(*g);bool retry=!g->push(0,6) && state(*g)==before && g->push(tex0(),6);vertex(*g,10,10,16,16);
    check("Invalid TEX0 preserves texture and pending UV for a corrected state/endpoint retry",retry && g->pixels()[2*64+2]==pattern(1,1));
    g->reset();upload(*g,0,0,16,16,tile());ad(*g,0,0x116);vertex(*g,2,2,0,0);g->push(tag(1,2,1),0x53);before=state(*g);bool atomic=!g->push(uv(16,16),1) && state(*g)==before && g->push(uv(16,16),xyz(10,10));
    check("REGLIST validates UV and XYZ together before any texture sampling or pixel/depth effects",atomic && g->texture_samples()==64 && g->pixels()[2*64+2]==pattern(1,1));
    g->reset();c.reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);begin(*g,0,0,8,1);image(*g,{1,2,3,4});put(c,data,tag(1,0,2,false),0);put(c,data+16,5|(u64(6)<<32),7|(u64(8)<<32));put(c,data+32,tag(1),0xe);put(c,data+48,0,6);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,4);const auto staged=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x101) && full(c,*g,*d)==staged;c.write(data+48,8,tex0());
    check("DMA rollback/retry includes a pre-existing upload prefix, texture storage and transfer cursor",atomic && c.write(GifDma::chcr_address,4,0x101) && g->texture()[7]==8 && g->uploaded_pixels()==8 && g->texture_uploads()==1);
    bool slots=true;for(bool bad:{false,true}){g->reset();c.reset();c.attach_gif(g);begin(*g,0,0,4,1);if(!bad)g->push(tag(1,0,2),0);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=bad ? tag(2,0,2):1|(u64(2)<<32);c.GPR.r[2].UD[1]=bad ? 0:3|(u64(4)<<32);c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);auto initial=state(*g);c.run(8);slots &= bad ? c.stop==Stop::AddressError && c.fault_pc==base+4 && state(*g)==initial:c.stop==Stop::Break && c.instructions==3 && g->texture()[3]==4 && g->uploaded_pixels()==4;}
    check("Guest SQ delay slots deliver IMAGE data or reject an oversized IMAGE header without effects",slots);
    prepare_gif_texture_smoke(c,g,d);c.run(1000);check("Nested texture guest matches independent color, depth and texture arrays plus exact work counts",verify_gif_texture_smoke(c,*g,*d));
    prepare_gif_texture_smoke(c,g,d);c.write(last+48,8,1);c.write(GifDma::tadr_address,4,root);c.write(GifDma::ctrl_address,4,1);before=full(c,*g,*d);atomic=!c.write(GifDma::chcr_address,4,0x105) && full(c,*g,*d)==before;c.write(last+48,8,xyz(60,60,0xffffffff));
    check("Late nested-DMA failure rolls back both uploads, samples and all three targets; retry succeeds",atomic && c.write(GifDma::chcr_address,4,0x105) && target(*g));
    prepare_gif_texture_smoke(c,g,d);c.run(1000);const auto expected=full(c,*g,*d);bool budgets=true;prepare_gif_texture_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= !c.instructions && state(*g)==initial && !d->qwords();c.stop=Stop::Cancelled;auto stopped=full(c,*g,*d);c.step();c.run(1000);budgets &= full(c,*g,*d)==stopped;
    for(unsigned budget=1;budget<=20;++budget){prepare_gif_texture_smoke(c,g,d);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);budgets &= full(c,*g,*d)==expected;}
    prepare_gif_texture_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();check("Texture guest matches step/budgets 1..20 and zero/stopped preservation of uploads and targets",budgets && full(c,*g,*d)==expected);
    bool negative=verify_gif_texture_smoke(c,*g,*d);--c.instructions;negative &= !verify_gif_texture_smoke(c,*g,*d);++c.instructions;c.attach_gif_dma({});negative &= !verify_gif_texture_smoke(c,*g,*d);c.attach_gif_dma(d);auto& texture=const_cast<std::array<u32,4096>&>(g->texture());texture[62*64+62]^=1;negative &= !verify_gif_texture_smoke(c,*g,*d);texture[62*64+62]^=1;auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[0]^=1;negative &= !verify_gif_texture_smoke(c,*g,*d);pixels[0]^=1;
    prepare_gif_texture_smoke(c,g,d);c.write(data+22*16,8,0);c.run(1000);negative &= !verify_gif_texture_smoke(c,*g,*d);check("Verifier rejects wrong work/attachment, altered visible or unused texels and changed IMAGE data",negative);
    prepare_gif_depth_smoke(c,g,d);c.run(1000);check("Prior depth probe keeps its complete frame and depth with zero texture upload/sample work",verify_gif_depth_smoke(c,*g,*d) && !g->uploaded_pixels() && !g->texture_samples());
    return stats;
}
} // namespace vitasx2

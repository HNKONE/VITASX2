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
u32 pattern(unsigned u,unsigned v){const u32 rgb=((u/4+v/4)&1) ? (16+15*u)|((16+15*v)<<8)|(224u<<16):0;return rgb|((u<8?32u:192u)<<24);}
u64 view(unsigned psm=1,unsigned tfx=1,bool tcc=true,unsigned log=4){return 128|(u64(1)<<14)|(u64(psm)<<20)|(u64(log)<<26)|(u64(log)<<30)|(u64(tcc)<<34)|(u64(tfx)<<35);}
u64 texa(unsigned a=128,bool aem=false,unsigned a1=192){return a|(u64(aem)<<15)|(u64(a1)<<32);}
u32 expanded(u32 word,unsigned a,bool aem){const u32 rgb=word%0x1000000u;return rgb|((aem&&rgb==0?0:a)<<24);}
u32 over(u32 src,u32 dst){u32 out=src&0xff000000u;for(unsigned sh=0;sh<24;sh+=8){const int a=(src>>sh)&255,b=(dst>>sh)&255;out|=u32(std::clamp(int(std::floor(double(a-b)*(src>>24)/128.0))+b,0,255))<<sh;}return out;}
std::vector<u64> state(const GifGs& g){std::vector<u64> s={g.remaining(),g.packet_open(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.upload_active(),g.upload_remaining(),g.texture_copies(),g.copied_texels()};for(auto x:g.registers())s.push_back(x);for(auto x:g.pixels())s.push_back(x);for(auto x:g.depth())s.push_back(x);for(auto x:g.texture())s.push_back(x);return s;}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
void copy(Cpu& c,u32 to,u32 from,unsigned count){for(unsigned n=0;n<count*2;++n){u64 v=0;c.read(from+n*8,8,v);c.write(to+n*8,8,v);}}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
constexpr u64 upload_config=(u64(128)<<32)|(u64(1)<<48);
constexpr u64 copy_config=upload_config|128|(u64(1)<<16);
u64 position(unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned direction=0){return sx|(u64(sy)<<16)|(u64(dx)<<32)|(u64(dy)<<48)|(u64(direction&1)<<60)|(u64((direction>>1)&1)<<59);}
bool local_copy(GifGs& g,unsigned sx,unsigned sy,unsigned dx,unsigned dy,unsigned w,unsigned h,unsigned direction=0){return ad(g,0x50,copy_config)&&ad(g,0x51,position(sx,sy,dx,dy,direction))&&ad(g,0x52,w|(u64(h)<<32))&&ad(g,0x53,2);}
std::vector<Quad> packet(){
    const std::vector<Quad> init={{0x30000,0x47},{2,0x4e},{view(0),6},{5,8},{0,0x14},{6,0},{color(0xff282018),1},{xyz(0,0),5},{xyz(64,64),5},{upload_config,0x50},{0,0x51},{16|(u64(16)<<32),0x52},{0,0x53}};
    std::vector<Quad> out={{tag(unsigned(init.size()),1,0,false),0xe}};for(auto q:init)out.push_back(q);
    out.push_back({tag(64,0,2,false),0});for(unsigned n=0;n<256;n+=4)out.push_back({u64(pattern(n%16,n/16))|(u64(pattern((n+1)%16,(n+1)/16))<<32),u64(pattern((n+2)%16,(n+2)/16))|(u64(pattern((n+3)%16,(n+3)/16))<<32)});
    std::vector<Quad> draw;
    for(unsigned row=0;row<2;++row)for(unsigned col=0;col<3;++col){const unsigned x=4+20*col,y=4+30*row;
        for(auto q:std::vector<Quad>{{view(col?1:0),6},{texa(col==1?64:128,row!=0),0x3b},{row?0x60u:0u,0x14},{0x156,0},{color(0x80808080),1},{0,3},{xyz(x,y,100+100*row),5},{uv(256,256),3},{xyz(x+16,y+20,100+100*row),5}})draw.push_back(q);
    }
    for(unsigned at=0;at<draw.size();){const unsigned n=at?unsigned(draw.size())-at:25u;out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(draw[at+k]);at+=n;}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
u32 sampled(unsigned u,unsigned v,unsigned col,unsigned row){
    const auto source=[&](unsigned x,unsigned y){const u32 p=pattern(x,y);return col?expanded(p,col==1?64:128,row!=0):p;};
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
    if(g.qwords()!=138||g.tags()!=5||g.packets()!=1||g.writes()!=70||g.ad_writes()!=67||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=15||g.primitives()!=8||g.pixel_writes()!=6017||g.depth_writes()!=6017||g.blended_pixels()!=1920||g.texture_samples()!=1920||g.image_qwords()!=64||g.uploaded_pixels()!=256||g.texture_uploads()!=1||g.texture_copies()||g.copied_texels()||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active())return false;
    std::array<u64,128> regs{};regs[0x1a]=1;regs[1]=color(0xffe0f050);regs[3]=uv(256,256);regs[5]=xyz(60,60,0xffffffff);regs[6]=view();regs[8]=5;regs[0x3b]=texa(128,true);
    regs[0x40]=(u64(63)<<16)|(u64(63)<<48);regs[0x42]=0x44;regs[0x46]=1;regs[0x47]=0x30000;regs[0x4c]=0x10000;regs[0x4e]=2;
    regs[0x14]=0x60;regs[0x50]=upload_config;regs[0x53]=0;regs[0x52]=16|(u64(16)<<32);
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510||g.skipped_primitives()||g.upload_remaining())return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x]!=(x<16&&y<16?pattern(x,y):0))return false;}
    return true;
}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& c):c(c),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
bool upload(GifGs& g,unsigned w,unsigned h,const std::vector<u32>& p){
    if(!ad(g,0x50,upload_config)||!ad(g,0x51,0)||!ad(g,0x52,w|(u64(h)<<32))||!ad(g,0x53,0))return false;
    for(unsigned at=0;at<p.size();){const unsigned n=std::min(64u,unsigned((p.size()-at+3)/4));if(!g.push(tag(n,0,2),0))return false;for(unsigned k=0;k<n;++k){u64 q[2]={};for(unsigned t=0;t<4;++t){const u32 v=at<p.size()?p[at++]:0;q[t/2]|=u64(v)<<(32*(t%2));}if(!g.push(q[0],q[1]))return false;}}return true;
}
void point(GifGs& g,unsigned u=0,unsigned v=0,u32 z=100){ad(g,3,uv(u,v));ad(g,5,xyz(0,0,z));}
void setup(GifGs& g,u32 word=0x80402010){g.reset();upload(g,1,1,{word});ad(g,6,view());ad(g,0,0x110);ad(g,1,color(0x80808080));}
}
bool prepare_gif_texa_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();
    for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));copy(c,root+16,data,13);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));copy(c,last+16,data+(u32(p.size())-3)*16,3);return true;
}
bool verify_gif_texa_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==138&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_texa_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_texa_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[320];if(g){std::snprintf(s,sizeof(s),"GIF TEXA DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu samples=%llu blend=%llu hash=%08x zhash=%08x thash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->texture_samples(),(unsigned long long)g->blended_pixels(),g->checksum(),g->depth_checksum(),g->texture_checksum());emit(context,s);}bool ok=ready&&verify_gif_texa_smoke(c,*g,*d);emit(context,ok?"GIF TEXA SMOKE PASS":"GIF TEXA SMOKE FAIL");return ok;}
TestStats gif_texa_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;
    auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    g->reset();check("Reset selects PSMCT32 and zero TEXA without changing default texture storage",!(g->registers()[6]&(u64(63)<<20))&&!g->registers()[0x3b]&&!g->texture_samples());
    bool fields=true;for(unsigned a=0;a<256;++a)for(bool aem:{false,true}){fields &= ad(*g,0x3b,texa(a,aem,255-a))&&g->registers()[0x3b]==texa(a,aem,255-a);}
    check("TEXA retains every TA0/TA1 byte and both AEM states exactly",fields);
    bool strict=true;for(unsigned bit=0;bit<64;++bit)if(bit>=8&&bit!=15&&(bit<32||bit>=40)){setup(*g);g->push(tag(),0xe);auto before=state(*g);strict &= !g->push(u64(1)<<bit,0x3b)&&state(*g)==before&&g->push(texa(),0x3b);}
    check("TEXA reserved bits reject atomically and permit a corrected same-payload retry",strict);
    strict=true;for(unsigned psm=0;psm<64;++psm){g->reset();g->push(tag(),0xe);auto before=state(*g);const bool ok=g->push(view(psm),6);strict &= ok==(psm<=1)&&(ok||state(*g)==before);}
    check("TEX0 accepts only PSMCT32/24 and keeps all other pixel formats outside the profile",strict);
    bool raw=true;for(unsigned a=0;a<256;++a){setup(*g,(a<<24)|0x402010);ad(*g,6,view(0));for(unsigned ta:{0u,127u,128u,255u})for(bool aem:{false,true}){ad(*g,0x3b,texa(ta,aem));point(*g);raw &= g->pixels()[0]==((a<<24)|0x402010)&&g->texture()[0]==((a<<24)|0x402010);}}
    check("PSMCT32 ignores TEXA for every stored alpha byte across TA0 and AEM boundaries",raw);
    bool alpha=true;for(unsigned old:{0u,127u,128u,255u}){setup(*g,(old<<24)|0x402010);for(unsigned a=0;a<256;++a)for(bool aem:{false,true}){ad(*g,0x3b,texa(a,aem));point(*g);alpha &= g->pixels()[0]==((a<<24)|0x402010)&&g->texture()[0]==((old<<24)|0x402010);}}
    check("PSMCT24 substitutes all 256 TA0 values without reading or rewriting stored alpha",alpha);
    bool black=true;for(unsigned old:{0u,127u,128u,255u}){setup(*g,old<<24);for(unsigned a=0;a<256;++a)for(bool aem:{false,true}){ad(*g,0x3b,texa(a,aem));point(*g);black &= g->pixels()[0]==(aem?0:a<<24)&&g->texture()[0]==(old<<24);}}
    check("AEM makes exactly black RGB transparent for every TA0 even with nonzero stored alpha",black);
    bool colors=true;for(unsigned bit=0;bit<24;++bit){setup(*g,0xff000000u|(1u<<bit));ad(*g,0x3b,texa(173,true));point(*g);colors &= g->pixels()[0]==(0xad000000u|(1u<<bit));}
    check("Each single nonzero RGB bit defeats AEM while all ignored high-byte bits cannot",colors);
    setup(*g);bool ta1=true;for(unsigned a1=0;a1<256;++a1){ad(*g,0x3b,texa(91,true,a1));point(*g);ta1 &= g->pixels()[0]==0x5b402010&&g->registers()[0x3b]==texa(91,true,a1);}
    check("TA1 remains visible raw state but has no effect on either selected texture format",ta1);
    bool tfx=true;for(unsigned mode=0;mode<4;++mode)for(bool tcc:{false,true})for(bool aem:{false,true})for(u32 rgb:{0u,0x00603018u}){setup(*g,0x11000000u|rgb);ad(*g,6,view(1,mode,tcc));ad(*g,0x3b,texa(149,aem));ad(*g,1,color(0x60705030));point(*g);const unsigned ta=aem&&!rgb?0:149,va=96;unsigned a=va;if(tcc)a=mode==0?std::min(255u,ta*va/128):mode==2?std::min(255u,ta+va):ta;u32 expected=a<<24;for(unsigned sh=0;sh<24;sh+=8){unsigned channel=mode==1?(rgb>>sh)&255:std::min(255u,(((rgb>>sh)&255)*((0x60705030>>sh)&255))/128+(mode>=2?va:0));expected|=channel<<sh;}tfx &= g->pixels()[0]==expected;}
    check("Expanded alpha reaches all four TFX modes; TCC RGB keeps the independent vertex alpha",tfx);
    g->reset();upload(*g,2,2,{0x11000000,0x22402010,0x33000000,0x44a08060});ad(*g,6,view(1,1,true,1));ad(*g,0x3b,texa(255,true));ad(*g,0x14,0x60);ad(*g,0,0x110);bool filter=true;
    const u32 p[]={0,0xff402010,0,0xffa08060};for(unsigned fv=0;fv<16;++fv)for(unsigned fu=0;fu<16;++fu){point(*g,8+fu,8+fv);u32 expected=0;for(unsigned sh=0;sh<32;sh+=8){const unsigned top=(((p[0]>>sh)&255)*(16-fu)+((p[1]>>sh)&255)*fu)/16,bottom=(((p[2]>>sh)&255)*(16-fu)+((p[3]>>sh)&255)*fu)/16;expected|=((top*(16-fv)+bottom*fv)/16)<<sh;}filter &= g->pixels()[0]==expected;}
    check("Every 4-bit bilinear weight expands each neighbor before interpolating RGB and alpha",filter&&g->texture_samples()==256);
    g->reset();upload(*g,2,1,{0x99000000,0x11402010});ad(*g,6,view(1,1,true,1));ad(*g,0x3b,texa(128,true));ad(*g,0,0x110);bool addressing=true;
    for(unsigned mode=0;mode<4;++mode){const u64 clamp=mode|4|(u64(1)<<4)|(u64(1)<<14);ad(*g,8,clamp);point(*g,32,0);addressing &= g->pixels()[0]==(mode==0?0:0x80402010);}
    check("AEM classifies the addressed texel after repeat/clamp/region selection",addressing);
    bool tests=true;for(unsigned mode=0;mode<8;++mode)for(unsigned ref:{0u,127u,128u,129u,255u})for(bool aem:{false,true}){setup(*g,0xaa000000);ad(*g,0x3b,texa(128,aem));ad(*g,0x47,1|(mode<<1)|(ref<<4));point(*g);const unsigned a=aem?0:128;const bool pass=mode==1||(mode==2&&a<ref)||(mode==3&&a<=ref)||(mode==4&&a==ref)||(mode==5&&a>=ref)||(mode==6&&a>ref)||(mode==7&&a!=ref);tests &= g->pixel_writes()==unsigned(pass)&&g->texture_samples()==1&&g->pixels()[0]==(pass?a<<24:0xff000000);}
    check("All ATST comparisons and boundary references consume post-TEXA alpha",tests);
    bool pabe=true;for(unsigned a:{0u,127u,128u,255u})for(bool aem:{false,true})for(u32 rgb:{0u,0x00402010u}){setup(*g,0x44000000|rgb);ad(*g,0x3b,texa(a,aem));ad(*g,0,0x150);ad(*g,0x49,1);ad(*g,0x4a,1);point(*g);u32 src=expanded(rgb,a,aem);const bool blend=src>>31;const u32 expected=(blend?over(src,0xff000000):src)|0x80000000;pabe &= g->pixels()[0]==expected&&g->blended_pixels()==unsigned(blend);}
    check("PABE gates on expanded alpha before FBA; black AEM texels cannot enable blending",pabe);
    setup(*g);ad(*g,0x3b,texa(0,true));ad(*g,0x47,0xc000);point(*g);bool date=g->pixel_writes()==1;ad(*g,0x3b,texa(255));point(*g);date &= g->pixel_writes()==1;
    check("DATE still examines previous framebuffer alpha independently of TEXA source alpha",date);
    setup(*g);ad(*g,0x3b,texa(255));ad(*g,0x47,0x10000);ad(*g,0x4e,2);point(*g);check("Z rejection suppresses color and depth after the selected texture sample",!g->pixel_writes()&&!g->depth_writes()&&g->texture_samples()==1);
    setup(*g);ad(*g,0,0x116);ad(*g,3,0);ad(*g,5,xyz(0,0));ad(*g,0x3b,texa(73));bool pending=g->pending_vertices()==1;ad(*g,3,uv(16,16));ad(*g,5,xyz(1,1));
    check("TEXA changes preserve cached UV/geometry and apply at the completing vertex",pending&&g->pixels()[0]==0x49402010&&g->primitives()==1);
    bool geometry=true;auto plain=std::make_shared<GifGs>();std::vector<u32> words={0x11000000,0x22402010,0x33000000,0x44a08060},converted;for(auto w:words)converted.push_back(expanded(w,173,true));
    for(unsigned kind=0;kind<7;++kind)for(bool linear:{false,true}){g->reset();plain->reset();upload(*g,2,2,words);upload(*plain,2,2,converted);ad(*g,6,view(1,1,true,1));ad(*plain,6,view(0,1,true,1));ad(*g,0x3b,texa(173,true));for(auto out:{g,plain}){ad(*out,0,0x110|kind);ad(*out,0x14,linear?0x60:0);ad(*out,3,uv(16,16));}for(auto xy:std::vector<std::array<unsigned,2>>{{4,4},{12,13},{4,13},{12,4},{20,5},{28,12}})for(auto out:{g,plain})ad(*out,5,xyz(xy[0],xy[1]));geometry &= g->pixels()==plain->pixels()&&g->texture_samples()==plain->texture_samples();}
    check("PSMCT24 agrees with independently preexpanded PSMCT32 uploads for every geometry/filter",geometry);
    g->reset();ad(*g,0x50,upload_config);ad(*g,0x51,0);ad(*g,0x52,8|(u64(1)<<32));ad(*g,0x53,0);g->push(tag(1,0,2),0);g->push(0x1122334455667788,0x99aabbccddeeff00);ad(*g,0x3b,texa(255,true));ad(*g,6,view());g->push(tag(1,0,2),0);g->push(0xdeadbeef01234567,0x76543210fedcba98);
    check("TEXA/TEX0 changes during IMAGE do not reinterpret raw upload bytes or its cursor",g->texture()[0]==0x55667788&&g->texture()[7]==0x76543210&&g->uploaded_pixels()==8&&g->texture_uploads()==1&&!g->upload_active());
    setup(*g,0x9a402010);local_copy(*g,0,0,1,0,1,1);ad(*g,0x3b,texa(67));point(*g,16,0);check("Local copies preserve raw high bytes while later PSMCT24 reads supply current TA0",g->texture()[1]==0x9a402010&&g->pixels()[0]==0x43402010&&g->texture_copies()==1);
    setup(*g);ad(*g,0x3b,texa(91,true));c.attach_gif(g);auto before=state(*g);c.reset();bool reset=state(*g)==before;g->reset();reset &= !g->registers()[0x3b]&&!(g->registers()[6]&(u64(63)<<20));check("CPU reset retains TEXA/format/storage and GS reset restores zero TEXA and PSMCT32",reset);
    setup(*g);d->reset();c.reset();c.attach_gif(g);c.attach_gif_dma(d);put(c,data,tag(4),0xe);put(c,data+16,texa(53,true),0x3b);put(c,data+32,view(),6);put(c,data+48,xyz(0,0),5);put(c,data+64,u64(1)<<63,0x3b);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,5);before=state(*g);bool atomic=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+64,8,texa(53,true));atomic &= c.write(GifDma::chcr_address,4,0x101)&&g->registers()[0x3b]==texa(53,true)&&g->pixels()[0]==0x35402010;
    check("Late normal DMA failure restores TEXA/format and drawn surfaces before a corrected retry",atomic);
    prepare_gif_texa_smoke(c,g,d);c.run(1000);check("Nested TEXA guest matches independent six-panel equations and every raw surface/register",verify_gif_texa_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_texa_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_texa_smoke(c,*g,*d);}prepare_gif_texa_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_texa_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("TEXA guest agrees under step/budgets 1..20 including zero/stopped work",budgets);
    prepare_gif_texa_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers()&&!d->tags();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);bool negative=verify_gif_texa_smoke(c,*g,*d);auto& tex=const_cast<std::array<u32,4096>&>(g->texture());tex[0]^=0x1000000;negative &= !verify_gif_texa_smoke(c,*g,*d);tex[0]^=0x1000000;ad(*g,0x3b,texa(128,true,193));negative &= !verify_gif_texa_smoke(c,*g,*d);
    check("Late nested rollback retries exactly; verifier detects ignored stored alpha and TA1 damage",rollback&&negative);
    prepare_gif_direction_smoke(c,g,d);c.run(1000);check("Prior directed-copy scene retains every surface/register and work counter",verify_gif_direction_smoke(c,*g,*d));
    return stats;
}
} // namespace vitasx2

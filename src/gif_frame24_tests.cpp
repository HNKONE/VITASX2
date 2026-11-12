// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
using Quad=std::array<u64,2>;
constexpr u32 base=0x100000,data=base+0x4000,root=base+0x1400,last=root+0x100,sub2=root+0x300;
constexpr u64 frame32=0x10000,frame24=0x1010000;
u64 tag(unsigned n=1,unsigned nr=1,unsigned fmt=0,bool eop=true){return n|(eop?0x8000:0)|(u64(nr)<<60)|(u64(fmt)<<58);}
u64 xyz(unsigned x,unsigned y,u32 z=0){return x*16|(u64(y*16)<<16)|(u64(z)<<32);}
u64 color(u32 c){return (u64(0x3f800000)<<32)|c;}
bool ad(GifGs& g,unsigned r,u64 v){return g.push(tag(),0xe)&&g.push(v,r);}
bool point(GifGs& g,u32 c,u32 z=0){return ad(g,1,color(c))&&ad(g,5,xyz(0,0,z));}
void put(Cpu& c,u32 at,u64 lo,u64 hi){c.write(at,8,lo);c.write(at+8,8,hi);}
u64 dma_tag(unsigned id,unsigned n=0,u32 at=0){return n|(u64(id)<<28)|(u64(at)<<32);}
struct Restore{Cpu& c;std::shared_ptr<GifGs> g;std::shared_ptr<GifDma> d;explicit Restore(Cpu& cpu):c(cpu),g(c.gif()),d(c.gif_dma()){}~Restore(){c.attach_gif(g);c.attach_gif_dma(d);}};
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v={g.remaining(),g.format(),g.register_count(),g.register_index(),g.descriptors(),g.packet_open(),g.pending_vertices(),g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.pre_updates(),g.reglist_writes(),g.vertices(),g.primitives(),g.skipped_primitives(),g.pixel_writes(),g.depth_writes(),g.blended_pixels(),g.image_qwords(),g.uploaded_pixels(),g.texture_uploads(),g.texture_samples(),g.texture_copies(),g.copied_texels(),g.upload_active(),g.upload_remaining(),g.upload_pending_bytes(),g.upload_pending_rgb()};
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    for(auto x:g.depth())v.push_back(x);
    for(auto x:g.texture())v.push_back(x);
    return v;
}
// Independent channel equation uses floating-point floor; production uses integer division.
u32 blend(u32 src,u32 dst,u64 equation,bool rgb24,bool clamp=true){
    const unsigned factor=(equation>>4&3)==0 ? src>>24:(equation>>4&3)==1 ? (rgb24?128:dst>>24):unsigned(equation>>32&255);
    u32 out=src&0xff000000;
    for(unsigned sh=0;sh<24;sh+=8){const int values[]={int(src>>sh&255),int(dst>>sh&255),0};const int result=int(std::floor((values[equation&3]-values[equation>>2&3])*double(factor)/128.0))+values[equation>>6&3];out|=(clamp?u32(std::clamp(result,0,255)):u32(result)&255)<<sh;}
    return out;
}
bool seed(GifGs& g,u32 dst){return ad(g,0x47,0)&&ad(g,0x4c,frame32)&&ad(g,0,0)&&ad(g,0x4a,0)&&point(g,dst);}
bool paint(GifGs& g,u32 src,u64 equation=0x54,bool abe=false,u32 mask=0,u64 test=0,bool pabe=false,bool fba=false){return ad(g,0x4c,frame24|(u64(mask)<<32))&&ad(g,0x42,equation)&&ad(g,0x47,test)&&ad(g,0x49,pabe)&&ad(g,0x4a,fba)&&ad(g,0,abe?0x40:0)&&point(g,src,99);}
unsigned alpha(unsigned column){return std::array<unsigned,4>{0,32,128,224}[column];}
std::vector<Quad> packet(){
    std::vector<Quad> values={{0x30000,0x47},{2,0x4e},{frame32,0x4c},{6,0},{color(0xff181818),1},{xyz(0,0),5},{xyz(64,64),5}};
    // Eight underlying alpha values survive the bottom RGB24 draw.
    for(unsigned row=0;row<2;++row)for(unsigned col=0;col<4;++col){const unsigned x=3+col*15,y=5+row*28;values.push_back({color((alpha(col)<<24)|0x202020),1});values.push_back({xyz(x,y,10),5});values.push_back({xyz(x+13,y+20,10),5});}
    values.push_back({0x46,0});values.push_back({0x54,0x42});values.push_back({color(0x4060c0e0),1});
    for(unsigned row=0;row<2;++row){values.push_back({row?frame24:frame32,0x4c});for(unsigned col=0;col<4;++col){const unsigned x=3+col*15,y=5+row*28;values.push_back({xyz(x,y,100+row),5});values.push_back({xyz(x+13,y+20,100+row),5});}}
    // DATE rejects this 24-bit magenta stripe and its nearer depth.
    for(auto q:std::vector<Quad>{{0x34000,0x47},{color(0xffff00ff),1},{xyz(3,40,500),5},{xyz(61,44,500),5},{0x30000,0x47},{frame32,0x4c}})values.push_back(q);
    std::vector<Quad> out;for(unsigned at=0;at<values.size();){const unsigned n=std::min(64u,unsigned(values.size())-at);out.push_back({tag(n,1,0,false),0xe});for(unsigned k=0;k<n;++k)out.push_back(values[at++]);}
    out.push_back({tag(1,3,1),0x510});out.push_back({0,color(0xffe0f050)});out.push_back({xyz(60,60,0xffffffff),~u64(0)});return out;
}
std::array<u32,2> scene(unsigned x,unsigned y){u32 c=0xff181818,z=0;
    for(unsigned row=0;row<2;++row)for(unsigned col=0;col<4;++col){const unsigned left=3+15*col,top=5+28*row;if(x>=left&&x<left+13&&y>=top&&y<top+20){const u32 dst=(alpha(col)<<24)|0x202020;const u32 shaded=blend(0x4060c0e0,dst,0x54,row!=0);c=row ? (dst&0xff000000)|(shaded&0xffffff):shaded;z=100+row;}}
    if(x==60&&y==60){c=0xffe0f050;z=0xffffffff;}return {c,z};
}
bool target(const GifGs& g){
    // 58 A+D values and a final three-value REGLIST; two GIF tags.
    if(g.qwords()!=62||g.tags()!=2||g.packets()!=1||g.writes()!=61||g.ad_writes()!=58||g.reglist_writes()!=3||g.pre_updates()||g.vertices()!=37||g.primitives()!=19||g.pixel_writes()!=8257||g.depth_writes()!=8257||g.blended_pixels()!=2080||g.texture_samples()||g.image_qwords()||g.uploaded_pixels()||g.texture_uploads()||g.texture_copies()||g.copied_texels()||g.remaining()||g.pending_vertices()||g.packet_open()||g.upload_active()||g.upload_pending_bytes()||g.upload_pending_rgb()||g.upload_remaining()||g.skipped_primitives())return false;
    GifGs defaults;auto regs=defaults.registers();regs[0]=0;regs[1]=color(0xffe0f050);regs[5]=xyz(60,60,0xffffffff);regs[0x47]=0x30000;regs[0x4e]=2;regs[0x42]=0x54;
    if(g.registers()!=regs||g.format()!=1||g.register_count()!=3||g.register_index()||g.descriptors()!=0x510)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){auto p=scene(x,y);if(g.pixels()[y*64+x]!=p[0]||g.depth()[y*64+x]!=p[1]||g.texture()[y*64+x])return false;}
    return true;
}
}
bool prepare_gif_frame24_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,const std::shared_ptr<GifDma>& d){
    if(!prepare_gif_callret_smoke(c,g,d))return false;
    const auto p=packet();for(unsigned n=0;n<p.size();++n)put(c,data+16*n,p[n][0],p[n][1]);
    put(c,root,dma_tag(5,13,root+0x200),~u64(0));for(unsigned n=0;n<13;++n)put(c,root+16+16*n,p[n][0],p[n][1]);put(c,root+224,dma_tag(2,0,last),~u64(0));
    put(c,sub2,dma_tag(3,unsigned(p.size())-16,data+208),~u64(0));put(c,last,dma_tag(7,3),~u64(0));for(unsigned n=0;n<3;++n)put(c,last+16+16*n,p[p.size()-3+n][0],p[p.size()-3+n][1]);return true;
}
bool verify_gif_frame24_smoke(const Cpu& c,const GifGs& g,const GifDma& d){return c.gif().get()==&g&&c.gif_dma().get()==&d&&c.stop==Stop::Break&&c.instructions==18&&c.fault_pc==base+68&&c.pc==base+72&&c.next_pc==base+76&&c.code==13&&!c.fault_address&&!c.delay_slot&&!c.exception_count&&!c.exception.valid&&!c.cp0.status&&!c.cp0.cause&&!c.cp0.epc&&!c.intc_status()&&!c.intc_mask()
    &&c.GPR.r[2].UD[0]==0x70000005&&!c.GPR.r[2].UD[1]&&c.GPR.r[3].UD[0]==last+64&&!c.GPR.r[4].UD[0]&&c.GPR.r[5].UD[0]==4&&c.GPR.r[6].UD[0]==last&&!c.GPR.r[7].UD[0]&&!c.GPR.r[16].UD[0]
    &&d.control()==1&&d.status()==4&&d.chcr()==0x70000005&&d.madr()==last+64&&d.tadr()==last&&!d.qwc()&&!d.asr0()&&!d.asr1()&&!d.stack_depth()&&d.peak_depth()==2&&d.transfers()==1&&d.qwords()==62&&d.chains()==1&&d.tags()==7&&target(g);}
bool gif_frame24_smoke(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context){Restore restore(c);auto d=std::make_shared<GifDma>();bool ready=prepare_gif_frame24_smoke(c,g,d);if(ready)c.run(1000);report_cpu(c,emit,context);char s[320];if(g){std::snprintf(s,sizeof(s),"GIF FRAME24 DMA tags=%llu qwords=%llu peak=%u; GS tags=%llu values=%llu vertices=%llu prim=%llu pixels=%llu zwrite=%llu blend=%llu hash=%08x zhash=%08x",(unsigned long long)d->tags(),(unsigned long long)d->qwords(),d->peak_depth(),(unsigned long long)g->tags(),(unsigned long long)g->writes(),(unsigned long long)g->vertices(),(unsigned long long)g->primitives(),(unsigned long long)g->pixel_writes(),(unsigned long long)g->depth_writes(),(unsigned long long)g->blended_pixels(),g->checksum(),g->depth_checksum());emit(context,s);}bool ok=ready&&verify_gif_frame24_smoke(c,*g,*d);emit(context,ok?"GIF FRAME24 SMOKE PASS":"GIF FRAME24 SMOKE FAIL");return ok;}
TestStats gif_frame24_tests(Cpu& c,const std::shared_ptr<GifGs>& g,Emit emit,void* context,unsigned first_index){
    Restore restore(c);auto d=std::make_shared<GifDma>();TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[220];std::snprintf(s,sizeof(s),"%s GIF %02u %s",ok?"PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    bool formats=true;for(unsigned psm=0;psm<64;++psm){g->reset();g->push(tag(),0xe);auto before=state(*g);const bool ok=g->push(frame32|(u64(psm)<<24),0x4c);formats &= ok==(psm<=1)&&(ok||state(*g)==before);}
    check("FRAME accepts only fixed FBP0/BW1 PSMCT32/24; other formats reject atomically",formats);
    bool bits=true;for(unsigned b=0;b<32;++b)if(b!=24){g->reset();g->push(tag(),0xe);auto before=state(*g);bits &= !g->push(frame24^(u64(1)<<b),0x4c)&&state(*g)==before&&g->push(frame24,0x4c);}
    check("Changed base/stride/reserved FRAME fields reject and the same payload can retry",bits);
    bool high=true;g->reset();for(unsigned dst=0;dst<256;++dst)for(unsigned src=0;src<256;++src){seed(*g,(dst<<24)|0x123456);high &= paint(*g,(src<<24)|0xabcdef)&&g->pixels()[0]==((dst<<24)|0xabcdef);}
    check("All 65536 source/destination alpha pairs retain the previous framebuffer high byte",high);
    bool masks=true;std::vector<u32> masks_to_test={0,0xffffffff,0x00ffffff,0xff000000,0x55555555,0xaaaaaaaa};for(unsigned b=0;b<32;++b)masks_to_test.push_back(1u<<b);for(u32 mask:masks_to_test){seed(*g,0x3576a9c2);paint(*g,0xec987654,0x54,false,mask);const u32 m=mask|0xff000000;masks &= g->pixels()[0]==((0x3576a9c2&m)|(0xec987654&~m));}
    check("Every mask bit composes with mandatory preservation of the high byte",masks);
    bool dest=true;for(unsigned a=0;a<256;++a){seed(*g,(a<<24)|0xc03a51);paint(*g,0x019157c1,0x54,true);dest &= g->pixels()[0]==((a<<24)|0x9157c1);}
    check("Destination-alpha blending uses 128 for every retained high byte",dest);
    bool equations=true;for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b)for(unsigned factor=0;factor<3;++factor)for(unsigned out=0;out<3;++out)for(bool clamp:{false,true}){const u64 eq=a|(b<<2)|(factor<<4)|(out<<6)|(u64(219)<<32);const u32 dst=0x19e13d81,src=0xe740b519;seed(*g,dst);ad(*g,0x46,clamp);paint(*g,src,eq,true);equations &= g->pixels()[0]==((dst&0xff000000)|(blend(src,dst,eq,true,clamp)&0xffffff));}ad(*g,0x46,1);
    check("All 81 ALPHA equations match independent signed floor with clamp and wrap",equations);
    bool pabe=true;for(unsigned a=0;a<256;++a)for(bool enabled:{false,true}){const u32 dst=0x3c805020,src=(a<<24)|0x3050f0;seed(*g,dst);paint(*g,src,0x44,true,0,0,enabled,true);const u32 rgb=enabled&&a<128?src:blend(src,dst,0x44,true);pabe &= g->pixels()[0]==((dst&0xff000000)|(rgb&0xffffff));}
    check("Source alpha and PABE use original bit 7 before FBA despite the 24-bit target",pabe);
    bool atest=true;for(unsigned mode=0;mode<8;++mode)for(unsigned a=0;a<256;++a){seed(*g,0x67123456);const bool pass=mode==1||(mode==2&&a<128)||(mode==3&&a<=128)||(mode==4&&a==128)||(mode==5&&a>=128)||(mode==6&&a>128)||(mode==7&&a!=128);paint(*g,(a<<24)|0xabc123,0x54,false,0,1|(mode<<1)|(128<<4));atest &= g->pixels()[0]==(pass?0x67abc123:0x67123456);}
    check("Every source alpha and ATST comparison remains active on the PSMCT24 target",atest);
    bool routes=true;for(unsigned fail=0;fail<4;++fail)for(bool zmask:{false,true}){g->reset();seed(*g,0x39123456);ad(*g,0x4e,2|(u64(zmask)<<32));const auto before=g->pixel_writes();paint(*g,0x20abcdef,0x54,false,0,0x30001|(fail<<12));const bool col=fail==1||fail==3,z=fail==2&&!zmask;routes &= g->pixels()[0]==(col?0x39abcdef:0x39123456)&&g->depth()[0]==(z?99u:0u)&&g->pixel_writes()==before+col&&g->depth_writes()==unsigned(z);}
    check("All AFAIL routes independently select RGB and depth; ZMSK retains depth",routes);
    bool date=true;for(unsigned a=0;a<256;++a)for(unsigned datm=0;datm<2;++datm){g->reset();seed(*g,(a<<24)|0x123456);ad(*g,0x4e,2);const auto writes=g->pixel_writes();paint(*g,0xffabcdef,0x54,true,0,0x34000|(datm<<15),false,true);date &= g->pixels()[0]==((a<<24)|0x123456)&&!g->depth()[0]&&g->pixel_writes()==writes&&!g->depth_writes()&&!g->blended_pixels();}
    check("PS2-tested DATE on PSMCT24 rejects RGB and depth for both DATM and every high byte",date);
    g->reset();ad(*g,0x4c,frame24);ad(*g,0x47,0x34000);ad(*g,0x4e,2);ad(*g,0,0x170);point(*g,0x80123456,100);
    check("24-bit DATE rejection precedes texture/fog/blend and leaves all fragment counters clear",!g->pixel_writes()&&!g->depth_writes()&&!g->texture_samples()&&!g->blended_pixels());
    bool fba=true;for(unsigned a=0;a<256;++a){seed(*g,(a<<24)|0x123456);paint(*g,0x00abcdef,0x54,false,0,0,false,true);fba &= g->pixels()[0]==((a<<24)|0xabcdef);}
    check("FBA cannot overwrite any retained high byte in a 24-bit framebuffer",fba);
    g->reset();ad(*g,0,6);ad(*g,1,color(0x30204060));ad(*g,5,xyz(1,1));ad(*g,0x4c,frame24);bool pending=g->pending_vertices()==1;ad(*g,5,xyz(3,3));pending &= g->pixels()[65]==0xff204060;ad(*g,5,xyz(3,3));ad(*g,0x4c,frame32);ad(*g,5,xyz(5,5));
    check("FRAME switches preserve pending geometry and the completing kick uses the current format",pending&&g->pixels()[195]==0x30204060&&g->pixel_writes()==8);
    bool geometry=true;for(unsigned prim:{0u,1u,2u,3u,4u,5u,6u,9u,10u,11u,12u,13u}){g->reset();GifGs ref;for(auto* out:{g.get(),&ref}){ad(*out,0,6);ad(*out,1,color(0x80204060));ad(*out,5,xyz(0,0));ad(*out,5,xyz(64,64));ad(*out,0x4c,out==g.get()?frame24:frame32|(u64(0xff000000)<<32));ad(*out,0,prim);for(auto v:std::vector<Quad>{{color(0x20507090),xyz(4,4,1)},{color(0x80b0a030),xyz(24,4,2)},{color(0xe02070f0),xyz(4,24,3)},{color(0x00102030),xyz(24,24,4)}}){ad(*out,1,v[0]);ad(*out,5,v[1]);}}geometry &= g->pixels()==ref.pixels()&&g->depth()==ref.depth()&&g->pixel_writes()==ref.pixel_writes();}
    check("Points, lines, sprites, flat/IIP triangles, strips and fans share RGB24 write masking",geometry);
    bool textures=true;for(unsigned view=0;view<2;++view)for(bool linear:{false,true}){g->reset();GifGs ref;for(auto* out:{g.get(),&ref}){ad(*out,0,6);ad(*out,1,color(0x80204060));ad(*out,5,xyz(0,0));ad(*out,5,xyz(64,64));ad(*out,0x50,(u64(128)<<32)|(u64(1)<<48));ad(*out,0x51,0);ad(*out,0x52,2|(u64(2)<<32));ad(*out,0x53,0);out->push(tag(1,0,2),0);out->push(0x4070605080204060ULL,0xe0208060c04030a0ULL);ad(*out,0x4c,out==g.get()?frame24:frame32|(u64(0xff000000)<<32));ad(*out,6,128|(u64(1)<<14)|(u64(view)<<20)|(u64(1)<<26)|(u64(1)<<30)|(u64(1)<<34)|(u64(1)<<35));ad(*out,0x3b,128);ad(*out,0x14,linear?0x60:0);ad(*out,0x42,0x54);ad(*out,0,0x156);ad(*out,3,0);ad(*out,5,xyz(1,1));ad(*out,3,32|(u64(32)<<16));ad(*out,5,xyz(21,21));}textures &= g->pixels()==ref.pixels()&&g->texture()==ref.texture()&&g->texture_samples()==ref.texture_samples();}
    check("Both texture views and filters remain independent of FRAME format and its alpha policy",textures);
    c.attach_gif(g);const auto retained=state(*g);c.reset();bool lifecycle=state(*g)==retained;g->reset();GifGs cold;
    check("CPU reset retains FRAME and storage; GS reset restores PSMCT32 and cold state",lifecycle&&state(*g)==state(cold));
    bool slots=true;for(unsigned budget=1;budget<=4;++budget){c.reset();g->reset();c.attach_gif(g);g->push(tag(),0xe);c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=frame24;c.GPR.r[2].UD[1]=0x4c;c.write(base,4,0x10000001);c.write(base+4,4,(0x1fu<<26)|(1u<<21)|(2u<<16));c.write(base+8,4,13);for(unsigned n=0;n<4&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);slots &= c.stop==Stop::Break&&c.instructions==3&&g->registers()[0x4c]==frame24&&g->ad_writes()==1;}
    check("Guest SQ in a branch delay slot selects FRAME24 once across split execution budgets",slots);
    c.reset();g->reset();d->reset();c.attach_gif(g);c.attach_gif_dma(d);const std::vector<Quad> normal={{tag(4),0xe},{frame24,0x4c},{color(0x12345678),1},{xyz(2,2),5},{2,0x4a}};for(unsigned n=0;n<normal.size();++n)put(c,data+16*n,normal[n][0],normal[n][1]);c.write(GifDma::ctrl_address,4,1);c.write(GifDma::madr_address,4,data);c.write(GifDma::qwc_address,4,normal.size());auto before=state(*g);bool rollback=!c.write(GifDma::chcr_address,4,0x101)&&state(*g)==before&&!d->transfers();c.write(data+64,8,1);rollback &= c.write(GifDma::chcr_address,4,0x101)&&g->pixels()[130]==0xff345678&&d->transfers()==1;
    check("Late normal DMA errors roll back FRAME and RGB writes; corrected retry commits once",rollback);
    prepare_gif_frame24_smoke(c,g,d);c.run(1000);check("Nested FRAME24 guest independently matches every color/depth/texture word and exact work",verify_gif_frame24_smoke(c,*g,*d));
    const auto expected=state(*g);bool budgets=true;for(unsigned budget=1;budget<=20;++budget){prepare_gif_frame24_smoke(c,g,d);auto initial=state(*g);c.run(0);budgets &= state(*g)==initial&&!c.instructions;for(unsigned n=0;n<20&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(*g)==expected&&verify_gif_frame24_smoke(c,*g,*d);}prepare_gif_frame24_smoke(c,g,d);for(unsigned n=0;n<18;++n)c.step();budgets &= verify_gif_frame24_smoke(c,*g,*d);c.stop=Stop::Cancelled;before=state(*g);budgets &= !c.step()&&c.run(100)==Stop::Cancelled&&state(*g)==before;
    check("Nested scene agrees under public step, budgets 1..20, zero budget and stopped CPU",budgets);
    prepare_gif_frame24_smoke(c,g,d);c.write(last+48,8,1);c.run(9);before=state(*g);rollback=!c.write(GifDma::chcr_address,4,0x105)&&state(*g)==before&&!d->transfers();c.write(last+48,8,xyz(60,60,0xffffffff));c.run(1000);bool negative=verify_gif_frame24_smoke(c,*g,*d);auto& pixels=const_cast<std::array<u32,4096>&>(g->pixels());pixels[33*64+3]^=0x01000000;negative &= !verify_gif_frame24_smoke(c,*g,*d);pixels[33*64+3]^=0x01000000;ad(*g,0x4c,frame24);negative &= !verify_gif_frame24_smoke(c,*g,*d);
    check("Late nested failure rolls back all work and verifier rejects damaged retained alpha/FRAME",rollback&&negative);
    prepare_gif_copy24_smoke(c,g,d);c.run(1000);check("Prior COPY24 guest retains every surface/register and exact work count",verify_gif_copy24_smoke(c,*g,*d));
    g->reset();ad(*g,0x4c,frame24);ad(*g,0x4e,2);ad(*g,0x47,0x30000);ad(*g,0x22,2);ad(*g,0x40,1|(u64(2)<<16)|(u64(1)<<32)|(u64(3)<<48));ad(*g,0,6);ad(*g,1,color(0x00123456));ad(*g,5,xyz(0,0,55));ad(*g,5,xyz(4,4,55));
    check("SCISSOR and SCANMSK still reject outside fragments before RGB24 and depth writes",g->pixel_writes()==4&&g->depth_writes()==4&&g->pixels()[65]==0xff123456&&g->depth()[65]==55&&g->pixels()[129]==0xff000000);
    g->reset();ad(*g,0x50,(u64(128)<<32)|(u64(1)<<48)|(u64(1)<<56));ad(*g,0x51,0);ad(*g,0x52,6|(u64(1)<<32));ad(*g,0x53,0);g->push(tag(1,0,2),0);g->push(~u64(0),~u64(0));bool carry=g->upload_pending_bytes()==1&&g->upload_remaining()==1;ad(*g,0x4c,frame24);carry &= g->upload_pending_bytes()==1&&g->upload_remaining()==1;g->push(tag(1,0,2),0);g->push(0x1122,0);
    check("FRAME changes cannot reinterpret a partial RGB24 IMAGE or its pending bytes",carry&&!g->upload_active()&&!g->upload_pending_bytes()&&g->texture()[5]==0x1122ff);
    return stats;
}
} // namespace vitasx2

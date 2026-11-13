// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 tag(unsigned loops=1,unsigned nreg=1,bool eop=true){return u64(loops)|(eop ? 0x8000:0)|(u64(nreg==16 ? 0:nreg)<<60);}
u64 descriptors(unsigned nreg){u64 v=0;for(unsigned n=0;n<nreg;++n)v|=u64(0xe)<<(4*n);return v;}
bool ad(GifGs& d,unsigned reg,u64 value){return d.push(tag(),0xe) && d.push(value,reg);}
u32 reference(unsigned x,unsigned y) {
    u32 p=0xff282018;
    if(x>=8 && x<40 && y>=8 && y<32)p=0xff4050e0;
    if(x>=24 && x<56 && y>=24 && y<56)p=0xff70d050;
    if(x>=4 && x<20 && y>=44 && y<60)p=0xffe0a040;
    if(x==48 && y==12)p=0xff60e8f0;
    return p;
}
std::vector<u64> device_state(const GifGs& d) {
    std::vector<u64> v={d.remaining(),d.format(),d.reglist_writes(),d.register_count(),d.register_index(),d.descriptors(),d.ad_writes(),d.pre_updates(),d.packet_open(),d.vertex_pending(),d.pending_vertices(),d.qwords(),d.tags(),d.packets(),d.writes(),d.vertices(),d.primitives(),d.pixel_writes(),d.checksum()};
    for(u64 r:d.registers())v.push_back(r);
    for(u32 p:d.pixels())v.push_back(p);
    return v;
}
std::vector<u64> state(const Cpu& c,const GifGs& d) {
    auto v=device_state(d);for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),u64(c.fault_pc),u64(c.fault_address),c.instructions,u64(c.stop),u64(c.delay_slot),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc)})v.push_back(x);
    for(unsigned n=0;n<32;++n){v.push_back(c.GPR.r[n].UD[0]);v.push_back(c.GPR.r[n].UD[1]);}
    return v;
}
void program(Cpu& c,std::initializer_list<u32> code) {
    std::memset(&c.GPR,0,sizeof(c.GPR));c.cp0={};c.exception={};c.exception_count=c.instructions=0;c.pc=base;c.next_pc=base+4;
    c.code=c.fault_pc=c.fault_address=0;c.stop=Stop::Running;c.delay_slot=false;c.exception_mode=ExceptionMode::Stop;
    unsigned n=0;for(u32 w:code)c.write(base+4*n++,4,w);
}
struct Restore {Cpu& c;std::shared_ptr<GifGs> prior;explicit Restore(Cpu& c):c(c),prior(c.gif()){}~Restore(){c.attach_gif(prior);}};
}
bool prepare_gif_smoke(Cpu& c,const std::shared_ptr<GifGs>& d) {
    if(!c.ready() || !d)return false;
    c.reset(base);c.attach_gif(d);d->reset();
    const u64 values[][2]={{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {0xff282018,1},{xy(0,0),5},{xy(64,64),5},{0xff4050e0,1},{xy(8,8),5},{xy(40,32),5},
        {0xff70d050,1},{xy(24,24),5},{xy(56,56),5},{0xffe0a040,1},{xy(4,44),5},{xy(20,60),5},
        {0,0},{0xff60e8f0,1},{xy(48,12),5}};
    c.write(data,8,tag(20));c.write(data+8,8,0xe);
    for(unsigned n=0;n<20;++n){c.write(data+16*(n+1),8,values[n][0]);c.write(data+16*(n+1)+8,8,values[n][1]);}
    const u32 code[]={imm(15,0,8,0x10),imm(13,8,8,0x1000),imm(15,0,9,0x1000),imm(13,9,9,0x6000),imm(9,0,10,21),
        imm(0x1e,8,2,0),imm(0x1f,9,2,0),imm(9,8,8,16),imm(9,10,10,-1),imm(5,10,0,-5),0,brk};
    for(unsigned n=0;n<12;++n)c.write(base+4*n,4,code[n]);
    return true;
}
bool verify_gif_smoke(const Cpu& c,const GifGs& d) {
    if(c.gif().get()!=&d || c.stop!=Stop::Break || c.instructions!=132 || c.fault_pc!=base+44 || c.pc!=base+48 || c.next_pc!=base+52
        || c.code!=brk || c.fault_address || c.delay_slot || c.exception_count || c.exception.valid || c.intc_status() || c.intc_mask()
        || c.GPR.r[2].UD[0]!=xy(48,12) || c.GPR.r[2].UD[1]!=5 || c.GPR.r[8].UD[0]!=data+21*16 || c.GPR.r[9].UD[0]!=GifGs::fifo
        || c.cp0.status || c.cp0.cause || c.cp0.epc || c.cp0.bad_vaddr || c.GPR.r[0].UD[0] || c.GPR.r[0].UD[1]
        || c.GPR.r[10].UD[0] || d.registers()[0]!=0 || d.registers()[1]!=0xff60e8f0 || d.registers()[5]!=xy(48,12)
        || d.registers()[0x18]!=0 || d.registers()[0x4c]!=0x10000 || d.format()!=0 || d.reglist_writes()!=0 || d.remaining() || d.packet_open() || d.vertex_pending() || d.qwords()!=21 || d.tags()!=1 || d.packets()!=1
        || d.writes()!=20 || d.ad_writes()!=20 || d.pre_updates()!=0 || d.vertices()!=9 || d.primitives()!=5 || d.pixel_writes()!=6145)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(d.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
bool gif_smoke(Cpu& c,const std::shared_ptr<GifGs>& d,Emit emit,void* context) {
    Restore restore(c);const bool ready=prepare_gif_smoke(c,d);if(ready)c.run(1000);
    report_cpu(c,emit,context);char line[190];
    if(d){std::snprintf(line,sizeof(line),"GIF qwords=%llu tags=%llu EOP=%llu AD=%llu remaining=%u; GS primitives=%llu pixels=%llu hash=%08x",
        static_cast<unsigned long long>(d->qwords()),static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->packets()),
        static_cast<unsigned long long>(d->ad_writes()),d->remaining(),static_cast<unsigned long long>(d->primitives()),static_cast<unsigned long long>(d->pixel_writes()),d->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_smoke(c,*d);emit(context,ok ? "GIF SMOKE PASS":"GIF SMOKE FAIL");return ok;
}
bool gif_self_tests(Cpu& c,Emit emit,void* context) {
    Restore restore(c);auto d=std::make_shared<GifGs>();c.attach_gif(d);c.reset();unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;char line[190];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",total,name);emit(context,line);};
    bool reset=!d->remaining() && !d->qwords() && !d->packet_open() && !d->vertex_pending() && d->registers()[0x4c]==0x10000;
    for(u32 p:d->pixels())reset &= p==0xff000000;
    check("Explicit device reset initializes black target, selected state and empty parser",reset);

    bool ports=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})ports &= GifGs::port(GifGs::fifo|alias) && c.writable_mapped(GifGs::fifo|alias,16)
        && !c.mapped(GifGs::fifo|alias,16) && !c.main_ram_mapped(GifGs::fifo|alias,16);
    for(u32 bad:{GifGs::fifo-16,GifGs::fifo+16,0xd0006000u})ports &= !GifGs::port(bad) && !c.writable_mapped(bad,16);
    for(u32 address:{0x20006000u,0x30006000u}){u64 value=0;
        ports &= !GifGs::port(address)&&c.main_ram_mapped(address,16)&&c.write(address,8,0x1234567887654321ULL)
            &&c.read(0x6000,8,value)&&value==0x1234567887654321ULL&&!d->qwords()&&!d->writes();}
    check("FIFO keeps strict KSEG aliases; SDK windows access ordinary RAM",ports);

    d->reset();bool header=d->push(tag(2),0xe) && d->remaining()==2 && d->packet_open();
    header &= d->push(0x11223344,1) && d->remaining()==1 && !d->packets();header &= d->push(0,0xf) && !d->remaining() && !d->packet_open() && d->packets()==1;
    check("PACKED A+D consumes exact payload count and EOP completes after its last word",header);

    d->reset();bool sixteen=d->push(tag(1,16),descriptors(16)) && d->remaining()==16;
    for(unsigned n=0;n<16;++n)sixteen &= d->push(n,0xf);
    check("NREG zero encodes sixteen A+D descriptors without a shift-by-64",sixteen && d->writes()==16 && d->packets()==1);

    bool loops=true;for(unsigned nr=1;nr<=16;++nr){d->reset();loops &= d->push(tag(64,nr),descriptors(nr)) && d->remaining()==64*nr;
        for(unsigned n=0;n<64*nr;++n)loops &= d->push(n,0xf);
        loops &= d->writes()==64*nr && d->packets()==1;}
    check("All NREG counts accept bounded NLOOP up to 64 and consume at most 1024 payloads",loops);

    bool reject=true;for(u64 bad:{tag(65),tag()|(u64(1)<<16),tag()|(u64(1)<<46)|(u64(7)<<47),tag()|(u64(6)<<47),tag()|(u64(1)<<58),tag()|(u64(2)<<58),tag()|(u64(3)<<58)}) {
        d->reset();const auto before=device_state(*d);reject &= !d->push(bad,0xe) && device_state(*d)==before;
    }
    for(u64 desc:{u64(2),u64(0xee),u64(6),u64(7)}){d->reset();const auto before=device_state(*d);reject &= !d->push(tag(),desc) && device_state(*d)==before;}
    check("Unsupported modes, PRIM/reserved fields, descriptors and oversized loops reject atomically",reject);

    d->reset();bool empty=d->push(tag(0),0xe) && d->packets()==1 && !d->remaining() && !d->writes();
    empty &= d->push(tag(0,1,false),0xe) && d->packet_open() && d->packets()==1;
    empty &= d->push(tag(0),0xe) && !d->packet_open() && d->packets()==2;
    check("Zero-loop tags and multiple tags preserve packet boundaries without fake register writes",empty);

    d->reset();d->push(tag(2),0xe);d->push(0x12345678,1);const auto partial=device_state(*d);
    bool retry=!d->push(0,0x100) && device_state(*d)==partial && !d->push(0,0x60) && device_state(*d)==partial;
    check("Bad A+D address/high bits preserve the valid prefix and allow a retry",retry && d->push(0,0xf) && d->writes()==2 && d->packets()==1);

    bool regs=true;for(const auto& pair:std::vector<std::pair<u64,u64>>{{8,0},{7,0},{0x10010,0},{0x80000,0x47},{0,0x4c},{0x20000,0x4c},
        {1,0x18},{u64(1)<<16,0x18},{u64(1)<<11,0x40},{u64(1)<<17,5},{1,5},{0,0x19}}) {
        d->reset();d->push(tag(),0xe);const auto before=device_state(*d);regs &= !d->push(pair.first,pair.second) && device_state(*d)==before;
    }
    check("Unknown GS state, textures/tests, wrong frame layout, subpixel data reject before effects",regs);

    d->reset();ad(*d,1,0x3f80000080402010ULL);ad(*d,5,xy(2,3));
    check("Point writes RGBA bytes while preserving raw unused Q bits",d->pixels()[3*64+2]==0x80402010 && d->registers()[1]==0x3f80000080402010ULL
        && d->primitives()==1 && d->pixel_writes()==1);

    bool sprites=true;for(bool reverse:{false,true}){d->reset();ad(*d,0,6);ad(*d,1,0xff0000ff);ad(*d,5,reverse ? xy(7,9):xy(2,3));
        ad(*d,1,0xff00ff00);ad(*d,5,reverse ? xy(2,3):xy(7,9));
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)sprites &= d->pixels()[y*64+x]==(x>=2 && x<7 && y>=3 && y<9 ? 0xff00ff00u:0xff000000u);
        sprites &= d->pixel_writes()==30 && d->primitives()==1 && !d->vertex_pending();}
    check("Sprites use half-open integer coverage, either vertex order and the second vertex color",sprites);

    d->reset();ad(*d,0x18,u64(16)|(u64(32)<<32));ad(*d,0,6);ad(*d,1,0xffffffff);ad(*d,5,xy(0,0));ad(*d,5,xy(3,4));
    check("XYOFFSET subtraction clips negative coordinates before bounded raster loops",d->pixel_writes()==4 && d->pixels()[0]==0xffffffff && d->pixels()[2]==0xff000000);

    d->reset();ad(*d,0x40,u64(2)|(u64(5)<<16)|(u64(3)<<32)|(u64(7)<<48));ad(*d,0,6);ad(*d,1,0xffffffff);ad(*d,5,xy(0,0));ad(*d,5,xy(64,64));
    bool scissor=d->pixel_writes()==20;ad(*d,0x40,u64(5)|(u64(2)<<16));ad(*d,5,xy(0,0));ad(*d,5,xy(64,64));
    check("SCISSOR edges are inclusive and reversed ranges discard without out-of-bounds writes",scissor && d->pixel_writes()==20 && d->primitives()==2);

    bool masks=true;for(u32 mask:{0u,0xffffffffu,0xffu,0xff00ff00u,0x55555555u,0x80000001u}){d->reset();ad(*d,0x4c,0x10000|(u64(mask)<<32));
        ad(*d,1,0x12345678);ad(*d,5,xy(0,0));masks &= d->pixels()[0]==((0xff000000u&mask)|(0x12345678u&~mask));}
    check("FRAME FBMSK preserves selected destination bits including alpha",masks);

    d->reset();d->push(tag(3),0xe);d->push(0xff112233,1);const auto prefix=device_state(*d);
    bool late=!d->push(0,0x62) && device_state(*d)==prefix;late &= d->push(xy(1,1),5) && d->push(0,0xf);
    check("Late stream rejection cannot roll back or duplicate already accepted drawing state",late && d->writes()==3 && d->pixel_writes()==1 && d->pixels()[65]==0xff112233);

    d->reset();ad(*d,0,6);ad(*d,5,xy(0,0));d->push(tag(4),0xe);d->reset();
    check("Device reset abandons partial stream and first vertex, clearing counters and image",!d->remaining() && !d->vertex_pending() && !d->qwords() && d->pixels()[65]==0xff000000);

    bool sq=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned off=0;off<16;++off){d->reset();program(c,{imm(0x1f,1,2,0),brk});
        c.GPR.r[1].UD[0]=(GifGs::fifo+off)|alias;c.GPR.r[2].UD[0]=tag(0);c.GPR.r[2].UD[1]=0xe;
        sq &= c.run(4)==Stop::Break && d->qwords()==1 && d->packets()==1 && !c.exception_count;}
    check("EE SQ sends both 64-bit lanes once through every FIFO alias and align-down offset",sq);

    d->reset();ad(*d,1,0xffffffff);ad(*d,5,xy(1,1));d->push(tag(2),0xe);const auto retained=device_state(*d);c.reset();
    bool ownership=c.gif()==d && device_state(*d)==retained;
    auto held=std::make_shared<GifGs>();std::weak_ptr<GifGs> weak=held;c.attach_gif(held);held.reset();ownership &= !weak.expired();c.attach_gif({});ownership &= weak.expired();c.attach_gif(d);
    check("CPU reset retains device stream/image and shared ownership prevents dangling attachments",ownership);

    d->reset();const auto cold=device_state(*d);bool widths=true;u64 output=0x1234;
    for(unsigned width:{1u,2u,4u,8u})widths &= !c.read(GifGs::fifo,width,output) && output==0x1234 && !c.write(GifGs::fifo,width,0);
    for(unsigned op:{0x1eu,0x2bu,0x3fu,0x2au,0x2eu}){program(c,{imm(op,1,2,0),brk});c.GPR.r[1].UD[0]=GifGs::fifo;
        widths &= c.run(4)==Stop::AddressError && device_state(*d)==cold && !c.exception_count;}
    program(c,{brk});c.pc=GifGs::fifo;c.next_pc=c.pc+4;widths &= c.run(1)==Stop::AddressError && !c.instructions && device_state(*d)==cold;
    c.attach_gif({});program(c,{imm(0x1f,1,2,0),brk});c.GPR.r[1].UD[0]=GifGs::fifo;widths &= c.run(2)==Stop::AddressError && device_state(*d)==cold;c.attach_gif(d);
    check("Scalar/merge/read/fetch and unattached SQ accesses reject without device effects",widths);

    d->reset();d->push(tag(),0xe);const auto waiting=device_state(*d);program(c,{imm(4,0,0,2),imm(0x1f,1,2,0),brk,brk});
    c.GPR.r[1].UD[0]=GifGs::fifo+7;c.GPR.r[2].UD[0]=1;c.GPR.r[2].UD[1]=5;
    check("Invalid payload in an EE delay slot records original address without fake CP0 entry",c.run(8)==Stop::AddressError && c.fault_pc==base+4
        && c.fault_address==GifGs::fifo+7 && !c.exception_count && !c.cp0.cause && device_state(*d)==waiting);

    d->reset();program(c,{imm(4,0,0,1),imm(0x1f,1,2,0),brk});c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=tag(0);c.GPR.r[2].UD[1]=0xe;
    bool slots=c.run(1)==Stop::Budget && !d->qwords() && c.run(1)==Stop::Budget && d->qwords()==1 && c.run(1)==Stop::Break;
    program(c,{imm(0x15,0,0,1),imm(0x1f,1,2,0),brk});c.GPR.r[1].UD[0]=GifGs::fifo;c.GPR.r[2].UD[0]=tag(0);c.GPR.r[2].UD[1]=0xe;
    check("Budget-split SQ delay stores publish once and annulled likely slots publish nothing",slots && c.run(4)==Stop::Break && d->qwords()==1);

    prepare_gif_smoke(c,d);c.run(1000);check("Guest LQ/SQ packet draws the complete independent 64x64 reference image",verify_gif_smoke(c,*d));

    const auto expected=state(c,*d);bool budgets=true;prepare_gif_smoke(c,d);const auto initial=device_state(*d);c.run(0);budgets &= !c.instructions && device_state(*d)==initial;
    c.stop=Stop::Cancelled;const auto cancelled=state(c,*d);budgets &= !c.step() && c.run(1000)==Stop::Cancelled && state(c,*d)==cancelled;
    for(u64 budget=1;budget<=32;++budget){prepare_gif_smoke(c,d);for(unsigned n=0;n<140 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        budgets &= state(c,*d)==expected && verify_gif_smoke(c,*d);}
    prepare_gif_smoke(c,d);for(unsigned n=0;n<132;++n)c.step();
    check("GIF drawing matches public step, zero/stopped work and budgets 1..32",budgets && state(c,*d)==expected);

    bool negative=verify_gif_smoke(c,*d);--c.instructions;negative &= !verify_gif_smoke(c,*d);++c.instructions;
    c.GPR.r[2].UD[1]^=1;negative &= !verify_gif_smoke(c,*d);c.GPR.r[2].UD[1]^=1;
    c.attach_gif({});negative &= !verify_gif_smoke(c,*d);c.attach_gif(d);
    auto& pixels=const_cast<std::array<u32,GifGs::width*GifGs::height>&>(d->pixels());pixels[0]^=1;negative &= !verify_gif_smoke(c,*d);pixels[0]^=1;
    d->push(tag(0),0xe);negative &= !verify_gif_smoke(c,*d);
    prepare_gif_smoke(c,d);c.run(1000);ad(*d,1,0xff000000);ad(*d,5,xy(48,12));negative &= !verify_gif_smoke(c,*d);
    prepare_gif_smoke(c,d);c.run(1000);
    check("Graphics verifier rejects wrong CPU lanes/count, attachment, stream count and image",negative && verify_gif_smoke(c,*d));
    const auto packed=gif_packed_tests(c,d,emit,context,total);passed+=packed.passed;total+=packed.total;
    const auto reglist=gif_reglist_tests(c,d,emit,context,total);passed+=reglist.passed;total+=reglist.total;
    const auto triangles=gif_triangle_tests(c,d,emit,context,total);passed+=triangles.passed;total+=triangles.total;
    const auto gouraud=gif_gouraud_tests(c,d,emit,context,total);passed+=gouraud.passed;total+=gouraud.total;
    const auto strips=gif_strip_fan_tests(c,d,emit,context,total);passed+=strips.passed;total+=strips.total;
    const auto adc=gif_adc_tests(c,d,emit,context,total);passed+=adc.passed;total+=adc.total;
    const auto lines=gif_line_tests(c,d,emit,context,total);passed+=lines.passed;total+=lines.total;
    const auto blend=gif_blend_tests(c,d,emit,context,total);passed+=blend.passed;total+=blend.total;
    const auto alpha_test=gif_alpha_test_tests(c,d,emit,context,total);passed+=alpha_test.passed;total+=alpha_test.total;
    const auto destination_alpha=gif_destination_alpha_tests(c,d,emit,context,total);passed+=destination_alpha.passed;total+=destination_alpha.total;
    const auto depth=gif_depth_tests(c,d,emit,context,total);passed+=depth.passed;total+=depth.total;
    const auto texture=gif_texture_tests(c,d,emit,context,total);passed+=texture.passed;total+=texture.total;
    const auto tfx=gif_tfx_tests(c,d,emit,context,total);passed+=tfx.passed;total+=tfx.total;
    const auto address=gif_address_tests(c,d,emit,context,total);passed+=address.passed;total+=address.total;
    const auto uv=gif_uv_tests(c,d,emit,context,total);passed+=uv.passed;total+=uv.total;
    const auto filter=gif_filter_tests(c,d,emit,context,total);passed+=filter.passed;total+=filter.total;
    const auto textured=gif_textured_triangle_tests(c,d,emit,context,total);passed+=textured.passed;total+=textured.total;
    const auto texline=gif_textured_line_tests(c,d,emit,context,total);passed+=texline.passed;total+=texline.total;
    const auto sizes=gif_size_tests(c,d,emit,context,total);passed+=sizes.passed;total+=sizes.total;
    const auto fog=gif_fog_tests(c,d,emit,context,total);passed+=fog.passed;total+=fog.total;
    const auto xyzf=gif_xyzf_tests(c,d,emit,context,total);passed+=xyzf.passed;total+=xyzf.total;
    const auto scanmask=gif_scanmask_tests(c,d,emit,context,total);passed+=scanmask.passed;total+=scanmask.total;
    const auto prmode=gif_prmode_tests(c,d,emit,context,total);passed+=prmode.passed;total+=prmode.total;
    const auto copies=gif_copy_tests(c,d,emit,context,total);passed+=copies.passed;total+=copies.total;
    const auto directions=gif_direction_tests(c,d,emit,context,total);passed+=directions.passed;total+=directions.total;
    const auto texa=gif_texa_tests(c,d,emit,context,total);passed+=texa.passed;total+=texa.total;
    const auto image24=gif_image24_tests(c,d,emit,context,total);passed+=image24.passed;total+=image24.total;
    const auto copy24=gif_copy24_tests(c,d,emit,context,total);passed+=copy24.passed;total+=copy24.total;
    const auto frame24=gif_frame24_tests(c,d,emit,context,total);passed+=frame24.passed;total+=frame24.total;
    char summary[100];std::snprintf(summary,sizeof(summary),"GIF SELFTEST %u/%u %s",passed,total,passed==total ? "PASS":"FAIL");emit(context,summary);
    return passed==total && total==762;
}
} // namespace vitasx2

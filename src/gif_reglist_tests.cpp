// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_diagnostics.hpp"
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,data=base+0x1000,brk=13;
using Quad=std::array<u64,2>;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u64 xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
u64 color(u32 rgba){return (u64(0x3f800000)<<32)|rgba;}
u64 tag(unsigned loops,unsigned nreg,unsigned format=1,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)
    |(pre ? u64(1)<<46:0)|(u64(prim)<<47)|(u64(format)<<58)|(u64(nreg==16 ? 0:nreg)<<60);}
u64 desc(unsigned count,unsigned value){u64 v=0;for(unsigned n=0;n<count;++n)v|=u64(value)<<(4*n);return v;}
bool ad(GifGs& d,unsigned reg,u64 value){return d.push(tag(1,1,0),0xe) && d.push(value,reg);}
u32 reference(unsigned x,unsigned y) {
    u32 c=0xff282018;
    if(x>=6 && x<30 && y>=6 && y<30)c=0xff40c8e8;
    if(x>=22 && x<58 && y>=14 && y<38)c=0xffdf8840;
    if(x>=8 && x<50 && y>=42 && y<60)c=0xffc068d8;
    if(x==56 && y==52)c=0xffe0f050;
    return c;
}
std::vector<u64> device_state(const GifGs& d) {
    std::vector<u64> v={d.remaining(),d.format(),d.register_count(),d.register_index(),d.descriptors(),d.packet_open(),d.vertex_pending(),d.pending_vertices(),
        d.qwords(),d.tags(),d.packets(),d.writes(),d.ad_writes(),d.pre_updates(),d.reglist_writes(),d.vertices(),d.primitives(),d.pixel_writes(),d.checksum()};
    for(u64 r:d.registers())v.push_back(r);
    for(u32 p:d.pixels())v.push_back(p);
    return v;
}
std::vector<u64> state(const Cpu& c,const GifGs& d) {
    auto v=device_state(d);
    for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),u64(c.fault_pc),u64(c.fault_address),c.instructions,u64(c.stop),u64(c.delay_slot),c.exception_count,
        u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc)})v.push_back(x);
    for(unsigned n=0;n<32;++n){v.push_back(c.GPR.r[n].UD[0]);v.push_back(c.GPR.r[n].UD[1]);}
    return v;
}
void program(Cpu& c,std::initializer_list<u32> code) {
    std::memset(&c.GPR,0,sizeof(c.GPR));c.cp0={};c.exception={};c.exception_count=c.instructions=0;c.pc=base;c.next_pc=base+4;
    c.code=c.fault_pc=c.fault_address=0;c.stop=Stop::Running;c.delay_slot=false;c.exception_mode=ExceptionMode::Stop;
    unsigned n=0;for(u32 w:code)c.write(base+4*n++,4,w);
}
void append_values(std::vector<Quad>& packet,const std::vector<u64>& values) {
    for(unsigned n=0;n<values.size();n+=2)packet.push_back({values[n],n+1<values.size() ? values[n+1]:~u64(0)});
}
}
bool prepare_gif_reglist_smoke(Cpu& c,const std::shared_ptr<GifGs>& d) {
    if(!c.ready() || !d)return false;
    c.reset(base);c.attach_gif(d);d->reset();
    std::vector<Quad> packet={{tag(5,1,0,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},{6,0},
        {tag(4,3,1,false,true,0),0x551}};
    std::vector<u64> rect_values;
    const unsigned rects[][5]={{0xff282018,0,0,64,64},{0xff40c8e8,6,6,30,30},{0xffdf8840,22,14,58,38},{0xffc068d8,8,42,50,60}};
    for(const auto& r:rects){rect_values.push_back(color(r[0]));rect_values.push_back(xy(r[1],r[2]));rect_values.push_back(xy(r[3],r[4]));}
    append_values(packet,rect_values);packet.push_back({tag(1,3),0x510});append_values(packet,{0,color(0xffe0f050),xy(56,52)});
    if(packet.size()!=16)return false;
    for(unsigned n=0;n<packet.size();++n){c.write(data+16*n,8,packet[n][0]);c.write(data+16*n+8,8,packet[n][1]);}
    const u32 code[]={imm(15,0,8,0x10),imm(13,8,8,0x1000),imm(15,0,9,0x1000),imm(13,9,9,0x6000),imm(9,0,10,16),
        imm(0x1e,8,2,0),imm(0x1f,9,2,0),imm(9,8,8,16),imm(9,10,10,-1),imm(5,10,0,-5),0,brk};
    for(unsigned n=0;n<12;++n)c.write(base+4*n,4,code[n]);
    return true;
}
bool verify_gif_reglist_smoke(const Cpu& c,const GifGs& d) {
    if(c.gif().get()!=&d || c.stop!=Stop::Break || c.instructions!=102 || c.fault_pc!=base+44 || c.pc!=base+48 || c.next_pc!=base+52
        || c.code!=brk || c.fault_address || c.delay_slot || c.exception_count || c.exception.valid || c.intc_status() || c.intc_mask()
        || c.cp0.status || c.cp0.cause || c.cp0.epc || c.cp0.bad_vaddr || c.GPR.r[0].UD[0] || c.GPR.r[0].UD[1]
        || c.GPR.r[2].UD[0]!=xy(56,52) || c.GPR.r[2].UD[1]!=~u64(0) || c.GPR.r[8].UD[0]!=data+16*16 || c.GPR.r[9].UD[0]!=GifGs::fifo || c.GPR.r[10].UD[0]
        )return false;
    return verify_gif_reglist_target(d);
}
bool verify_gif_reglist_target(const GifGs& d) {
    if(d.format()!=1 || d.remaining() || d.packet_open() || d.vertex_pending() || d.qwords()!=16 || d.tags()!=3 || d.packets()!=1 || d.writes()!=20
        || d.ad_writes()!=5 || d.reglist_writes()!=15 || d.pre_updates()!=0 || d.register_count()!=3 || d.register_index()!=0 || d.descriptors()!=0x510
        || d.vertices()!=9 || d.primitives()!=5 || d.pixel_writes()!=6293 || d.registers()[0]!=0 || d.registers()[1]!=color(0xffe0f050)
        || d.registers()[5]!=xy(56,52) || d.registers()[0x18] || d.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(d.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
bool gif_reglist_smoke(Cpu& c,const std::shared_ptr<GifGs>& d,Emit emit,void* context) {
    struct Restore {Cpu& c;std::shared_ptr<GifGs> prior;~Restore(){c.attach_gif(prior);}} restore{c,c.gif()};
    const bool ready=prepare_gif_reglist_smoke(c,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    if(d){char line[210];std::snprintf(line,sizeof(line),"GIF REGLIST qwords=%llu tags=%llu EOP=%llu values=%llu AD=%llu RL=%llu PRE=%llu; GS prim=%llu pixels=%llu hash=%08x",
        static_cast<unsigned long long>(d->qwords()),static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->packets()),
        static_cast<unsigned long long>(d->writes()),static_cast<unsigned long long>(d->ad_writes()),static_cast<unsigned long long>(d->reglist_writes()),
        static_cast<unsigned long long>(d->pre_updates()),static_cast<unsigned long long>(d->primitives()),static_cast<unsigned long long>(d->pixel_writes()),d->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_reglist_smoke(c,*d);emit(context,ok ? "GIF REGLIST SMOKE PASS":"GIF REGLIST SMOKE FAIL");return ok;
}
TestStats gif_reglist_tests(Cpu& c,const std::shared_ptr<GifGs>& d,Emit emit,void* context,unsigned first_index) {
    TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[190];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    d->reset();bool pair=d->push(tag(1,2),0x51) && d->push(color(0xff112233),xy(2,3));
    check("REGLIST decodes two raw 64-bit registers per quadword in low/high order",pair && d->format()==1 && d->writes()==2 && d->reglist_writes()==2
        && d->ad_writes()==0 && d->qwords()==2 && d->pixels()[3*64+2]==0xff112233);

    d->reset();bool cross=d->push(tag(2,3),0x510) && d->push(0,color(0xff112233)) && d->push(xy(1,2),0) && d->push(color(0xff445566),xy(3,4));
    check("Odd NREG loops share quadwords across loop boundaries without per-loop padding",cross && d->qwords()==4 && d->reglist_writes()==6
        && !d->remaining() && !d->register_index() && d->pixels()[2*64+1]==0xff112233 && d->pixels()[4*64+3]==0xff445566);

    bool padding=true;for(u64 pad:{~u64(0),u64(7),u64(1)<<32,tag(1,1,0)}){d->reset();padding &= d->push(tag(1,3),0x510)
        && d->push(0,color(0xff112233)) && d->push(xy(1,1),pad) && d->writes()==3 && d->reglist_writes()==3 && d->tags()==1 && d->packets()==1;
        padding &= d->push(tag(0,1,0),0xe) && d->tags()==2 && d->packets()==2;}
    check("An odd final high half is ignored padding and cannot leak into the next tag",padding);

    d->reset();ad(*d,0,6);ad(*d,5,xy(1,1));bool ignored=d->push(tag(0,1,1,true,true,0x7ff),5) && d->registers()[0]==6 && d->vertex_pending();
    ignored &= d->push(tag(1,1,1,true,true,0x7ff),5) && d->push(xy(3,4),~u64(0));
    check("REGLIST ignores PRE/PRIM header commands for both empty and nonempty tags",ignored && !d->pre_updates() && d->primitives()==1 && d->pixel_writes()==6);

    bool counts=true;for(unsigned nr=1;nr<=16;++nr){d->reset();counts &= d->push(tag(64,nr),desc(nr,0xf));
        for(unsigned n=0;n<32*nr;++n)counts &= d->push(~u64(0),~u64(0));
        counts &= d->reglist_writes()==64*nr && d->qwords()==1+32*nr && d->packets()==1 && !d->remaining();}
    check("All NREG counts including zero-as-sixteen consume bounded raw values correctly",counts);

    bool headers=true;for(u64 bad:{tag(65,1),tag(1,1,2),tag(1,1,3),tag(1,1)|(u64(1)<<16)}){d->reset();const auto before=device_state(*d);headers &= !d->push(bad,0xf) && device_state(*d)==before;}
    for(u64 bad_desc:{u64(0xe),u64(2),u64(3),u64(4),u64(6),u64(0xd),u64(0x11)}){d->reset();ad(*d,0,6);ad(*d,5,xy(1,1));const auto before=device_state(*d);
        headers &= !d->push(tag(1,1,1,true,true,0),bad_desc) && device_state(*d)==before;}
    check("Unsupported REGLIST descriptors/A+D, modes, bounds and reserved header fields reject atomically",headers);

    d->reset();d->push(tag(1,2),0x51);const auto color_before=device_state(*d);
    bool color_atomic=!d->push(color(0xff112233),u64(1)<<32) && device_state(*d)==color_before;
    check("Invalid second value cannot partially commit the first RGBAQ register",color_atomic && d->push(color(0xff112233),xy(1,1)) && d->pixels()[65]==0xff112233);

    d->reset();ad(*d,0,6);ad(*d,1,0xffffffff);ad(*d,5,xy(0,0));d->push(tag(1,2),0x05);const auto draw_before=device_state(*d);
    bool draw_atomic=!d->push(xy(64,64),7) && device_state(*d)==draw_before;
    check("Invalid second value prevents first-half raster writes and preserves pending vertex",draw_atomic && d->push(xy(64,64),0)
        && d->primitives()==1 && d->pixel_writes()==4096 && !d->vertex_pending());

    d->reset();d->push(tag(1,2),0x10);const auto first_before=device_state(*d);
    bool first_atomic=!d->push(7,color(0xff112233)) && device_state(*d)==first_before;
    check("An invalid first value leaves the valid second value and descriptor position untouched",first_atomic && d->push(0,color(0xff112233)) && d->writes()==2);

    d->reset();bool prefix=d->push(tag(1,4),0x0510) && d->push(0,color(0xff112233));const auto valid_prefix=device_state(*d);
    prefix &= !d->push(xy(1,1),7) && device_state(*d)==valid_prefix && d->push(xy(1,1),0);
    check("Rejected REGLIST quadword retains earlier valid prefix and can be retried once",prefix && d->qwords()==3 && d->writes()==4 && d->pixel_writes()==1 && d->pixels()[65]==0xff112233);

    d->reset();bool raw=d->push(tag(1,1),1) && d->push(0xdeadbeef89abcdefULL,0) && d->registers()[1]==0xdeadbeef89abcdefULL;
    raw &= d->push(tag(1,1,0),1) && d->push(u64(0x33)|(u64(0x22)<<32),u64(0x11)|(u64(0xff)<<32));
    check("REGLIST preserves raw RGBAQ bits while the next PACKED RGBA restores packed Q=1.0",raw && d->registers()[1]==0x3f800000ff112233ULL);

    d->reset();const auto regs=d->registers();const auto pixels=d->pixels();bool nop=d->push(tag(1,2,1,true,true,0x7ff),0xff) && d->push(~u64(0),~u64(0));
    check("Both raw NOP slots discard all bits without GS/AD/PRE effects",nop && d->writes()==2 && d->reglist_writes()==2 && !d->ad_writes() && !d->pre_updates() && d->registers()==regs && d->pixels()==pixels);

    bool sq=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned off:{0u,7u,15u}){d->reset();d->push(tag(1,2),0x51);program(c,{imm(0x1f,1,2,0),brk});
        c.GPR.r[1].UD[0]=(GifGs::fifo+off)|alias;c.GPR.r[2].UD[0]=color(0xff112233);c.GPR.r[2].UD[1]=xy(2,3);
        sq &= c.run(4)==Stop::Break && d->reglist_writes()==2 && d->pixels()[3*64+2]==0xff112233;}
    d->reset();d->push(tag(1,2),0x51);const auto waiting=device_state(*d);program(c,{imm(4,0,0,1),imm(0x1f,1,2,0),brk});
    c.GPR.r[1].UD[0]=GifGs::fifo+7;c.GPR.r[2].UD[0]=color(0xff112233);c.GPR.r[2].UD[1]=u64(1)<<32;
    sq &= c.run(8)==Stop::AddressError && c.fault_pc==base+4 && c.fault_address==GifGs::fifo+7 && !c.exception_count && device_state(*d)==waiting;
    check("EE SQ preserves REGLIST half order/aliases and rejects both halves together in a delay slot",sq);

    prepare_gif_reglist_smoke(c,d);c.run(1000);check("Guest PACKED setup and REGLIST draws match the independent complete image",verify_gif_reglist_smoke(c,*d));

    const auto expected=state(c,*d);bool budgets=true;prepare_gif_reglist_smoke(c,d);const auto initial=device_state(*d);c.run(0);budgets &= !c.instructions && device_state(*d)==initial;
    c.stop=Stop::Cancelled;const auto stopped=state(c,*d);budgets &= !c.step() && c.run(1000)==Stop::Cancelled && state(c,*d)==stopped;
    for(u64 budget=1;budget<=32;++budget){prepare_gif_reglist_smoke(c,d);for(unsigned n=0;n<110 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        budgets &= state(c,*d)==expected && verify_gif_reglist_smoke(c,*d);}
    prepare_gif_reglist_smoke(c,d);for(unsigned n=0;n<102;++n)c.step();
    check("REGLIST replay matches public step, zero/stopped work and budgets 1..32",budgets && state(c,*d)==expected);

    bool negative=verify_gif_reglist_smoke(c,*d);--c.instructions;negative &= !verify_gif_reglist_smoke(c,*d);++c.instructions;
    c.GPR.r[2].UD[1]=0;negative &= !verify_gif_reglist_smoke(c,*d);c.GPR.r[2].UD[1]=~u64(0);
    auto& frame=const_cast<std::array<u32,GifGs::width*GifGs::height>&>(d->pixels());frame[0]^=1;negative &= !verify_gif_reglist_smoke(c,*d);frame[0]^=1;
    c.attach_gif({});negative &= !verify_gif_reglist_smoke(c,*d);c.attach_gif(d);d->push(tag(0,1,0),0xe);negative &= !verify_gif_reglist_smoke(c,*d);
    prepare_gif_reglist_smoke(c,d);c.run(1000);check("REGLIST verifier rejects wrong work, padding lane, image, attachment and parser state",negative && verify_gif_reglist_smoke(c,*d));
    return stats;
}
} // namespace vitasx2

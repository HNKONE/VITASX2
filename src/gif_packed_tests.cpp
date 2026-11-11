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
u64 raw_xy(unsigned x,unsigned y){return u64(x*16)|(u64(y*16)<<16);}
Quad xyz(unsigned x,unsigned y){return {u64(x*16)|(u64(y*16)<<32),0};}
Quad rgba(u32 c){return {u64(c&255)|(u64((c>>8)&255)<<32),u64((c>>16)&255)|(u64(c>>24)<<32)};}
u64 tag(unsigned loops,unsigned nreg,bool eop=true,bool pre=false,unsigned prim=0){return u64(loops)|(eop ? 0x8000:0)|(pre ? u64(1)<<46:0)
    |(u64(prim)<<47)|(u64(nreg==16 ? 0:nreg)<<60);}
bool push(GifGs& d,const Quad& q){return d.push(q[0],q[1]);}
bool ad(GifGs& d,unsigned reg,u64 value){return d.push(tag(1,1),0xe) && d.push(value,reg);}
u32 reference(unsigned x,unsigned y) {
    u32 c=0xff282018;
    if(x>=4 && x<28 && y>=4 && y<28)c=0xff3088f0;
    if(x>=20 && x<60 && y>=16 && y<36)c=0xffcc60b0;
    if(x>=8 && x<48 && y>=40 && y<60)c=0xffb8c838;
    if(x==56 && y==52)c=0xfff0f0f0;
    return c;
}
std::vector<u64> device_state(const GifGs& d) {
    std::vector<u64> v={d.remaining(),d.format(),d.reglist_writes(),d.register_count(),d.register_index(),d.descriptors(),d.packet_open(),d.vertex_pending(),d.pending_vertices(),
        d.qwords(),d.tags(),d.packets(),d.writes(),d.ad_writes(),d.pre_updates(),d.vertices(),d.primitives(),d.pixel_writes(),d.checksum()};
    for(u64 r:d.registers())v.push_back(r);
    for(u32 p:d.pixels())v.push_back(p);
    return v;
}
std::vector<u64> state(const Cpu& c,const GifGs& d) {
    auto v=device_state(d);
    for(u64 x:{u64(c.pc),u64(c.next_pc),u64(c.code),u64(c.fault_pc),u64(c.fault_address),c.instructions,u64(c.stop),u64(c.delay_slot),
        c.exception_count,u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc)})v.push_back(x);
    for(unsigned n=0;n<32;++n){v.push_back(c.GPR.r[n].UD[0]);v.push_back(c.GPR.r[n].UD[1]);}
    return v;
}
void program(Cpu& c,std::initializer_list<u32> code) {
    std::memset(&c.GPR,0,sizeof(c.GPR));c.cp0={};c.exception={};c.exception_count=c.instructions=0;c.pc=base;c.next_pc=base+4;
    c.code=c.fault_pc=c.fault_address=0;c.stop=Stop::Running;c.delay_slot=false;c.exception_mode=ExceptionMode::Stop;
    unsigned n=0;for(u32 w:code)c.write(base+4*n++,4,w);
}
}
bool prepare_gif_packed_smoke(Cpu& c,const std::shared_ptr<GifGs>& d) {
    if(!c.ready() || !d)return false;
    c.reset(base);c.attach_gif(d);d->reset();
    std::vector<Quad> packet={{tag(4,1,false),0xe},{0x10000,0x4c},{(u64(63)<<16)|(u64(63)<<48),0x40},{0,0x18},{0,0x47},
        {tag(4,3,false,true,6),0x551}};
    const unsigned rects[][5]={{0xff282018,0,0,64,64},{0xff3088f0,4,4,28,28},{0xffcc60b0,20,16,60,36},{0xffb8c838,8,40,48,60}};
    for(const auto& r:rects){packet.push_back(rgba(r[0]));packet.push_back(xyz(r[1],r[2]));packet.push_back(xyz(r[3],r[4]));}
    packet.push_back({tag(1,3),0x510});packet.push_back({0,0});packet.push_back(rgba(0xfff0f0f0));packet.push_back(xyz(56,52));
    if(packet.size()!=22)return false;
    for(unsigned n=0;n<packet.size();++n){c.write(data+16*n,8,packet[n][0]);c.write(data+16*n+8,8,packet[n][1]);}
    const u32 code[]={imm(15,0,8,0x10),imm(13,8,8,0x1000),imm(15,0,9,0x1000),imm(13,9,9,0x6000),imm(9,0,10,22),
        imm(0x1e,8,2,0),imm(0x1f,9,2,0),imm(9,8,8,16),imm(9,10,10,-1),imm(5,10,0,-5),0,brk};
    for(unsigned n=0;n<12;++n)c.write(base+4*n,4,code[n]);
    return true;
}
bool verify_gif_packed_smoke(const Cpu& c,const GifGs& d) {
    if(c.gif().get()!=&d || c.stop!=Stop::Break || c.instructions!=138 || c.fault_pc!=base+44 || c.pc!=base+48 || c.next_pc!=base+52
        || c.code!=brk || c.fault_address || c.delay_slot || c.exception_count || c.exception.valid || c.intc_status() || c.intc_mask()
        || c.cp0.status || c.cp0.cause || c.cp0.epc || c.cp0.bad_vaddr || c.GPR.r[0].UD[0] || c.GPR.r[0].UD[1]
        || c.GPR.r[2].UD[0]!=xyz(56,52)[0] || c.GPR.r[2].UD[1] || c.GPR.r[8].UD[0]!=data+22*16 || c.GPR.r[9].UD[0]!=GifGs::fifo || c.GPR.r[10].UD[0]
        || d.format()!=0 || d.reglist_writes()!=0 || d.remaining() || d.packet_open() || d.vertex_pending() || d.qwords()!=22 || d.tags()!=3 || d.packets()!=1 || d.writes()!=19
        || d.ad_writes()!=4 || d.pre_updates()!=1 || d.register_count()!=3 || d.register_index()!=0 || d.descriptors()!=0x510
        || d.vertices()!=9 || d.primitives()!=5 || d.pixel_writes()!=6273 || d.registers()[0]!=0 || d.registers()[1]!=0x3f800000fff0f0f0ULL
        || d.registers()[5]!=raw_xy(56,52) || d.registers()[0x18] || d.registers()[0x4c]!=0x10000)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)if(d.pixels()[y*64+x]!=reference(x,y))return false;
    return true;
}
bool gif_packed_smoke(Cpu& c,const std::shared_ptr<GifGs>& d,Emit emit,void* context) {
    struct Restore {Cpu& c;std::shared_ptr<GifGs> prior;~Restore(){c.attach_gif(prior);}} restore{c,c.gif()};
    const bool ready=prepare_gif_packed_smoke(c,d);if(ready)c.run(1000);report_cpu(c,emit,context);
    if(d){char line[210];std::snprintf(line,sizeof(line),"GIF PACKED qwords=%llu tags=%llu EOP=%llu payloads=%llu AD=%llu PRE=%llu; GS primitives=%llu pixels=%llu hash=%08x",
        static_cast<unsigned long long>(d->qwords()),static_cast<unsigned long long>(d->tags()),static_cast<unsigned long long>(d->packets()),
        static_cast<unsigned long long>(d->writes()),static_cast<unsigned long long>(d->ad_writes()),static_cast<unsigned long long>(d->pre_updates()),
        static_cast<unsigned long long>(d->primitives()),static_cast<unsigned long long>(d->pixel_writes()),d->checksum());emit(context,line);}
    const bool ok=ready && verify_gif_packed_smoke(c,*d);emit(context,ok ? "GIF PACKED SMOKE PASS":"GIF PACKED SMOKE FAIL");return ok;
}
TestStats gif_packed_tests(Cpu& c,const std::shared_ptr<GifGs>& d,Emit emit,void* context,unsigned first_index) {
    TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char line[190];std::snprintf(line,sizeof(line),"%s GIF %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,line);};
    d->reset();bool mixed=d->push(tag(2,5),0xfe510);
    for(unsigned n=0;n<2;++n){mixed &= d->register_index()==0 && d->push(0,0) && push(*d,rgba(0xff112233+n)) && push(*d,xyz(n+1,n+2))
        && d->push(0,0xf) && d->push(~u64(0),~u64(0));}
    check("Mixed PRIM/RGBA/XYZ2/A+D/NOP descriptors cycle in order across NLOOP",mixed && d->writes()==10 && d->ad_writes()==2 && d->primitives()==2 && !d->remaining() && d->register_index()==0);

    d->reset();bool pre=d->push(tag(1,2,true,true,6),0x55) && d->registers()[0]==6 && d->pre_updates()==1 && !d->writes();
    pre &= push(*d,xyz(1,1)) && d->vertex_pending() && push(*d,xyz(3,4));
    check("PRE applies the validated PRIM before the first payload without counting it as payload",pre && d->pixel_writes()==6 && d->primitives()==1);

    d->reset();ad(*d,0,6);ad(*d,5,raw_xy(1,1));const auto image=d->pixels();const auto pre_count=d->pre_updates();
    bool zero=d->push(tag(0,1,true,true,0),0) && d->registers()[0]==6 && d->vertex_pending() && d->pixels()==image && d->pre_updates()==pre_count;
    zero &= ad(*d,5,raw_xy(3,4));check("Zero-loop PRE is ignored and does not discard a pending sprite vertex",zero && d->primitives()==1 && d->pixel_writes()==6);

    bool atomic=true;for(u64 bad_desc:{u64(2),u64(0x25)}){d->reset();ad(*d,0,6);ad(*d,5,raw_xy(1,1));const auto before=device_state(*d);
        atomic &= !d->push(tag(1,1,true,true,0),bad_desc) && device_state(*d)==before;}
    for(unsigned prim:{8u,7u,0x10u,0x200u}){d->reset();const auto before=device_state(*d);atomic &= !d->push(tag(1,1,true,true,prim),0xe) && device_state(*d)==before;}
    check("A bad descriptor or PRE primitive rejects the whole tag before GS or vertex changes",atomic);

    bool colors=true;for(unsigned lane=0;lane<4;++lane)for(unsigned byte=0;byte<256;++byte){d->reset();const u32 color=0x807f01ffu^(u32(byte)<<(8*lane));
        colors &= d->push(tag(1,1),1) && push(*d,rgba(color)) && d->registers()[1]==((u64(0x3f800000)<<32)|color);}
    check("Packed RGBA independently routes every byte value from four 32-bit lanes",colors);

    d->reset();ad(*d,1,0xdeadbeef11223344ULL);bool q=d->push(tag(1,1),1) && push(*d,rgba(0x89abcdef));
    check("Packed RGBA uses GIF Q=1.0 independently of previous A+D RGBAQ bits",q && d->registers()[1]==0x3f80000089abcdefULL);

    bool padding=true;for(unsigned half=0;half<2;++half)for(unsigned bit=0;bit<64;++bit)if(!((bit<8) || (bit>=32 && bit<40))){
        d->reset();d->push(tag(1,1),1);const auto before=device_state(*d);Quad v={0,0};v[half]=u64(1)<<bit;
        padding &= !push(*d,v) && device_state(*d)==before && push(*d,rgba(0xff112233));}
    check("Reserved RGBA lane bits reject atomically and preserve the current descriptor for retry",padding);

    bool positions=true;for(unsigned x:{0u,1u,63u,64u,4095u})for(unsigned y:{0u,1u,63u,64u,4095u}){d->reset();positions &= d->push(tag(1,1),5) && push(*d,xyz(x,y))
        && d->registers()[5]==raw_xy(x,y) && d->primitives()==1 && d->pixel_writes()==(x<64 && y<64 ? 1u:0u);}
    check("Packed XYZ2 reads X/Y from separate lanes, clips safely and retains raw GS XY",positions);

    bool xyz_reject=true;for(const Quad v:std::vector<Quad>{{1,0},{u64(1)<<16,0},{u64(1)<<48,0},{0,u64(1)<<32},{0,u64(1)<<46},{0,u64(1)<<63}}){
        d->reset();d->push(tag(1,1),5);const auto before=device_state(*d);xyz_reject &= !push(*d,v) && device_state(*d)==before && push(*d,xyz(1,1));}
    check("Subpixel/XYZ padding and reserved Z lane bits reject before vertex or stream effects",xyz_reject);

    d->reset();ad(*d,0,6);ad(*d,5,raw_xy(1,1));d->push(tag(1,1),0);const auto pending=device_state(*d);
    bool prim=!d->push(7,0) && device_state(*d)==pending && !d->push(0,1) && device_state(*d)==pending && !d->push(u64(1)<<32,0) && device_state(*d)==pending;
    check("Packed PRIM rejects unknown bits before reset; valid PRIM discards a pending vertex",prim && d->push(0,0) && !d->vertex_pending() && d->registers()[0]==0);

    d->reset();const auto regs=d->registers();const auto pixels=d->pixels();bool nop=d->push(tag(1,1),0xf) && d->push(~u64(0),~u64(0));
    check("Packed NOP discards all 128 bits without A+D or GS writes",nop && d->registers()==regs && d->pixels()==pixels && d->writes()==1 && !d->ad_writes() && !d->vertices());

    d->reset();d->push(tag(2,3),0xf51);push(*d,rgba(0xff112233));const auto split=device_state(*d);c.reset();bool pause=device_state(*d)==split && d->register_index()==1;
    pause &= push(*d,xyz(2,3)) && d->push(123,456) && push(*d,rgba(0xff445566)) && push(*d,xyz(4,5)) && d->push(789,12);
    check("Descriptor index survives CPU reset and wraps correctly across a paused loop",pause && d->writes()==6 && d->primitives()==2 && !d->remaining() && d->register_index()==0);

    bool sq=true;for(u32 alias:{0u,0x80000000u,0xa0000000u}){d->reset();d->push(tag(1,1),1);program(c,{imm(0x1f,1,2,0),brk});
        c.GPR.r[1].UD[0]=(GifGs::fifo+15)|alias;const auto color=rgba(0x89abcdef);c.GPR.r[2].UD[0]=color[0];c.GPR.r[2].UD[1]=color[1];
        sq &= c.run(4)==Stop::Break && d->registers()[1]==0x3f80000089abcdefULL && d->writes()==1 && !d->ad_writes();}
    d->reset();d->push(tag(1,1),5);const auto waiting=device_state(*d);program(c,{imm(4,0,0,1),imm(0x1f,1,2,0),brk});
    c.GPR.r[1].UD[0]=GifGs::fifo+7;c.GPR.r[2].UD[1]=u64(1)<<46;
    sq &= c.run(8)==Stop::AddressError && c.fault_pc==base+4 && c.fault_address==GifGs::fifo+7 && !c.exception_count && device_state(*d)==waiting;
    check("EE SQ preserves packed lane/alias layout and rejects reserved XYZ bits in a delay slot without effects",sq);

    prepare_gif_packed_smoke(c,d);c.run(1000);check("Mixed-tag guest renders the complete independent packed-register reference image",verify_gif_packed_smoke(c,*d));

    const auto expected=state(c,*d);bool budgets=true;prepare_gif_packed_smoke(c,d);const auto initial=device_state(*d);c.run(0);budgets &= !c.instructions && device_state(*d)==initial;
    c.stop=Stop::Cancelled;const auto stopped=state(c,*d);budgets &= !c.step() && c.run(1000)==Stop::Cancelled && state(c,*d)==stopped;
    for(u64 budget=1;budget<=32;++budget){prepare_gif_packed_smoke(c,d);for(unsigned n=0;n<145 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        budgets &= state(c,*d)==expected && verify_gif_packed_smoke(c,*d);}
    prepare_gif_packed_smoke(c,d);for(unsigned n=0;n<138;++n)c.step();
    check("Packed descriptor loops match public step, zero/stopped work and budgets 1..32",budgets && state(c,*d)==expected);

    bool negative=verify_gif_packed_smoke(c,*d);--c.instructions;negative &= !verify_gif_packed_smoke(c,*d);++c.instructions;
    c.GPR.r[2].UD[1]=1;negative &= !verify_gif_packed_smoke(c,*d);c.GPR.r[2].UD[1]=0;
    auto& frame=const_cast<std::array<u32,GifGs::width*GifGs::height>&>(d->pixels());frame[0]^=1;negative &= !verify_gif_packed_smoke(c,*d);frame[0]^=1;
    c.attach_gif({});negative &= !verify_gif_packed_smoke(c,*d);c.attach_gif(d);d->push(tag(0,1),0xe);negative &= !verify_gif_packed_smoke(c,*d);
    prepare_gif_packed_smoke(c,d);c.run(1000);check("Packed verifier rejects wrong work, wire lanes, image, attachment and tag state",negative && verify_gif_packed_smoke(c,*d));
    return stats;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,stat=Cpu::intc_stat_address,mask=Cpu::intc_mask_address;
constexpr u32 aliases[]={stat,0x9000f000,0xb000f000};
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 low_mask(unsigned bytes){return bytes==4 ? ~u32(0) : (u32(1)<<(8*bytes))-1;}
u64 sign(u32 v,unsigned bits){return (v&(u32(1)<<(bits-1))) ? u64(v)|(~u64(0)<<bits) : v;}
void seed(Cpu& c,u32 status,u32 enabled_mask=0) {
    c.write(stat,4,~u32(0));c.write(mask,4,c.intc_mask());
    for(unsigned bit=0;bit<32;++bit)if(status&(u32(1)<<bit))c.request_intc(bit);
    c.write(mask,4,enabled_mask);
}
void restart(Cpu& c,std::initializer_list<u32> code,u32 status=0) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;c.instructions=c.exception_count=0;
    c.exception={};c.cp0={};c.cp0.status=status;c.exception_mode=ExceptionMode::Stop;
    std::memset(&c.GPR,0,sizeof(c.GPR));std::memset(c.fpr,0,sizeof(c.fpr));
    c.fcr31=c.fpu_acc=c.sa=0;unsigned at=base;for(u32 v:code){c.write(at,4,v);at+=4;}
}
}

TestStats intc_lane_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;auto check=[&](const char* name,bool ok){
        ++stats.total;if(ok)++stats.passed;char line[180];
        std::snprintf(line,sizeof(line),"%s %03u INTC-LANE %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.clear_rom();c.reset(base);bool mapping=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u}) {
        for(unsigned lane=0;lane<4;++lane)mapping &= c.mapped(a+regoff+lane,1) && c.writable_mapped(a+regoff+lane,1) && !c.main_ram_mapped(a+regoff+lane,1);
        for(unsigned lane:{0u,2u})mapping &= c.mapped(a+regoff+lane,2) && c.writable_mapped(a+regoff+lane,2);
        for(unsigned lane:{1u,3u})mapping &= !c.mapped(a+regoff+lane,2);
        for(unsigned lane=4;lane<16;++lane)mapping &= !c.mapped(a+regoff+lane,1);
    }
    check("Byte/half mapping shares aliases with exact word boundaries",mapping);

    seed(c,0x80ff7f01,0x82a5);bool reads=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned width:{1u,2u,4u})for(unsigned lane=0;lane<4;lane+=width) {
        u64 v=~u64(0);const u32 raw=regoff ? 0x82a5 : 0x80ff7f01;
        reads &= c.read(a+regoff+lane,width,v) && v==((raw>>(8*lane))&low_mask(width)) && c.intc_status()==0x80ff7f01 && c.intc_mask()==0x82a5;
    }
    check("Host reads select little-endian lanes without clearing requests",reads);

    bool byte_stat=true;seed(c,~u32(0));
    for(u32 a:aliases)for(unsigned lane=0;lane<4;++lane)for(u32 v=0;v<256 && byte_stat;++v) {
        byte_stat &= c.write(a+lane,1,0xffffffffffff0000ULL|v) && c.intc_status()==~(v<<(8*lane));
        for(unsigned bit=0;bit<8;++bit)c.request_intc(8*lane+bit);
    }
    check("STAT byte W1C: all 256 commands, lanes and aliases",byte_stat);

    bool half_stat=true;seed(c,~u32(0));
    for(unsigned lane:{0u,2u})for(u32 v=0;v<65536 && half_stat;++v) {
        half_stat &= c.write(stat+lane,2,0xffffffffffff0000ULL|v) && c.intc_status()==~(v<<(8*lane));
        for(unsigned bit=0;bit<16;++bit)c.request_intc(8*lane+bit);
    }
    for(u32 a:aliases)for(unsigned lane:{0u,2u})for(u32 v:{0u,1u,0x8000u,0xffffu}) {
        seed(c,~u32(0));half_stat &= c.write(a+lane,2,v) && c.intc_status()==~(v<<(8*lane));
    }
    check("STAT half W1C: all 65536 commands in both halves",half_stat);

    bool byte_mask=true;seed(c,0x80808081);
    for(u32 a:aliases)for(unsigned lane=0;lane<4;++lane)for(u32 v=0;v<256 && byte_mask;++v) {
        const u32 expected=(v<<(8*lane))&0xffff;
        byte_mask &= c.write(a+16+lane,1,0xffffffffffff0000ULL|v) && c.intc_mask()==expected
            && c.write(a+16+lane,1,v) && !c.intc_mask() && c.intc_status()==0x80808081;
    }
    check("MASK byte XOR: all commands, zero other lanes and ignored high bytes",byte_mask);

    bool half_mask=true;seed(c,0x80808081);
    for(unsigned lane:{0u,2u})for(u32 v=0;v<65536 && half_mask;++v) {
        const u32 expected=lane ? 0 : v;
        half_mask &= c.write(mask+lane,2,0xffffffffffff0000ULL|v) && c.intc_mask()==expected
            && c.write(mask+lane,2,v) && !c.intc_mask() && c.intc_status()==0x80808081;
    }
    check("MASK half XOR: all 65536 values; upper half cannot change low mask",half_mask);

    bool byte_load=true;
    for(u32 a:aliases)for(unsigned lane=0;lane<4;++lane)for(u32 v=0;v<256;++v)for(unsigned op:{0x20u,0x24u})for(unsigned rt:{0u,2u}) {
        seed(c,v<<(8*lane));restart(c,{imm(op,1,rt,int(lane)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[1]=0x1122334455667788ULL;
        const u64 expected=op==0x20 ? sign(v,8) : v;
        byte_load &= c.run(4)==Stop::Break && c.instructions==2 && c.GPR.r[rt].UD[0]==(rt ? expected : 0)
            && c.GPR.r[2].UD[1]==0x1122334455667788ULL && c.intc_status()==(v<<(8*lane)) && !c.exception_count;
    }
    check("LB/LBU all byte patterns, aliases, signs, r0 and upper GPR bits",byte_load);

    bool half_load=true;
    for(u32 a:aliases)for(unsigned lane:{0u,2u})for(u32 v:{0u,1u,0x7fffu,0x8000u,0x8001u,0xffffu,0x1234u})for(unsigned op:{0x21u,0x25u})for(unsigned rt:{0u,2u}) {
        seed(c,v<<(8*lane));restart(c,{imm(op,1,rt,int(lane)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[1]=~u64(0);
        const u64 expected=op==0x21 ? sign(v,16) : v;
        half_load &= c.run(4)==Stop::Break && c.GPR.r[rt].UD[0]==(rt ? expected : 0) && c.GPR.r[2].UD[1]==~u64(0) && !c.exception_count;
    }
    check("LH/LHU sign boundaries, all half lanes, aliases and zero destination",half_load);

    bool stores=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned width:{1u,2u})for(unsigned lane=0;lane<4;lane+=width)for(unsigned rt:{0u,2u}) {
        seed(c,~u32(0));restart(c,{imm(width==1 ? 0x28 : 0x29,1,rt,int(regoff+lane)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=0xdeadbeef7654c3a5ULL;
        const u32 command=(rt ? 0xc3a5u&low_mask(width) : 0)<<(8*lane);
        stores &= c.run(4)==Stop::Break && !c.exception_count && c.GPR.r[2].UD[0]==0xdeadbeef7654c3a5ULL
            && c.intc_status()==(regoff ? ~u32(0) : ~command) && c.intc_mask()==(regoff ? command&0xffff : 0);
    }
    check("SB/SH truncate sources and issue W1C/XOR commands through every alias",stores);

    bool alignment=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned lane:{1u,3u})for(unsigned op:{0x21u,0x25u,0x29u})for(unsigned rt:{0u,2u})for(bool delay:{false,true}) {
        seed(c,0x80000004,4);const u32 insn=imm(op,1,rt,int(regoff+lane));
        if(delay)restart(c,{imm(4,0,0,2),insn,0,13});else restart(c,{insn,13});c.GPR.r[1].UD[0]=a;
        const u32 cause=(op==0x29 ? 0x14u : 0x10u)|(delay ? 0x80000000u : 0);
        alignment &= c.run(4)==Stop::AddressError && c.cp0.cause==cause && c.cp0.epc==base && c.cp0.bad_vaddr==a+regoff+lane
            && c.intc_status()==0x80000004 && c.intc_mask()==4 && c.exception_count==1;
    }
    check("Misaligned half loads/stores retain AdEL/AdES, EPC, BD and r0 checks",alignment);

    bool invalid=true;seed(c,0x80000004,4);
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned lane=0;lane<4;++lane)for(unsigned width:{0u,1u,2u,3u,4u,8u,16u}) {
        if((width==1 || width==2 || width==4) && !(lane&(width-1)))continue;
        u64 v=0x123456789abcdef0ULL;
        invalid &= !c.read(a+regoff+lane,width,v) && v==0x123456789abcdef0ULL && !c.write(a+regoff+lane,width,~u64(0))
            && c.intc_status()==0x80000004 && c.intc_mask()==4;
    }
    for(u32 a:aliases)invalid &= !c.mapped(a,std::numeric_limits<std::size_t>::max()) && !c.mapped(a-1,2) && !c.mapped(a+4,1);
    check("Host misalignment, unsupported widths and cross-word accesses reject atomically",invalid);

    bool aliases_ok=true;
    for(u32 a:aliases)for(unsigned width:{1u,2u})for(unsigned lane=0;lane<4;lane+=width) {
        const u32 pattern=0x80ff7f01;seed(c,pattern);restart(c,{imm(width==1 ? 0x20 : 0x21,1,1,int(lane)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[1].UD[1]=~u64(0);
        aliases_ok &= c.run(4)==Stop::Break && c.GPR.r[1].UD[0]==sign((pattern>>(8*lane))&low_mask(width),8*width) && c.GPR.r[1].UD[1]==~u64(0);
        seed(c,~u32(0));restart(c,{imm(width==1 ? 0x28 : 0x29,1,1,int(lane)),13});c.GPR.r[1].UD[0]=a;
        aliases_ok &= c.run(4)==Stop::Break && c.GPR.r[1].UD[0]==a && c.intc_status()==~((a&low_mask(width))<<(8*lane));
    }
    check("Repeated base/destination and base/store-source registers preserve address evaluation",aliases_ok);

    bool irq=true;
    for(u32 a:aliases)for(unsigned width:{1u,2u})for(unsigned lane=0;lane<4;lane+=width) {
        const u32 source=width==1 ? (lane==1 ? 2 : 4) : 0x204;
        seed(c,0x204);restart(c,{imm(width==1 ? 0x28 : 0x29,1,2,int(16+lane)),imm(9,0,2,42),13},0x10401);
        c.exception_mode=ExceptionMode::Vector;c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=source;c.GPR.r[3].UD[0]=~u64(0);
        c.write(0x80000200,4,imm(0x2b,1,3,0));c.write(0x80000204,4,0x42000018);
        const u32 expected_mask=(source<<(8*lane))&0xffff;const bool accepted=(expected_mask&0x204)!=0;
        irq &= c.run(16)==Stop::Break && c.GPR.r[2].UD[0]==42 && c.intc_mask()==expected_mask && c.exception_count==(accepted ? 1u : 0u)
            && c.instructions==(accepted ? 5u : 3u) && c.intc_status()==(accepted ? 0u : 0x204u);
        if(accepted)irq &= c.exception.epc==base+4 && c.exception.cause==0x400 && c.exception.dispatched;
    }
    check("SB/SH activate CPU delivery at the next boundary; high MASK lanes do not",irq);

    bool delay=true;
    for(u32 a:aliases)for(unsigned op:{0x28u,0x29u})for(bool likely:{false,true}) {
        seed(c,4);
        if(likely)restart(c,{imm(0x15,0,0,1),imm(op,1,2,16),imm(9,0,2,42),13},0x10401);
        else restart(c,{imm(4,0,0,2),imm(op,1,2,16),0xffffffffu,imm(9,0,2,42),13},0x10401);
        c.exception_mode=ExceptionMode::Vector;c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=4;c.GPR.r[3].UD[0]=~u64(0);
        c.write(0x80000200,4,imm(0x2b,1,3,0));c.write(0x80000204,4,0x42000018);
        delay &= c.run(16)==Stop::Break && c.GPR.r[2].UD[0]==42 && c.exception_count==(likely ? 0u : 1u) && c.instructions==(likely ? 3u : 6u);
        if(!likely)delay &= c.exception.epc==base+12 && c.exception.cause==0x400 && !c.delay_slot;
        else delay &= !c.intc_mask() && c.intc_status()==4;
    }
    check("Subword activation in a completed delay slot and likely-annulled stores",delay);
    seed(c,0);c.clear_rom();return stats;
}
} // namespace vitasx2

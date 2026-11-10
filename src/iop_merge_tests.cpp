// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
void program(IopCpu& c,std::initializer_list<u32> words) {
    std::memset(c.r,0,sizeof(c.r));c.hi=c.lo=c.code=c.fault_pc=c.fault_address=0;
    c.cp0={};c.exception={};c.exception_count=c.instructions=0;c.exception_mode=ExceptionMode::Stop;
    c.pc=base;c.next_pc=base+4;c.delay_slot=c.fault_delay=false;c.stop=Stop::Running;
    u32 at=base;for(u32 word:words){c.write(at,4,word);at+=4;}
}
u32 read(const IopCpu& c,u32 at){u32 v=0;c.read(at,4,v);return v;}
// Byte routing oracle, independent of the interpreter's shift/mask expressions.
u32 reference(unsigned op,unsigned offset,u32 memory,u32 old) {
    u8 m[4],r[4];for(unsigned n=0;n<4;++n){m[n]=u8(memory>>(8*n));r[n]=u8(old>>(8*n));}
    if(op==0x22)for(unsigned n=0;n<=offset;++n)r[3-offset+n]=m[n];
    if(op==0x26)for(unsigned n=offset;n<4;++n)r[n-offset]=m[n];
    if(op==0x2a)for(unsigned n=0;n<=offset;++n)m[n]=r[3-offset+n];
    if(op==0x2e)for(unsigned n=offset;n<4;++n)m[n]=r[n-offset];
    const auto* out=op<0x28 ? r : m;u32 value=0;
    for(unsigned n=0;n<4;++n)value|=u32(out[n])<<(8*n);
    return value;
}
bool single(IopCpu& c,unsigned op,u32 address,u32 memory,u32 old,unsigned rt=2,int displacement=0) {
    program(c,{imm(op,1,rt,displacement),brk});c.r[1]=address-u32(displacement);if(rt)c.r[rt]=old;
    c.write(address&~u32(3),4,memory);const bool store=op>=0x28;
    return c.run(4)==Stop::Break && c.instructions==2 && !c.exception_count && !c.r[0]
        && (store ? read(c,address&~u32(3))==reference(op,address&3,memory,rt ? old : 0)
            : c.r[rt]==(rt ? reference(op,address&3,memory,old) : 0) && read(c,address&~u32(3))==memory);
}
std::vector<u64> state(const IopCpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,u64(c.stop),c.delay_slot,c.fault_delay,
        c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.exception_count,c.hi,c.lo,c.intc_status(),c.intc_mask(),c.intc_control()};
    for(u32 x:c.r)v.push_back(x);
    for(u32 at:{0x300u,0x304u,0x404u,0x408u})v.push_back(read(c,at));
    return v;
}
}
void prepare_iop_merge_smoke(IopCpu& c) {
    c.reset();
    program(c,{imm(9,0,8,0x301),imm(15,0,9,0x89ab),imm(13,9,9,0xcdef),imm(0x2a,8,9,3),imm(0x2e,8,9,0),
        imm(15,0,2,0x5555),imm(13,2,2,0x5555),imm(0x22,8,2,3),imm(0x26,8,2,0),imm(9,0,10,0x405),
        imm(0x2e,10,2,0),imm(0x2a,10,2,3),imm(15,0,3,0xaaaa),imm(13,3,3,0xaaaa),imm(0x26,10,3,0),
        imm(0x22,10,3,3),(2u<<21)|(3u<<16)|(4u<<11)|0x26,brk});
    c.write(0x300,4,0xa5a5a5a5);c.write(0x304,4,0x5a5a5a5a);c.write(0x404,4,0x11223344);c.write(0x408,4,0x55667788);
}
bool verify_iop_merge_smoke(const IopCpu& c) {
    return c.stop==Stop::Break && c.instructions==18 && c.fault_pc==base+68 && c.pc==base+72 && c.next_pc==base+76
        && c.code==brk && !c.fault_address && !c.fault_delay && !c.delay_slot && !c.r[0]
        && c.r[2]==0x89abcdef && c.r[3]==0x89abcdef && !c.r[4] && c.r[8]==0x301 && c.r[9]==0x89abcdef && c.r[10]==0x405
        && !c.hi && !c.lo && !c.exception_count && !c.exception.valid && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.cp0.bad_vaddr
        && !c.intc_status() && !c.intc_mask() && !c.intc_control()
        && read(c,0x300)==0xabcdefa5 && read(c,0x304)==0x5a5a5a89 && read(c,0x404)==0xabcdef44 && read(c,0x408)==0x55667789;
}
TestStats iop_merge_tests(IopCpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats result;auto check=[&](const char* name,bool ok){++result.total;result.passed+=ok;char s[190];
        std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS" : "FAIL",first_index+result.total,name);emit(context,s);};
    c.reset();c.clear_rom();
    const u32 patterns[]={0,0xffffffff,0x80000000,1,0x89abcdef,0x76543210,0x55aa00ff};
    const char* names[]={"LWL routes bytes at all four offsets and preserves untouched GPR lanes",
        "LWR routes bytes at all four offsets and preserves untouched GPR lanes",
        "SWL routes bytes at all four offsets and preserves neighboring RAM bytes",
        "SWR routes bytes at all four offsets and preserves neighboring RAM bytes"};
    unsigned group=0;
    for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        bool ok=true;for(unsigned off=0;off<4;++off)for(u32 m:patterns)for(u32 r:patterns)ok &= single(c,op,0x300+off,m,r);
        check(names[group++],ok);
    }
    bool corpus=true;
    for(unsigned lane=0;lane<4;++lane)for(unsigned byte=0;byte<256;++byte)for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})
        corpus &= single(c,op,0x300+off,(u32(byte)<<(8*lane))^0x807f01ffu,~(u32(byte)<<(8*lane)));
    check("Merge byte oracle covers every 8-bit value in every memory/register lane",corpus);

    bool aliases=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned bank=0;bank<4;++bank)
        for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})
            aliases &= single(c,op,(bank*IopCpu::ram_size+0x300+off)|alias,0x89abcdef,0x76543210);
    check("All four RAM mirrors and physical/KSEG aliases share merge bytes",aliases);

    bool offsets=true;for(int disp:{-32768,-4,-1,0,1,32767})for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})
        offsets &= single(c,op,0x300+off,0x89abcdef,0x76543210,2,disp);
    check("Signed immediates and wrapping effective-address addition retain byte selection",offsets);

    bool same=true;for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        const u32 address=0x300+off;program(c,{imm(op,1,1,0),brk});c.r[1]=address;c.write(0x300,4,0x89abcdef);
        same &= c.run(4)==Stop::Break && (op<0x28 ? c.r[1]==reference(op,off,0x89abcdef,address)
            : c.r[1]==address && read(c,0x300)==reference(op,off,0x89abcdef,address));
    }
    check("Repeated base/destination/source captures the pre-write address and register",same);

    bool zero=true;for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})zero &= single(c,op,0x300+off,0x89abcdef,0,0);
    check("Merge loads to r0 still read valid backing; merge stores from r0 write zeros",zero);

    bool invalid=true;for(u32 address:{0x800001u,0x1f801078u,0x1d000040u,0xd0000301u,0xfffffffeu})
        for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})for(unsigned rt:{0u,2u}) {
            program(c,{imm(op,1,rt,0),brk});c.r[1]=address;if(rt)c.r[rt]=0x12345678;c.cp0.bad_vaddr=0x87654321;
            invalid &= c.run(4)==Stop::AddressError && c.fault_address==address && c.fault_pc==base && c.instructions==1
                && !c.exception_count && c.cp0.bad_vaddr==0x87654321 && c.r[rt]==(rt ? 0x12345678u : 0);
        }
    check("Invalid backing, including r0, stops at the effective address without fake AdEL/AdES",invalid);

    bool pairs=true;for(unsigned off=0;off<4;++off)for(bool reverse:{false,true}) {
        const u32 left=imm(0x22,1,2,3),right=imm(0x26,1,2,0);
        program(c,{reverse ? right:left,reverse ? left:right,brk});c.r[1]=0x300+off;c.r[2]=0x55555555;
        for(unsigned n=0;n<8;++n)c.write(0x300+n,1,0x80+n);
        pairs &= c.run(8)==Stop::Break && c.r[2]==(0x83828180u+off*0x01010101u) && c.instructions==3;
    }
    check("LWL/LWR pairs reconstruct unaligned words in either instruction order",pairs);

    pairs=true;for(unsigned off=0;off<4;++off)for(bool reverse:{false,true}) {
        const u32 left=imm(0x2a,1,2,3),right=imm(0x2e,1,2,0);
        program(c,{reverse ? right:left,reverse ? left:right,brk});c.r[1]=0x300+off;c.r[2]=0x89abcdef;
        for(unsigned n=0;n<8;++n)c.write(0x300+n,1,0xa5);
        pairs &= c.run(8)==Stop::Break;
        for(unsigned n=0;n<8;++n){u32 v=0;c.read(0x300+n,1,v);pairs &= v==(n>=off && n<off+4 ? (c.r[2]>>(8*(n-off)))&255 : 0xa5);}
    }
    check("SWL/SWR pairs write exactly four unaligned bytes in either order",pairs);

    program(c,{imm(0x26,1,2,0),imm(0x22,1,2,3),brk});c.r[1]=0x7fffff;c.r[2]=0x11223344;c.write(0x7ffffc,4,0x89abcdef);
    bool edge=c.run(8)==Stop::AddressError && c.instructions==2 && c.r[2]==0x11223389 && c.fault_address==0x800002 && !c.exception_count;
    program(c,{imm(0x2e,1,2,0),imm(0x2a,1,2,3),brk});c.r[1]=0x7fffff;c.r[2]=0x11223344;c.write(0x7ffffc,4,0x89abcdef);
    check("A pair is two transactions: completed first half survives a second-half window fault",edge && c.run(8)==Stop::AddressError
        && read(c,0x7ffffc)==0x44abcdef && c.fault_address==0x800002 && c.instructions==2 && !c.exception_count);

    program(c,{imm(0x26,1,2,0),imm(0x22,1,2,3),brk});c.r[1]=IopCpu::ram_size-1;c.write(IopCpu::ram_size-4,4,0x89abcdef);c.write(0,4,0x76543210);
    check("Separate pair accesses may cross a RAM mirror edge",c.run(8)==Stop::Break && c.r[2]==0x54321089);

    std::vector<u8> rom(IopCpu::rom_size,0);rom[rom.size()-4]=0xef;rom[rom.size()-3]=0xcd;rom[rom.size()-2]=0xab;rom[rom.size()-1]=0x89;
    bool rom_ok=c.load_rom(rom.data(),rom.size());
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        const u32 address=(0x1ffffffcu+off)|alias;program(c,{imm(op,1,2,0),brk});c.r[1]=address;c.r[2]=0x76543210;
        rom_ok &= c.run(4)==(op<0x28 ? Stop::Break:Stop::AddressError) && !c.exception_count && read(c,0xbffffffc)==0x89abcdef
            && c.r[2]==(op<0x28 ? reference(op,off,0x89abcdef,0x76543210):0x76543210);
    }
    check("ROM merge loads work at the final word through all aliases; stores preserve ROM",rom_ok);

    program(c,{imm(0x26,1,2,0),imm(0x22,1,2,3),brk});c.r[1]=0xbfffffff;c.r[2]=0x11223344;
    bool absent=c.run(8)==Stop::AddressError && c.r[2]==0x11223389 && c.fault_address==0xc0000002 && !c.exception_count;
    c.clear_rom();for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        program(c,{imm(op,1,2,0),brk});c.r[1]=0xbfc00301;c.r[2]=0x12345678;
        absent &= c.run(4)==Stop::AddressError && c.r[2]==0x12345678 && !c.exception_count;
    }
    check("ROM-edge pair faults preserve prior merge; absent ROM never reads zero",absent);

    c.reset();c.request_intc(1);c.write(IopCpu::intc_mask_address,4,2);c.write(IopCpu::intc_control_address,4,1);bool intc=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(u32 port:{IopCpu::intc_stat_address,IopCpu::intc_mask_address,IopCpu::intc_control_address})
        for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})for(unsigned rt:{0u,2u}) {
            program(c,{imm(op,1,rt,0),brk});c.r[1]=(port+off)|alias;if(rt)c.r[rt]=0xdeadbeef;
            intc &= c.run(4)==Stop::AddressError && c.intc_status()==2 && c.intc_mask()==2 && c.intc_control()==1 && !c.exception_count;
        }
    check("Every INTC merge rejects before consuming CTRL, acknowledging STAT or changing MASK",intc);

    c.reset();auto bridge=std::make_shared<SifRegisters>();const auto old=c.sif();c.attach_sif(bridge);bridge->write_ee(SifRegisters::ee_base,4,0x1234);
    bridge->write_ee(SifRegisters::ee_base+0x20,4,0xffffffff);bridge->write_iop(SifRegisters::iop_base+0x30,4,0xffffffff);bool sif=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned reg=0;reg<5;++reg)for(unsigned off=0;off<4;++off)for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        program(c,{imm(op,1,2,0),brk});c.r[1]=(SifRegisters::iop_base+16*reg+off)|alias;c.r[2]=0;
        sif &= c.run(4)==Stop::AddressError && bridge->mscom()==0x1234 && !bridge->smcom() && bridge->msflg()==0xffffffff
            && bridge->smflg()==0xffffffff && !bridge->control() && !bridge->iop_request_pending() && !c.intc_status();
    }
    c.attach_sif(old);check("SIF mailbox/flags/CTRL merges reject without register or IRQ effects",sif);

    c.reset();bool slots=true;for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        program(c,{imm(4,0,0,2),imm(op,1,2,0),brk,brk});c.r[1]=0x301;c.r[2]=0x76543210;c.write(0x300,4,0x89abcdef);
        slots &= c.run(1)==Stop::Budget && c.delay_slot && c.run(1)==Stop::Budget && !c.delay_slot && c.pc==base+12
            && (op<0x28 ? c.r[2]==reference(op,1,0x89abcdef,0x76543210):read(c,0x300)==reference(op,1,0x89abcdef,0x76543210))
            && c.run(1)==Stop::Break && !c.exception_count;
    }
    check("Successful unaligned merges commit in budget-split branch delay slots",slots);

    bool fault_slot=true;for(unsigned op:{0x22u,0x26u,0x2au,0x2eu}) {
        program(c,{imm(4,0,0,2),imm(op,1,2,0),brk,brk});c.r[1]=0xd0000301;c.r[2]=0xdeadbeef;c.cp0.bad_vaddr=0x1234;
        fault_slot &= c.run(8)==Stop::AddressError && c.fault_pc==base+4 && c.fault_address==0xd0000301 && c.fault_delay
            && c.r[2]==0xdeadbeef && !c.exception_count && !c.cp0.cause && !c.cp0.epc && c.cp0.bad_vaddr==0x1234;
    }
    check("Unmapped merge in a delay slot preserves diagnostic BD and untouched CP0",fault_slot);

    program(c,{imm(0x26,1,2,0),imm(9,2,3,1),brk});c.r[1]=0x301;c.write(0x300,4,0x89abcdef);
    check("Merge results are immediately visible in the selected interpreter load profile",c.run(8)==Stop::Break && c.r[2]==0x0089abcd && c.r[3]==0x0089abce);

    prepare_iop_merge_smoke(c);c.run(100);check("Original unaligned copy smoke preserves guards and finishes in 18 instructions",verify_iop_merge_smoke(c));

    const auto finished=state(c);bool budgets=true;prepare_iop_merge_smoke(c);auto initial=state(c);initial[3]=base;initial[6]=u64(Stop::Budget);c.run(0);
    budgets &= !c.instructions && c.pc==base && read(c,0x300)==0xa5a5a5a5;budgets &= state(c)==initial;
    c.stop=Stop::Cancelled;const auto stopped=state(c);budgets &= !c.step() && c.run(100)==Stop::Cancelled && state(c)==stopped;
    for(u64 chunk=1;chunk<=24;++chunk){prepare_iop_merge_smoke(c);for(unsigned n=0;n<32 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(chunk);
        budgets &= state(c)==finished && verify_iop_merge_smoke(c);}
    prepare_iop_merge_smoke(c);for(unsigned n=0;n<18;++n)c.step();
    check("Merge smoke agrees with public step, stopped/zero work and budgets 1..24",budgets && state(c)==finished);

    bool negative=verify_iop_merge_smoke(c);--c.instructions;negative &= !verify_iop_merge_smoke(c);++c.instructions;
    c.r[3]^=1;negative &= !verify_iop_merge_smoke(c);c.r[3]^=1;c.fault_pc^=4;negative &= !verify_iop_merge_smoke(c);c.fault_pc^=4;
    c.write(0x300,1,0);negative &= !verify_iop_merge_smoke(c);c.write(0x300,1,0xa5);
    c.write(0x405,1,0);negative &= !verify_iop_merge_smoke(c);c.write(0x405,1,0xef);
    check("Merge verifier rejects wrong counts, results, PCs, guard bytes and copied bytes",negative && verify_iop_merge_smoke(c));
    return result;
}
} // namespace vitasx2

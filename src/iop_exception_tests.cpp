// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include <cstdio>
#include <initializer_list>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,vector=0x80000080u,brk=13,rfe=0x42000010u;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 reg(unsigned fn,unsigned rs,unsigned rt,unsigned rd,unsigned sa=0){return (rs<<21)|(rt<<16)|(rd<<11)|(sa<<6)|fn;}
u32 cop(bool write,unsigned rt,unsigned rd){return 0x40000000u|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
void begin(IopCpu& c,std::initializer_list<u32> words) {
    c.reset();u32 at=base;for(u32 word:words){c.write(at,4,word);at+=4;}
}
void handler(IopCpu& c) {
    const u32 words[]={cop(false,4,13),cop(false,26,14),imm(9,26,26,4),reg(8,26,0,0),rfe};
    for(unsigned n=0;n<5;++n)c.write(vector+4*n,4,words[n]);
}
u32 read(const IopCpu& c,u32 at){u32 v=0;c.read(at,4,v);return v;}
u32 pushed(u32 status){return (status&0xffffffc0u)|((status%16)*4);}
u32 popped(u32 status){return (status&0xfffffff0u)|((status/4)%16);}
std::vector<u64> state(const IopCpu& c) {
    std::vector<u64> v={c.hi,c.lo,c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,
        c.delay_slot,c.fault_delay,u64(c.stop),c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,
        c.exception.valid,c.exception.cause,c.exception.epc,c.exception.bad_vaddr,c.exception.vector,
        c.exception.dispatched,c.exception_count,u64(c.exception_mode)};
    for(u32 r:c.r)v.push_back(r);
    for(u32 at:{0x80u,0x100u,0x300u,base,base+4})v.push_back(read(c,at));
    return v;
}
bool event(const IopCpu& c,u32 cause,u32 epc,u32 bad=0) {
    return c.exception.valid && c.exception.cause==cause && c.exception.epc==epc
        && c.exception.bad_vaddr==bad && c.cp0.cause==cause && c.cp0.epc==epc && c.cp0.bad_vaddr==bad;
}
}

void prepare_iop_system_smoke(IopCpu& c) {
    begin(c,{imm(9,0,2,0x1234),12,imm(9,2,2,1),brk});handler(c);
    c.cp0.status=1;c.exception_mode=ExceptionMode::Vector;
}
bool verify_iop_system_smoke(const IopCpu& c) {
    return c.stop==Stop::Break && c.instructions==9 && c.code==brk && c.fault_pc==base+12
        && c.pc==base+16 && c.next_pc==base+20 && !c.delay_slot && !c.fault_delay && !c.fault_address
        && c.r[2]==0x1235 && c.r[4]==0x20 && c.r[26]==base+8 && !c.r[0] && !c.hi && !c.lo
        && c.cp0.status==1 && event(c,0x20,base+4) && c.exception_count==1
        && c.exception.vector==vector && c.exception.dispatched && c.exception_mode==ExceptionMode::Vector;
}

TestStats iop_exception_tests(IopCpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok){
        ++stats.total;if(ok)++stats.passed;char s[190];
        std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,s);
    };

    c.cp0={1,2,3,4};c.exception={true,1,2,3,4,true};c.exception_count=10;c.exception_mode=ExceptionMode::Vector;
    begin(c,{cop(false,2,15),brk});
    check("CP0 lab reset clears exception state; PRId reads 0x1f",c.run(4)==Stop::Break && c.r[2]==0x1f
        && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.cp0.bad_vaddr && !c.exception.valid
        && !c.exception_count && c.exception_mode==ExceptionMode::Stop);

    bool transfers=true;
    for(unsigned rd:{8u,12u,13u,14u,15u})for(unsigned rt:{0u,2u,31u}) {
        begin(c,{cop(false,rt,rd),brk});c.cp0={0x87654321,0x80000320,0x81234560,0xa1234567};c.hi=1;c.lo=2;
        const u32 expected=rd==8 ? c.cp0.bad_vaddr : rd==12 ? c.cp0.status : rd==13 ? c.cp0.cause : rd==14 ? c.cp0.epc : 0x1f;
        transfers &= c.run(4)==Stop::Break && c.r[rt]==(rt ? expected : 0) && !c.r[0] && c.hi==1 && c.lo==2 && !c.exception_count;
    }
    check("MFC0 selected registers preserve raw 32-bit values and r0",transfers);

    bool writes=true;
    for(unsigned rd:{12u,14u})for(unsigned rt:{0u,1u,31u})for(u32 value:{0u,0x80000000u,0xffffffffu,0x12345678u}) {
        begin(c,{cop(true,rt,rd),cop(false,rt,rd),brk});c.r[rt]=rt ? value : 0;
        writes &= c.run(4)==Stop::Break && c.r[rt]==(rt ? value : 0) && (rd==12 ? c.cp0.status : c.cp0.epc)==(rt ? value : 0)
            && !c.exception_count;
    }
    check("MTC0 Status/EPC accept zero sources, high bits and repeated transfers",writes);

    const u32 bad_cop[]={cop(false,2,0),cop(false,0,11),cop(true,2,8),cop(true,2,13),cop(true,2,15),
        cop(false,2,12)|1,cop(true,2,12)|0x400,0x40426000u,0x40c26000u,rfe|0x40,rfe|0x10000,0x42000018u};
    bool malformed=true;
    for(auto mode:{ExceptionMode::Stop,ExceptionMode::Vector})for(u32 word:bad_cop) {
        begin(c,{word,brk});c.cp0={0x12345678,0x80000320,0x100,0x200};c.r[2]=0xdeadbeef;c.exception_mode=mode;
        malformed &= c.run(4)==Stop::Unsupported && c.instructions==1 && c.r[2]==0xdeadbeef
            && c.cp0.status==0x12345678 && c.cp0.cause==0x80000320 && c.cp0.epc==0x100 && c.cp0.bad_vaddr==0x200 && !c.exception_count;
    }
    check("Unsupported CP0 selectors and noncanonical encodings stop before writes",malformed);

    bool stack=true;
    for(u32 low=0;low<64;++low)for(u32 high:{0u,0x00400000u,0xa5a5a580u,0xffffffc0u}) {
        begin(c,{rfe,brk});const u32 status=high|low;c.cp0.status=status;
        stack &= c.run(1)==Stop::Budget && c.cp0.status==popped(status) && c.pc==base+4
            && c.next_pc==base+8 && !c.delay_slot && !c.exception_count;
    }
    check("RFE all 64 KU/IE stacks preserves high Status bits and does not jump",stack);

    prepare_iop_system_smoke(c);c.run(6);
    bool slot=c.stop==Stop::Budget && c.pc==vector+16 && c.delay_slot && c.cp0.status==4;
    slot &= c.run(1)==Stop::Budget && c.pc==base+8 && !c.delay_slot && c.cp0.status==1;
    check("JR EPC with RFE in its delay slot resumes across one-instruction budgets",slot && c.run(4)==Stop::Break && verify_iop_system_smoke(c));

    begin(c,{12,brk});c.cp0.status=0xa5a5003b;c.cp0.cause=0x8000037c;
    check("SYSCALL diagnostic entry records Cause/EPC and pushes KU/IE",c.run(4)==Stop::Exception && c.instructions==1
        && event(c,0x320,base) && c.cp0.status==pushed(0xa5a5003b) && !c.exception.dispatched
        && c.exception.vector==vector && c.exception_count==1 && !c.delay_slot);

    begin(c,{(0xabcdeu<<6)|12,brk});
    check("SYSCALL accepts its software code field without altering the exception code",c.run(4)==Stop::Exception && event(c,0x20,base));

    prepare_iop_system_smoke(c);
    check("SYSCALL to RAM handler then JR/RFE returns the expected result",c.run(100)==Stop::Break && verify_iop_system_smoke(c));

    bool delays=true;
    for(unsigned op:{4u,5u}) {
        begin(c,{imm(op,0,0,3),12,imm(9,0,2,42),brk,imm(9,0,2,99),brk});handler(c);c.exception_mode=ExceptionMode::Vector;
        c.step();c.step();
        delays &= c.stop==Stop::Running && c.pc==vector && !c.delay_slot && event(c,0x80000020,base)
            && c.fault_pc==base+4 && c.fault_delay && c.exception_count==1;
        // This handler deliberately skips both branch and faulting slot.
        c.write(vector+8,4,imm(9,26,26,8));
        delays &= c.run(16)==Stop::Break && c.r[2]==42 && c.fault_pc==base+12 && c.exception_count==1;
    }
    check("Taken and untaken delay-slot SYSCALL records branch EPC and discards its target",delays);

    begin(c,{imm(4,0,0,2),12,brk,brk});c.write(vector,4,12);c.cp0.status=0x3f;c.exception_mode=ExceptionMode::Vector;
    c.run(2);const u32 after_first=c.cp0.status;c.run(1);
    check("Nested R3000A exceptions overwrite EPC, clear stale BD and push Status again",c.exception_count==2
        && event(c,0x20,vector) && c.cp0.status==pushed(after_first) && c.pc==vector && !c.delay_slot);

    begin(c,{12,brk});c.cp0.status=IopCpu::status_bev;c.exception_mode=ExceptionMode::Vector;c.run(1);
    bool bev=c.pc==0xbfc00180 && c.exception.vector==0xbfc00180 && event(c,0x20,base) && c.exception_count==1;
    check("BEV selects BFC00180; missing ROM stops on fetch without another exception",bev
        && c.run(4)==Stop::AddressError && c.fault_pc==0xbfc00180 && c.instructions==1 && c.exception_count==1 && event(c,0x20,base));

    bool valid=true;
    const u32 cases[][3]={{0x20,0x7ffffffe,1},{0x20,0x80000000,0},{0x20,0xffffffff,1},
        {0x22,0x80000001,1},{0x22,0x7fffffff,0},{0x22,0x80000000,0xffffffff}};
    for(const auto& v:cases)for(unsigned dst:{0u,1u,2u,3u}) {
        begin(c,{reg(v[0],1,2,dst),brk});c.r[1]=v[1];c.r[2]=v[2];
        const u32 expected=v[0]==0x20 ? v[1]+v[2] : v[1]-v[2];
        valid &= c.run(4)==Stop::Break && c.r[dst]==(dst ? expected : 0) && !c.exception_count;
    }
    for(int value:{-32768,-1,0,1,32767}) {
        begin(c,{imm(8,1,1,value),brk});c.r[1]=0x10000;
        valid &= c.run(4)==Stop::Break && c.r[1]==0x10000u+u32(value) && !c.exception_count;
    }
    check("ADD/ADDI/SUB exact valid boundaries, source aliases and r0",valid);

    bool overflow=true;
    for(unsigned fn:{0x20u,0x22u})for(bool negative:{false,true})for(unsigned dst:{0u,1u,2u,3u}) {
        begin(c,{reg(fn,1,2,dst),brk});c.r[1]=negative ? 0x80000000 : 0x7fffffff;
        c.r[2]=(fn==0x20)==negative ? 0xffffffff : 1;c.r[3]=0x13579bdf;
        const u32 before=c.r[dst];overflow &= c.run(4)==Stop::Exception && c.r[dst]==before && event(c,0x30,base);
    }
    for(int value:{-1,1})for(unsigned rt:{0u,1u,2u}) {
        begin(c,{imm(8,1,rt,value),brk});c.r[1]=value<0 ? 0x80000000 : 0x7fffffff;c.r[2]=0x13579bdf;
        const u32 before=c.r[rt];overflow &= c.run(4)==Stop::Exception && c.r[rt]==before && event(c,0x30,base);
    }
    check("Overflow traps before destination writes, including zero and aliased registers",overflow);

    begin(c,{imm(4,0,0,3),reg(0x20,1,2,3),brk,brk,imm(9,0,3,99)});c.r[1]=0x7fffffff;c.r[2]=1;c.r[3]=0x1234;
    c.write(vector,4,brk);c.exception_mode=ExceptionMode::Vector;
    check("Overflow in a branch slot dispatches with BD and leaves destination unchanged",c.run(4)==Stop::Break
        && c.r[3]==0x1234 && c.instructions==3 && event(c,0x80000030,base) && c.exception_count==1);

    bool alignment=true;
    for(unsigned op:{0x21u,0x25u,0x23u,0x29u,0x2bu})for(unsigned rt:{0u,2u}) {
        begin(c,{imm(op,1,rt,1),brk});c.r[1]=0x100;c.r[2]=0xdeadbeef;c.write(0x100,4,0x12345678);
        const u32 cause=(op==0x29 || op==0x2b) ? 0x14 : 0x10;
        alignment &= c.run(4)==Stop::AddressError && event(c,cause,base,0x101)
            && c.r[2]==0xdeadbeef && read(c,0x100)==0x12345678 && c.instructions==1;
    }
    check("Misaligned LH/LHU/LW/SH/SW records AdEL/AdES without register or memory effects",alignment);

    begin(c,{reg(8,1,0,0),0,brk});c.r[1]=base+1;c.run(2);
    check("Unaligned JR target faults on fetch without counting another instruction",c.run(1)==Stop::AddressError
        && c.instructions==2 && event(c,0x10,base+1,base+1) && !c.code && !c.fault_delay);

    begin(c,{imm(5,0,0,2),imm(0x23,1,0,1),brk,brk});c.r[1]=0x100;c.write(vector,4,brk);c.exception_mode=ExceptionMode::Vector;
    check("Misaligned load to r0 in an untaken branch slot keeps BadVAddr/EPC/BD",c.run(4)==Stop::Break
        && event(c,0x80000010,base,0x101) && !c.r[0] && c.exception_count==1);

    bool unknown=true;
    for(u32 address:{0x1f801000u,0xbfc00000u,0x800000u})for(unsigned op:{0x23u,0x2bu}) {
        begin(c,{imm(op,1,0,0),brk});c.r[1]=address;c.cp0={1,2,3,4};c.exception_mode=ExceptionMode::Vector;
        unknown &= c.run(4)==Stop::AddressError && !c.exception_count && !c.exception.valid
            && c.cp0.status==1 && c.cp0.cause==2 && c.cp0.epc==3 && c.cp0.bad_vaddr==4;
    }
    check("Unmapped MMIO/ROM remains diagnostic without fabricated CP0 exceptions",unknown);

    prepare_iop_system_smoke(c);c.run(0);
    bool bounded=c.pc==base && !c.instructions && !c.exception_count;c.stop=Stop::Cancelled;
    const auto stopped=state(c);bounded &= !c.step() && c.run(100)==Stop::Cancelled && state(c)==stopped;
    check("Zero budgets and stopped CPUs never enter an exception handler",bounded);

    prepare_iop_system_smoke(c);c.run(100);const auto reference=state(c);bool chunks=true;
    for(u64 budget=1;budget<=12;++budget) {
        prepare_iop_system_smoke(c);
        for(unsigned n=0;n<16 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        chunks &= state(c)==reference && verify_iop_system_smoke(c);
    }
    check("System smoke matches uninterrupted execution for every budget 1..12",chunks);

    begin(c,{12,brk});c.write(vector,4,cop(true,1,14));c.write(vector+4,4,rfe);
    c.r[1]=0x12345678;c.exception_mode=ExceptionMode::Vector;c.run(3);
    check("Handler CP0 writes and RFE preserve the immutable last-event snapshot",c.cp0.epc==0x12345678
        && c.exception.epc==base && c.exception.cause==0x20 && c.exception_count==1 && c.exception.dispatched);

    prepare_iop_system_smoke(c);c.run(100);bool negative=verify_iop_system_smoke(c);
    --c.instructions;negative &= !verify_iop_system_smoke(c);++c.instructions;
    ++c.fault_pc;negative &= !verify_iop_system_smoke(c);--c.fault_pc;
    c.cp0.status^=1;negative &= !verify_iop_system_smoke(c);c.cp0.status^=1;
    ++c.exception_count;negative &= !verify_iop_system_smoke(c);--c.exception_count;
    c.r[2]^=1;negative &= !verify_iop_system_smoke(c);c.r[2]^=1;
    c.exception.dispatched=false;negative &= !verify_iop_system_smoke(c);c.exception.dispatched=true;
    check("System verifier rejects wrong count, PC, Status, result and exception metadata",negative && verify_iop_system_smoke(c));

    bool aliases=true;
    for(u32 view:{0u,0x200000u,0x80000000u,0xa0000000u}) {
        prepare_iop_system_smoke(c);c.pc=view+base;c.next_pc=c.pc+4;c.run(100);
        aliases &= c.stop==Stop::Break && c.exception.epc==view+base+4 && c.cp0.epc==view+base+4
            && c.fault_pc==view+base+12 && c.exception.vector==vector && c.r[2]==0x1235 && c.instructions==9;
    }
    check("RAM mirrors retain virtual EPC and resume through the common exception vector",aliases);
    return stats;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 reg(unsigned fn,unsigned rs,unsigned rt,unsigned rd,unsigned sa=0){return (rs<<21)|(rt<<16)|(rd<<11)|(sa<<6)|fn;}
void begin(IopCpu& c,std::initializer_list<u32> words) {
    std::memset(c.r,0,sizeof(c.r));c.hi=c.lo=c.code=c.fault_pc=c.fault_address=0;
    c.pc=base;c.next_pc=base+4;c.instructions=0;c.delay_slot=c.fault_delay=false;c.stop=Stop::Running;
    c.cp0={};c.exception={};c.exception_count=0;c.exception_mode=ExceptionMode::Stop;
    u32 at=base;for(u32 word:words){c.write(at,4,word);at+=4;}
}
u32 read(const IopCpu& c,u32 at,unsigned bytes=4){u32 v=0;c.read(at,bytes,v);return v;}
u32 shift_reference(u32 v,unsigned n,bool left,bool arithmetic) {
    u32 result=0;n%=32;
    for(int bit=0;bit<32;++bit) {
        int src=left ? bit-int(n) : bit+int(n);
        if(src>=32 && arithmetic)src=31;
        if(src>=0 && src<32 && ((v>>src)&1))result|=u32(1)<<bit;
    }
    return result;
}
std::vector<u64> ee_state(const Cpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,c.exception_count,u64(c.stop),
        c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.cp0_config(),c.intc_status(),c.intc_mask(),
        c.fcr31,c.fpu_acc,c.sa,c.has_rom(),c.delay_slot,c.exception.valid,c.exception.cause,c.exception.epc,c.exception.dispatched};
    for(unsigned n=0;n<32;++n){v.push_back(c.GPR.r[n].UD[0]);v.push_back(c.GPR.r[n].UD[1]);v.push_back(c.fpr[n]);}
    for(const Gpr* g:{&c.HI,&c.LO}){v.push_back(g->UD[0]);v.push_back(g->UD[1]);}
    for(u32 at:{0u,0x100u,0x300u,Cpu::ram_size-4,Cpu::scratch_base}){u64 x=0;c.read(at,4,x);v.push_back(x);}
    return v;
}
}
void prepare_iop_smoke(IopCpu& c) {
    c.reset(base);
    const u32 words[]={imm(9,0,8,100),imm(9,0,2,0),reg(0x21,2,8,2),imm(9,8,8,-1),imm(5,8,0,-3),0,
        imm(9,0,9,0x300),imm(0x2b,9,2,0),imm(0x24,9,4,0),imm(0x25,9,5,0),imm(0x23,9,6,0),imm(9,4,4,1),brk};
    for(unsigned n=0;n<13;++n)c.write(base+4*n,4,words[n]);
}
bool verify_iop_smoke(const IopCpu& c) {
    u32 value=0;
    return c.stop==Stop::Break && c.instructions==409 && c.fault_pc==base+48 && c.pc==base+52 && c.next_pc==base+56
        && !c.delay_slot && c.code==brk && !c.fault_address && !c.fault_delay
        && c.r[2]==5050 && c.r[4]==0xbb && c.r[5]==5050 && c.r[6]==5050 && !c.r[8] && c.r[9]==0x300 && !c.r[0]
        && !c.hi && !c.lo && c.read(0x300,4,value) && value==5050;
}
void report_iop(const IopCpu& c,Emit emit,void* context) {
    if(c.intc_status() || c.intc_mask() || c.intc_control()) {
        char s[180];std::snprintf(s,sizeof(s),"IOP INTC STAT=%08x MASK=%08x CTRL=%08x pending=%u (instruction-boundary IRQ)",
            c.intc_status(),c.intc_mask(),c.intc_control(),unsigned(c.intc_pending()));emit(context,s);
    }
    char s[180];std::snprintf(s,sizeof(s),"IOP %s PC=%08x OP=%08x ADDR=%08x BD=%u",stop_name(c.stop),c.fault_pc,c.code,c.fault_address,unsigned(c.fault_delay));emit(context,s);
    if(c.exception.valid) {
        std::snprintf(s,sizeof(s),"IOP CP0 Status=%08x Cause=%08x EPC=%08x BadVAddr=%08x events=%llu",
            c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,static_cast<unsigned long long>(c.exception_count));emit(context,s);
        std::snprintf(s,sizeof(s),"IOP last event: Cause=%08x EPC=%08x vector=%08x dispatched=%u",
            c.exception.cause,c.exception.epc,c.exception.vector,unsigned(c.exception.dispatched));emit(context,s);
    }
    std::snprintf(s,sizeof(s),"IOP Instructions=%llu v0=%08x a0=%08x HI=%08x LO=%08x",static_cast<unsigned long long>(c.instructions),c.r[2],c.r[4],c.hi,c.lo);emit(context,s);
}
bool iop_self_tests(const Cpu& ee,Emit emit,void* context) {
    const auto ee_before=ee_state(ee);IopCpu c;
    if(!c.ready()){emit(context,"IOP SELFTEST 0/168 FAIL: 2 MiB RAM allocation");return false;}
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){
        ++total;if(ok)++passed;char s[180];std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS" : "FAIL",total,name);emit(context,s);
    };
    c.r[2]=123;c.hi=1;c.lo=2;c.write(0x100,4,~u32(0));c.reset();
    check("Independent 32-bit CPU and zeroed 2 MiB lab reset",!c.r[2] && !c.hi && !c.lo && !read(c,0x100) && c.pc==base && c.next_pc==base+4 && !c.instructions && c.stop==Stop::Running);

    const u32 views[]={0,0x200000,0x400000,0x600000,0x80000000,0x80200000,0x80400000,0x80600000,0xa0000000,0xa0200000,0xa0400000,0xa0600000};
    c.write(0x100,4,0x12345678);bool map=true;
    for(u32 v:views)map &= c.mapped(v+0x100,4) && read(c,v+0x100)==0x12345678 && !c.mapped(v+IopCpu::ram_size-1,2);
    for(u32 v:{0x800000u,0x80800000u,0xa0800000u,0x20000100u,0xc0000100u,0xe0000100u})map &= !c.mapped(v,1);
    map &= !c.mapped(0,std::numeric_limits<std::size_t>::max());check("8 MiB windows mirror four 2 MiB banks; fake aliases and spans reject",map);

    c.write(0x100,4,0x80ff7f01);u32 value=0x11223344;
    bool host=read(c,0x100,1)==1 && read(c,0x101,2)==0xff7f && read(c,0x100)==0x80ff7f01;
    for(unsigned width:{0u,3u,8u})host &= !c.read(0x100,width,value) && value==0x11223344 && !c.write(0x100,width,~u32(0));
    check("Host memory is little-endian and rejects invalid widths transactionally",host && read(c,0x100)==0x80ff7f01);

    begin(c,{imm(9,1,2,-1),imm(15,0,3,0x8000),imm(11,2,4,-1),imm(10,3,5,-1),imm(12,3,6,0xffff),imm(13,6,6,0x8000),imm(14,6,7,0xffff),brk});c.r[1]=0;
    check("ADDIU wrap, LUI, sign-extended comparisons and unsigned logical immediates",c.run(16)==Stop::Break && c.r[2]==0xffffffff && c.r[3]==0x80000000 && !c.r[4] && c.r[5]==1 && c.r[6]==0x8000 && c.r[7]==0x7fff);

    bool alu=true;const u32 a=0x80000001,b=0x7fffffff;
    const unsigned fns[]={0x21,0x23,0x24,0x25,0x26,0x27,0x2a,0x2b};
    const u32 expected[]={0,2,1,0xffffffff,0xfffffffe,0,1,0};
    for(unsigned n=0;n<8;++n)for(unsigned dst:{0u,1u,3u}) {
        begin(c,{reg(fns[n],1,2,dst),brk});c.r[1]=a;c.r[2]=b;c.r[0]=0xdeadbeef;
        alu &= c.run(4)==Stop::Break && c.r[dst]==(dst ? expected[n] : 0) && !c.r[0];
    }
    check("Eight register ALU forms, repeated destinations and immutable r0",alu);

    bool shifts=true;
    for(unsigned fn:{0u,2u,3u,4u,6u,7u})for(unsigned n=0;n<256;++n) {
        const bool variable=fn>=4;begin(c,{reg(fn,variable ? 1 : 0,2,3,variable ? 0 : n&31),brk});c.r[1]=n;c.r[2]=0x87654321;
        shifts &= c.run(4)==Stop::Break && c.r[3]==shift_reference(0x87654321,n,fn==0 || fn==4,fn==3 || fn==7);
    }
    check("Six shifts, every count 0..255 and explicit arithmetic sign fill",shifts);

    begin(c,{reg(0x18,1,2,0),brk});c.r[1]=u32(-2);c.r[2]=3;bool multiply=c.run(4)==Stop::Break && c.lo==0xfffffffa && c.hi==0xffffffff;
    begin(c,{reg(0x19,1,2,0),brk});c.r[1]=c.r[2]=0xffffffff;multiply &= c.run(4)==Stop::Break && c.lo==1 && c.hi==0xfffffffe;
    begin(c,{reg(0x18,1,2,0),brk});c.r[1]=c.r[2]=0x80000000;multiply &= c.run(4)==Stop::Break && !c.lo && c.hi==0x40000000;
    check("MULT/MULTU retain full 64-bit products in separate 32-bit HI/LO",multiply);

    struct Div {u32 a,b,lo,hi;bool uns;};
    const Div divs[]={{u32(-7),3,u32(-2),u32(-1),false},{u32(-7),u32(-3),2,u32(-1),false},{7,u32(-3),u32(-2),1,false},
        {0x80000000,0xffffffff,0x80000000,0,false},{0,0,0xffffffff,0,false},{0x80000000,0,1,0x80000000,false},{7,0,0xffffffff,7,false},
        {0xffffffff,2,0x7fffffff,1,true},{0x80000000,0xffffffff,0,0x80000000,true},{0x12345678,0,0xffffffff,0x12345678,true}};
    bool divide=true;for(const auto& d:divs){begin(c,{reg(d.uns ? 0x1b : 0x1a,1,2,0),brk});c.r[1]=d.a;c.r[2]=d.b;divide &= c.run(4)==Stop::Break && c.lo==d.lo && c.hi==d.hi;}
    check("DIV/DIVU negative remainders, zero divisors and INT_MIN/-1",divide);

    begin(c,{reg(0x11,1,0,0),reg(0x13,2,0,0),reg(0x10,0,0,3),reg(0x12,0,0,4),reg(0x10,0,0,0),brk});c.r[1]=0x89abcdef;c.r[2]=0x76543210;
    check("HI/LO move forms and zero destination",c.run(8)==Stop::Break && c.r[3]==0x89abcdef && c.r[4]==0x76543210 && !c.r[0]);

    bool loads=true;c.write(0x100,4,0x80ff7f01);
    for(unsigned op:{0x20u,0x24u,0x21u,0x25u,0x23u}) {
        const unsigned off=op==0x20 ? 3 : op==0x24 || op==0x21 ? 2 : 0;
        const u32 expected=op==0x20 ? 0xffffff80 : op==0x24 ? 0xff : op==0x21 ? 0xffff80ff : op==0x25 ? 0x7f01 : 0x80ff7f01;
        begin(c,{imm(op,1,2,off),imm(9,2,3,1),brk});c.r[1]=0x100;
        loads &= c.run(4)==Stop::Break && c.r[2]==expected && c.r[3]==expected+1;
    }
    check("Five loads use selected immediate visibility and correct 32-bit signs",loads);

    c.write(0x100,4,0xaabbccdd);c.write(0x108,4,0xfeedbeef);
    begin(c,{imm(0x28,1,2,1),imm(0x29,1,2,2),imm(0x2b,1,2,4),brk});c.r[1]=0x100;c.r[2]=0x1234c3a5;
    check("SB/SH/SW modify only selected bytes and preserve guards",c.run(8)==Stop::Break && read(c,0x100)==0xc3a5a5dd && read(c,0x104)==0x1234c3a5 && read(c,0x108)==0xfeedbeef);

    bool branches=true;for(unsigned op:{4u,5u})for(bool equal:{false,true}) {
        begin(c,{imm(op,1,2,2),imm(9,3,3,1),imm(9,3,3,100),brk});c.r[1]=1;c.r[2]=equal ? 1 : 0;const bool taken=(op==4)==equal;
        branches &= c.run(1)==Stop::Budget && c.delay_slot && c.run(8)==Stop::Break && c.r[3]==(taken ? 1u : 101u) && c.instructions==(taken ? 3u : 4u);
    }
    check("BEQ/BNE taken and untaken paths both execute their delay slot",branches);

    bool signs=true;for(unsigned form=0;form<6;++form)for(u32 v:{0u,1u,0xffffffffu,0x80000000u,0x7fffffffu}) {
        const unsigned selector=form<2 ? 0 : form==2 ? 0 : form==3 ? 1 : form==4 ? 16 : 17;
        const unsigned op=form<2 ? form+6 : 1;const bool negative=(v&0x80000000u)!=0;
        const bool taken=form==0 ? negative || !v : form==1 ? !negative && v : (selector&1) ? !negative : negative;
        begin(c,{imm(op,1,selector,2),imm(9,4,4,1),imm(9,5,5,1),brk});c.r[1]=v;c.r[31]=0xdeadbeef;
        signs &= c.run(8)==Stop::Break && c.r[4]==1 && c.r[5]==(taken ? 0u : 1u) && c.r[31]==(form>=4 ? base+8 : 0xdeadbeef);
    }
    check("Signed branches and REGIMM links, including untaken link forms",signs);

    bool jumps=true;for(unsigned form=0;form<5;++form) {
        const u32 target=base+16,word=form<2 ? ((form ? 3u : 2u)<<26)|(target>>2) : reg(form==2 ? 8 : 9,1,0,form==2 ? 0 : form==3 ? 31 : 1);
        begin(c,{word,imm(9,2,2,1),0xffffffffu,0xffffffffu,brk});c.r[1]=target;
        jumps &= c.run(8)==Stop::Break && c.fault_pc==target && c.r[2]==1 && c.instructions==3;
        if(form==1 || form==3)jumps &= c.r[31]==base+8;
        if(form==4)jumps &= c.r[1]==base+8;
    }
    check("J/JAL/JR/JALR link addresses and pre-write target when rd=rs",jumps);

    bool alignment=true;for(unsigned op:{0x21u,0x25u,0x23u,0x29u,0x2bu})for(unsigned rt:{0u,2u}) {
        c.write(0x100,4,0x12345678);begin(c,{imm(op,1,rt,1),brk});c.r[1]=0x100;c.r[2]=0xdeadbeef;
        alignment &= c.run(4)==Stop::AddressError && c.fault_pc==base && c.fault_address==0x101 && c.instructions==1 && !c.fault_delay && read(c,0x100)==0x12345678 && c.r[2]==0xdeadbeef;
    }
    begin(c,{brk});c.pc=base+1;c.next_pc=base+5;alignment &= c.run(1)==Stop::AddressError && !c.instructions && c.fault_address==base+1 && !c.code;
    check("Data/fetch alignment stops before effects, including zero destinations",alignment);

    bool unmapped=true;for(u32 address:{0x1f801000u,0xbfc00000u,0x800000u,0xd0000000u})for(unsigned op:{0x23u,0x2bu}) {
        begin(c,{imm(op,1,0,0),brk});c.r[1]=address;unmapped &= c.run(4)==Stop::AddressError && c.fault_address==address && c.instructions==1;
        u32 x=0x12345678;unmapped &= !c.read(address,4,x) && x==0x12345678 && !c.write(address,4,0);
    }
    check("Unimplemented MMIO/ROM and out-of-window accesses never read zero or alias RAM",unmapped);

    const u32 invalid[]={reg(0,1,2,3),reg(4,1,2,3,1),reg(8,1,2,0),reg(8,1,0,1),reg(9,1,0,2,1),reg(0x18,1,2,3),
        reg(0x10,1,0,3),reg(0x13,1,2,0),imm(15,1,2,1),imm(7,1,2,1),imm(1,1,2,1),0x40025800,reg(0x20,1,2,3,1),imm(0x18,1,2,1),imm(0x37,1,2,0),imm(0x14,1,2,1),0xffffffff};
    bool malformed=true;for(u32 word:invalid) {
        begin(c,{word,brk});c.r[1]=0x11111111;c.r[2]=0x22222222;c.r[3]=0x33333333;c.hi=1;c.lo=2;
        malformed &= c.run(4)==Stop::Unsupported && c.instructions==1 && c.fault_pc==base && c.r[1]==0x11111111 && c.r[2]==0x22222222 && c.r[3]==0x33333333 && c.hi==1 && c.lo==2;
    }
    check("Malformed/reserved and unsupported coprocessor forms reject before writes",malformed);

    begin(c,{imm(4,0,0,2),(3u<<26)|((base+16)>>2),0,brk,brk});c.r[31]=0x12345678;
    check("Branch in delay slot stops without a nested link or target",c.run(8)==Stop::Unsupported && c.instructions==1 && c.fault_pc==base+4 && c.fault_delay && c.r[31]==0x12345678);

    begin(c,{imm(4,0,0,-1),imm(9,2,2,1)});
    bool budgets=c.run(0)==Stop::Budget && !c.instructions && c.pc==base && c.run(1)==Stop::Budget && c.delay_slot
        && c.run(1)==Stop::Budget && !c.delay_slot && c.pc==base && c.r[2]==1 && c.run(2)==Stop::Budget && c.r[2]==2;
    c.stop=Stop::Cancelled;budgets &= c.run(100)==Stop::Cancelled && c.instructions==4 && !c.step();
    check("Zero/single-step budgets span delay slots and stopped CPUs stay stopped",budgets);

    bool fetch=true;for(u32 view:views){begin(c,{imm(9,0,2,42),brk});c.pc=view+base;c.next_pc=c.pc+4;fetch &= c.run(4)==Stop::Break && c.r[2]==42 && c.fault_pc==view+base+4;}
    begin(c,{brk});c.write(IopCpu::ram_size-4,4,0);c.write(0,4,brk);c.pc=IopCpu::ram_size-4;c.next_pc=c.pc+4;
    fetch &= c.run(2)==Stop::Break && c.instructions==2 && c.fault_pc==IopCpu::ram_size;
    check("Instruction fetch works through every RAM mirror and across a bank wrap",fetch);

    check("IOP RAM/register operations leave the existing EE state untouched",ee_state(ee)==ee_before);
    prepare_iop_smoke(c);check("Original IOP smoke: 409 instructions, sum=5050 and RAM loads/stores",c.run(10000)==Stop::Break && verify_iop_smoke(c));
    bool negative=true;--c.instructions;negative &= !verify_iop_smoke(c);++c.instructions;
    c.fault_pc+=4;negative &= !verify_iop_smoke(c);c.fault_pc-=4;c.stop=Stop::Budget;negative &= !verify_iop_smoke(c);c.stop=Stop::Break;
    c.next_pc+=4;negative &= !verify_iop_smoke(c);c.next_pc-=4;c.delay_slot=true;negative &= !verify_iop_smoke(c);c.delay_slot=false;
    c.r[4]^=1;negative &= !verify_iop_smoke(c);c.r[4]^=1;c.write(0x300,4,5051);negative &= !verify_iop_smoke(c);c.write(0x300,4,5050);
    check("IOP smoke verifier rejects wrong count, PC, stop, register and memory",negative && verify_iop_smoke(c));
    prepare_iop_smoke(c);for(unsigned n=0;n<600 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(1);
    check("IOP smoke stays identical across 409 one-instruction budgets",verify_iop_smoke(c));
    const auto extra=iop_exception_tests(c,emit,context,total);
    passed+=extra.passed;total+=extra.total;
    const auto rom=iop_rom_tests(c,emit,context,total);
    passed+=rom.passed;total+=rom.total;
    const auto interrupts=iop_interrupt_tests(c,emit,context,total);
    passed+=interrupts.passed;total+=interrupts.total;
    const auto merges=iop_merge_tests(c,emit,context,total);
    passed+=merges.passed;total+=merges.total;
    const auto local=iop_local_tests(c,emit,context,total);
    passed+=local.passed;total+=local.total;
    const auto elf=iop_elf_tests(c,emit,context,total);
    passed+=elf.passed;total+=elf.total;
    char summary[100];std::snprintf(summary,sizeof(summary),"IOP SELFTEST %u/%u %s",passed,total,passed==total ? "PASS" : "FAIL");emit(context,summary);
    return passed==total;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,stat=Cpu::intc_stat_address,mask=Cpu::intc_mask_address;
constexpr u32 aliases[]={stat,0x9000f000,0xb000f000};
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
void clear(Cpu& c){c.write(stat,4,~u32(0));c.write(mask,4,c.intc_mask());}
void seed(Cpu& c){clear(c);c.request_intc(2);c.request_intc(31);c.write(mask,4,4);}
void restart(Cpu& c,std::initializer_list<u32> code) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;
    c.instructions=c.exception_count=0;c.exception={};c.cp0={};c.exception_mode=ExceptionMode::Stop;
    c.fcr31=c.fpu_acc=c.sa=0;
    std::memset(&c.GPR,0,sizeof(c.GPR));std::memset(c.fpr,0,sizeof(c.fpr));
    unsigned at=base;for(u32 word:code){c.write(at,4,word);at+=4;}
}
bool unchanged(const Cpu& c){return c.intc_status()==0x80000004 && c.intc_mask()==4 && c.intc_pending();}
void put32(std::vector<u8>& b,unsigned at,u32 v){for(unsigned i=0;i<4;++i)b[at+i]=u8(v>>(8*i));}
std::vector<u8> elf() {
    std::vector<u8> b(0x104,0);const u8 ident[]={0x7f,'E','L','F',1,1,1};
    std::memcpy(b.data(),ident,sizeof(ident));b[16]=2;b[18]=8;put32(b,20,1);put32(b,24,base);put32(b,28,52);
    b[40]=52;b[42]=32;b[44]=1;put32(b,52,1);put32(b,56,0x100);put32(b,60,base);
    put32(b,68,4);put32(b,72,4);put32(b,76,5);put32(b,80,4);put32(b,0x100,13);return b;
}
}

TestStats intc_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok){
        ++stats.total;if(ok)++stats.passed;char line[180];
        std::snprintf(line,sizeof(line),"%s %03u INTC %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.clear_rom();c.reset(base);
    bool mapping=true;
    for(u32 a:aliases)for(unsigned off:{0u,16u}) {
        mapping &= c.mapped(a+off,4) && c.writable_mapped(a+off,4) && !c.main_ram_mapped(a+off,4);
        for(std::size_t width:{std::size_t(0),std::size_t(3),std::size_t(8),std::size_t(16),std::numeric_limits<std::size_t>::max()})
            mapping &= !c.mapped(a+off,width) && !c.writable_mapped(a+off,width);
        for(unsigned delta:{1u,2u,3u,4u,8u,12u})mapping &= !c.mapped(a+off+delta,4);
        seed(c);u64 value=0;mapping &= c.read(a+off,4,value) && value==(off ? 4u : 0x80000004u);
        mapping &= c.write(a+off,4,4) && c.intc_status()==(off ? 0x80000004u : 0x80000000u) && c.intc_mask()==(off ? 0u : 4u);
    }
    for(u32 a:{0x5000f000u,0x7000f000u,0xd000f000u,0xf000f000u})mapping &= !c.mapped(a,4);
    for(u32 a:{0x2000f000u,0x3000f000u}){
        seed(c);u64 value=0;
        mapping &= c.main_ram_mapped(a,4)&&c.write(a,4,0xdeadbeef)&&c.read(0xf000,4,value)&&value==0xdeadbeef&&unchanged(c);
    }
    check("Exact word mapping, shared aliases, holes and bounds",mapping);

    clear(c);bool toggles=true;
    for(u32 v=0;v<65536 && toggles;++v) {
        toggles &= c.write(mask,4,0xdeadbeefffff0000ULL|v) && c.intc_mask()==v;
        toggles &= c.write(mask,4,v) && !c.intc_mask();
    }
    check("MASK all 65536 patterns toggle low 16 bits only",toggles);

    clear(c);bool w1c=true;
    for(u32 v=0;v<65536 && w1c;++v) {
        for(unsigned bit=0;bit<16;++bit)c.request_intc(bit);
        w1c &= c.write(stat,4,v) && c.intc_status()==(0xffffu & ~v);
        w1c &= c.write(stat,4,~u32(0)) && !c.intc_status();
    }
    check("STAT all 65536 low patterns are write-one-to-clear",w1c);

    clear(c);bool latch=c.request_intc(0) && c.request_intc(31) && c.request_intc(31) && c.intc_status()==0x80000001;
    latch &= !c.request_intc(32) && !c.request_intc(std::numeric_limits<unsigned>::max()) && c.intc_status()==0x80000001;
    latch &= c.write(stat,4,0x80000000) && c.intc_status()==1 && c.write(stat,4,0) && c.intc_status()==1;
    check("Synthetic raw latch bits 0/31, coalescing and invalid index",latch);

    clear(c);c.request_intc(2);bool pending=!c.intc_pending();c.write(mask,4,4);
    pending &= c.intc_pending() && c.intc_status()==4;c.write(mask,4,4);pending &= !c.intc_pending() && c.intc_status()==4;
    c.write(mask,4,4);c.write(stat,4,4);pending &= !c.intc_pending() && c.intc_mask()==4;
    c.request_intc(2);restart(c,{imm(9,0,2,42),13});c.cp0.status=0x10400;
    pending &= c.run(4)==Stop::Break && c.instructions==2 && c.GPR.r[2].UD[0]==42 && c.intc_pending()
        && c.cp0.status==0x10400 && !c.cp0.cause && !c.exception.valid && !c.exception_count;
    check("Raw pending follows STAT/MASK; disabled IE blocks delivery",pending);

    seed(c);c.reset(base);bool reset=!c.intc_status() && !c.intc_mask() && !c.intc_pending();
    reset &= install_test_rom(c);seed(c);reset &= c.reset_boot() && !c.intc_status() && !c.intc_mask() && !c.intc_pending()
        && c.has_rom() && c.cp0_config()==0x440;c.clear_rom();
    check("Lab and boot reset clear both registers and pending",reset);

    seed(c);bool host=true;
    for(u32 a:aliases)for(unsigned off:{0u,16u})for(unsigned width:{0u,3u,5u,6u,7u,8u,9u}) {
        u64 value=0x0123456789abcdefULL;
        host &= !c.read(a+off,width,value) && value==0x0123456789abcdefULL && !c.write(a+off,width,~u64(0)) && unchanged(c);
    }
    check("Host rejects unsupported widths without output or device writes",host);

    const u8 bytes[]={1,2,3,4};c.write(0x100,4,0x12345678);bool bulk=true;
    for(u32 a:aliases)for(unsigned off:{0u,16u})for(unsigned count:{0u,4u,16u})
        bulk &= !c.copy_to_ram(a+off,bytes,count) && !c.zero_ram(a+off,count) && unchanged(c);
    u64 guard=0;bulk &= c.read(0x100,4,guard) && guard==0x12345678;
    check("Bulk RAM copy/zero reject MMIO even for zero length",bulk);

    bool loads=true;
    for(u32 a:aliases)for(unsigned off:{0u,16u})for(unsigned op:{0x23u,0x27u,0x31u})for(unsigned rt:{0u,2u}) {
        seed(c);restart(c,{imm(op,1,rt,int(off)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[1]=0x1122334455667788ULL;
        const u32 raw=off ? 4 : 0x80000004;const u64 expected=op==0x23 && !off ? 0xffffffff80000004ULL : raw;
        loads &= c.run(4)==Stop::Break && c.instructions==2 && unchanged(c) && !c.exception_count;
        if(op==0x31)loads &= c.fpr[rt]==raw;
        else loads &= c.GPR.r[rt].UD[0]==(rt ? expected : 0);
        loads &= c.GPR.r[2].UD[1]==0x1122334455667788ULL && !c.GPR.r[0].UD[0] && !c.GPR.r[0].UD[1];
    }
    check("LW/LWU/LWC1 aliases, signs, r0 and nonclearing reads",loads);

    bool stores=true;
    for(u32 a:aliases)for(unsigned off:{0u,16u})for(unsigned op:{0x2bu,0x39u})for(unsigned rt:{0u,2u}) {
        seed(c);restart(c,{imm(op,1,rt,int(off)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=0xdeadbeef00000004ULL;c.fpr[2]=4;
        stores &= c.run(4)==Stop::Break && c.instructions==2 && !c.exception_count && !c.exception.valid
            && c.intc_status()==(!off && rt ? 0x80000000u : 0x80000004u) && c.intc_mask()==(off && rt ? 0u : 4u);
    }
    check("SW/SWC1 aliases execute W1C/XOR using low word",stores);

    bool widths=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned op:{0x37u,0x3fu,0x1eu,0x1fu})
        for(unsigned rt:{0u,2u})for(unsigned off=0;off<((op==0x1e || op==0x1f) ? 16u : 1u);++off) {
            seed(c);restart(c,{imm(op,1,rt,int(regoff+off)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=0x123456789abcdef0ULL;c.GPR.r[2].UD[1]=~u64(0);
            widths &= c.run(4)==Stop::AddressError && c.instructions==1 && c.fault_pc==base && c.fault_address==a+regoff+off
                && unchanged(c) && !c.exception.valid && !c.exception_count && c.GPR.r[2].UD[0]==0x123456789abcdef0ULL && c.GPR.r[2].UD[1]==~u64(0);
        }
    check("Double/quad accesses reject without partial effects",widths);

    bool merges=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned op:{0x22u,0x26u,0x1au,0x1bu,0x2au,0x2eu,0x2cu,0x2du})for(unsigned off=0;off<8;++off) {
        seed(c);restart(c,{imm(op,1,2,int(regoff+off)),13});c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=0x123456789abcdef0ULL;
        merges &= c.run(4)==Stop::AddressError && c.instructions==1 && c.fault_address==a+regoff+off && unchanged(c)
            && !c.exception.valid && !c.exception_count && c.GPR.r[2].UD[0]==0x123456789abcdef0ULL;
    }
    check("All eight merge opcodes reject MMIO at every offset",merges);

    bool alignment=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u})for(unsigned op:{0x23u,0x2bu})for(unsigned rt:{0u,2u})for(unsigned off=1;off<4;++off)for(bool delay:{false,true}) {
        seed(c);const u32 insn=imm(op,1,rt,int(regoff+off));
        if(delay)restart(c,{imm(4,0,0,2),insn,0,13});else restart(c,{insn,13});
        c.GPR.r[1].UD[0]=a;c.GPR.r[2].UD[0]=~u64(0);
        const u32 cause=(op==0x23 ? 0x10u : 0x14u)|(delay ? 0x80000000u : 0);
        alignment &= c.run(4)==Stop::AddressError && c.instructions==(delay ? 2u : 1u) && c.exception.valid && c.exception_count==1
            && c.cp0.cause==cause && c.cp0.epc==base && c.cp0.bad_vaddr==a+regoff+off && unchanged(c);
    }
    check("Misaligned LW/SW preserve AdEL/AdES, EPC and delay BD",alignment);

    seed(c);restart(c,{imm(4,0,0,2),imm(0x2b,1,2,16),0xffffffffu,imm(0x23,1,3,16),13});
    c.GPR.r[1].UD[0]=stat;c.GPR.r[2].UD[0]=0x204;
    check("Delay-slot MASK store precedes target read across budgets",c.run(1)==Stop::Budget && c.delay_slot && unchanged(c)
        && c.run(1)==Stop::Budget && c.pc==base+12 && c.intc_mask()==0x200 && !c.intc_pending()
        && c.run(1)==Stop::Budget && c.GPR.r[3].UD[0]==0x200 && c.run(1)==Stop::Break && c.instructions==4 && !c.exception_count);

    bool annul=true;
    for(unsigned off:{0u,16u})for(unsigned op:{0x2bu,0x23u}) {
        seed(c);restart(c,{imm(0x15,0,0,1),imm(op,1,op==0x2b ? 2 : 0,int(off)),13});c.GPR.r[1].UD[0]=stat;c.GPR.r[2].UD[0]=4;
        annul &= c.run(4)==Stop::Break && c.instructions==2 && unchanged(c) && !c.exception_count;
    }
    check("Untaken likely branches annul device stores and r0 reads",annul);

    bool executable=true;
    for(u32 a:aliases)for(unsigned regoff:{0u,16u}) {
        seed(c);restart(c,{13});c.pc=a+regoff;c.next_pc=c.pc+4;
        executable &= c.run(1)==Stop::AddressError && !c.instructions && c.fault_pc==a+regoff && unchanged(c) && !c.exception_count;
        for(bool segment:{false,true}) {
            auto bytes=elf();if(segment)put32(bytes,60,a+regoff);else put32(bytes,24,a+regoff);
            restart(c,{imm(9,0,2,42),13});c.cp0.epc=0x12345678;c.GPR.r[7].UD[0]=0xabcdef;
            std::string error;u64 word=0;
            executable &= !load_elf(c,bytes,error) && !error.empty() && unchanged(c) && c.pc==base && !c.instructions
                && c.cp0.epc==0x12345678 && c.GPR.r[7].UD[0]==0xabcdef && c.read(base,4,word) && word==imm(9,0,2,42);
        }
    }
    check("Instruction fetch and ELF entry/segments cannot execute or load MMIO",executable);
    clear(c);c.clear_rom();return stats;
}
} // namespace vitasx2

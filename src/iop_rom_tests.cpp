// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,boot=IopCpu::boot_entry,brk=13,rfe=0x42000010;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 reg(unsigned fn,unsigned rs,unsigned rt,unsigned rd){return (rs<<21)|(rt<<16)|(rd<<11)|fn;}
u32 mfc(unsigned rt,unsigned rd){return 0x40000000u|(rt<<16)|(rd<<11);}
const u32 ram_program[]={imm(9,0,2,0x2468),12,imm(9,2,2,1),brk};
void word(std::vector<u8>& bytes,u32 at,u32 value){for(unsigned i=0;i<4;++i)bytes[at+i]=u8(value>>(8*i));}
std::vector<u8> image() {
    std::vector<u8> bytes(IopCpu::rom_size,0);
    const u32 code[]={imm(15,0,8,0xbfc0),imm(13,8,8,0x100),imm(15,0,9,1),imm(9,0,10,4),
        imm(0x23,8,11,0),imm(0x2b,9,11,0),imm(9,8,8,4),imm(9,9,9,4),imm(9,10,10,-1),
        imm(5,10,0,-6),0,imm(15,0,9,1),reg(8,9,0,0),0};
    const u32 handler[]={mfc(4,13),mfc(26,14),imm(9,26,26,4),reg(8,26,0,0),rfe};
    for(unsigned n=0;n<14;++n)word(bytes,n*4,code[n]);
    for(unsigned n=0;n<4;++n)word(bytes,0x100+n*4,ram_program[n]);
    for(unsigned n=0;n<5;++n)word(bytes,0x180+n*4,handler[n]);
    word(bytes,0x300,0x80ff7f01);word(bytes,IopCpu::rom_size-4,0x89abcdef);
    return bytes;
}
u32 read(const IopCpu& c,u32 at,unsigned width=4){u32 value=0;c.read(at,width,value);return value;}
void program(IopCpu& c,std::initializer_list<u32> words) {
    c.reset();u32 at=base;for(u32 instruction:words){c.write(at,4,instruction);at+=4;}
}
std::vector<u64> state(const IopCpu& c) {
    std::vector<u64> s={c.pc,c.next_pc,c.hi,c.lo,c.instructions,u64(c.stop),c.code,c.delay_slot,
        c.fault_pc,c.fault_address,c.fault_delay,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,
        c.exception_count,u64(c.exception_mode),c.exception.valid,c.exception.cause,c.exception.epc,
        c.exception.bad_vaddr,c.exception.vector,c.exception.dispatched};
    for(u32 value:c.r)s.push_back(value);
    for(u32 at:{0u,0x300u,base,base+4,base+8,base+12,IopCpu::ram_size-4})s.push_back(read(c,at));
    return s;
}
void seed(IopCpu& c) {
    c.reset();c.r[7]=0x12345678;c.hi=1;c.lo=2;c.pc=base+8;c.next_pc=base+12;
    c.instructions=77;c.stop=Stop::Budget;c.delay_slot=true;c.cp0={1,2,3,4};
    c.exception={true,5,6,7,8,true};c.exception_count=9;c.exception_mode=ExceptionMode::Vector;
    c.write(0x300,4,0xaabbccdd);
}
}
bool prepare_iop_boot_smoke(IopCpu& c) {
    const auto bytes=image();return c.load_rom(bytes.data(),bytes.size()) && c.reset_boot();
}
bool verify_iop_boot_smoke(const IopCpu& c) {
    if(!c.has_rom() || c.stop!=Stop::Break || c.instructions!=44 || c.code!=brk || c.fault_pc!=base+12
        || c.pc!=base+16 || c.next_pc!=base+20 || c.delay_slot || c.fault_delay || c.fault_address
        || c.r[0] || c.r[2]!=0x2469 || c.r[4]!=0x20 || c.r[8]!=boot+0x110 || c.r[9]!=base
        || c.r[10] || c.r[11]!=brk || c.r[26]!=base+8 || c.hi || c.lo
        || c.cp0.status!=IopCpu::status_bev || c.cp0.cause!=0x20 || c.cp0.epc!=base+4 || c.cp0.bad_vaddr
        || c.exception_count!=1 || !c.exception.valid || !c.exception.dispatched || c.exception.cause!=0x20
        || c.exception.epc!=base+4 || c.exception.bad_vaddr || c.exception.vector!=boot+0x180
        || c.exception_mode!=ExceptionMode::Vector || read(c,0x300)!=0)return false;
    for(unsigned n=0;n<4;++n)if(read(c,base+4*n)!=ram_program[n])return false;
    return true;
}
TestStats iop_rom_tests(IopCpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok){
        ++stats.total;stats.passed+=ok;char s[190];
        std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,s);
    };
    auto bytes=image();c.clear_rom();seed(c);const auto seeded=state(c);
    const bool installed=c.load_rom(bytes.data(),bytes.size());
    check("ROM exact-size install preserves CPU, exception and RAM state",installed && c.has_rom() && state(c)==seeded);
    if(!installed){emit(context,"FAIL IOP ROM allocation; remaining ROM checks skipped");return stats;}

    bool aliases=true;
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot}) {
        aliases &= read(c,view+0x300)==0x80ff7f01 && read(c,view+0x301,1)==0x7f
            && read(c,view+0x302,2)==0x80ff && read(c,view+IopCpu::rom_size-4)==0x89abcdef;
    }
    check("ROM physical/KSEG0/KSEG1 aliases share little-endian bytes",aliases);

    bool bounds=true;
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot}) {
        bounds &= c.mapped(view,IopCpu::rom_size) && c.mapped(view+IopCpu::rom_size-1,1)
            && !c.mapped(view+IopCpu::rom_size-1,2) && !c.mapped(view-1,1)
            && (view==0x9fc00000u ? c.writable_mapped(view+IopCpu::rom_size,1) : !c.mapped(view+IopCpu::rom_size,0))
            && !c.mapped(view,std::numeric_limits<std::size_t>::max());
    }
    for(u32 bad:{0x3fc00000u,0x5fc00000u,0x7fc00000u,0xdfc00000u,0xffc00000u,0x1f801000u}) {
        u32 value=0x12345678;bounds &= !c.mapped(bad,1) && !c.read(bad,4,value) && value==0x12345678;
    }
    for(unsigned width:{0u,3u,8u}){u32 value=0x12345678;bounds &= !c.read(boot,width,value) && value==0x12345678;}
    check("ROM exact boundaries, oversized spans, widths and fake aliases reject atomically",bounds);

    bool readonly=true;
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot})for(unsigned width:{1u,2u,4u})
        readonly &= !c.writable_mapped(view+0x300,width) && !c.write(view+0x300,width,0) && read(c,view+0x300)==0x80ff7f01;
    check("Host ROM writes cannot modify any alias or fall through to RAM",readonly && read(c,0x300)==0xaabbccdd);

    c.reset();
    check("Lab reset retains ROM while clearing RAM, CP0 and last-event state",c.has_rom() && read(c,boot+0x300)==0x80ff7f01
        && !read(c,0x300) && !c.cp0.status && !c.exception_count && !c.exception.valid
        && c.pc==base && c.exception_mode==ExceptionMode::Stop);

    c.clear_rom();bool unloaded=!c.has_rom();
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot})unloaded &= !c.mapped(view,1);
    check("Explicit unload removes every ROM alias",unloaded);
    c.load_rom(bytes.data(),bytes.size());seed(c);const auto before=state(c);bool reject=true;
    for(std::size_t size:{std::size_t(0),std::size_t(1),std::size_t(IopCpu::rom_size-1),std::size_t(IopCpu::rom_size+1)})
        reject &= !c.load_rom(bytes.data(),size) && state(c)==before && read(c,boot+0x300)==0x80ff7f01;
    reject &= !c.load_rom(nullptr,IopCpu::rom_size) && state(c)==before;
    check("Rejected ROM sizes and null input preserve installed bytes and CPU state",reject);

    word(bytes,0x300,0x11223344);bool copied=read(c,boot+0x300)==0x80ff7f01;
    copied &= c.load_rom(bytes.data(),bytes.size()) && state(c)==before && read(c,boot+0x300)==0x11223344;
    word(bytes,0x300,0x80ff7f01);copied &= read(c,boot+0x300)==0x11223344;
    check("ROM installation owns its bytes and valid replacement is transactional",copied);

    word(bytes,0x380,reg(8,1,0,0));word(bytes,0x384,imm(9,2,2,1));word(bytes,IopCpu::rom_size-4,brk);
    c.load_rom(bytes.data(),bytes.size());bool fetch=true;
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot}) {
        program(c,{brk});c.r[1]=base;c.pc=view+0x380;c.next_pc=c.pc+4;
        fetch &= c.run(4)==Stop::Break && c.r[2]==1 && c.instructions==3 && c.fault_pc==base;
        c.reset(view+IopCpu::rom_size-4);fetch &= c.run(1)==Stop::Break && c.instructions==1;
    }
    word(bytes,IopCpu::rom_size-4,0);c.load_rom(bytes.data(),bytes.size());
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot}) {
        c.reset(view+IopCpu::rom_size-4);c.write(0,4,brk);
        // The word after the 9fc alias is a0000000, a valid RAM view.
        fetch &= view==0x9fc00000u ? c.run(3)==Stop::Break && c.instructions==2 && c.fault_pc==0xa0000000
            : c.run(3)==Stop::AddressError && c.instructions==1 && c.fault_address==view+IopCpu::rom_size;
    }
    check("ROM fetch/JR slots, final word and next-region RAM/unmapped rules",fetch);
    bytes=image();c.load_rom(bytes.data(),bytes.size());

    bool loads=true;
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot})for(unsigned op:{0x20u,0x24u,0x21u,0x25u,0x23u})for(unsigned rt:{0u,1u,2u}) {
        const int offset=(op==0x20 || op==0x24) ? 3 : (op==0x21 || op==0x25) ? 2 : 0;
        const u32 expected=op==0x20 ? 0xffffff80u : op==0x24 ? 0x80u : op==0x21 ? 0xffff80ffu : op==0x25 ? 0x80ffu : 0x80ff7f01u;
        program(c,{imm(op,1,rt,offset),brk});c.r[1]=view+0x300;
        loads &= c.run(4)==Stop::Break && c.r[rt]==(rt ? expected : 0) && !c.exception_count;
    }
    check("ROM LB/LBU/LH/LHU/LW retain signs, r0 checks and base/destination aliases",loads);

    bool stores=true;
    for(u32 view:{0x1fc00000u,0x9fc00000u,boot})for(unsigned op:{0x28u,0x29u,0x2bu}) {
        program(c,{imm(op,1,2,0),brk});c.r[1]=view+0x300;c.r[2]=0xdeadbeef;c.exception_mode=ExceptionMode::Vector;
        stores &= c.run(4)==Stop::AddressError && c.fault_address==view+0x300 && !c.exception_count
            && !c.exception.valid && read(c,view+0x300)==0x80ff7f01 && !read(c,0x300);
    }
    check("ROM SB/SH/SW stop diagnostically without changing ROM, RAM or CP0",stores);

    bool aligned=true;
    for(unsigned op:{0x21u,0x23u,0x29u,0x2bu}) {
        program(c,{imm(4,0,0,2),imm(op,1,0,1),brk,brk});c.r[1]=boot+0x300;
        const u32 cause=0x80000000u|((op==0x29 || op==0x2b) ? 0x14 : 0x10);
        aligned &= c.run(4)==Stop::AddressError && c.cp0.cause==cause && c.cp0.epc==base
            && c.cp0.bad_vaddr==boot+0x301 && read(c,boot+0x300)==0x80ff7f01;
    }
    check("Misaligned ROM loads/stores keep real AdEL/AdES and delay-slot EPC/BD",aligned);

    bool unsupported=true;
    for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x37u,0x3fu}) {
        program(c,{imm(op,1,2,0),brk});c.r[1]=boot+0x300;c.r[2]=0x12345678;
        unsupported &= c.run(4)==Stop::Unsupported && c.r[2]==0x12345678 && read(c,boot+0x300)==0x80ff7f01 && !c.exception_count;
    }
    check("Unsupported merge and doubleword ROM operations stop without partial effects",unsupported);

    program(c,{12,brk});c.cp0.status=IopCpu::status_bev;c.exception_mode=ExceptionMode::Vector;
    check("BEV SYSCALL enters ROM handler and JR/RFE resumes RAM",c.run(16)==Stop::Break
        && c.exception_count==1 && c.exception.vector==boot+0x180 && c.cp0.epc==base && c.r[4]==0x20 && c.fault_pc==base+4);

    word(bytes,0x188,imm(9,26,26,8));c.load_rom(bytes.data(),bytes.size());
    program(c,{imm(4,0,0,3),12,imm(9,0,2,42),brk,imm(9,0,2,99)});c.cp0.status=IopCpu::status_bev;c.exception_mode=ExceptionMode::Vector;
    check("ROM delay-slot handler discards the branch target and returns after the slot",c.run(16)==Stop::Break
        && c.r[2]==42 && c.cp0.cause==0x80000020 && c.cp0.epc==base && c.exception_count==1);
    bytes=image();c.load_rom(bytes.data(),bytes.size());

    c.clear_rom();seed(c);const auto missing=state(c);
    check("Missing ROM rejects boot reset without mutating CPU or RAM",!c.reset_boot() && state(c)==missing && !c.has_rom());

    c.load_rom(bytes.data(),bytes.size());seed(c);bool reset=c.reset_boot();
    bool zero=true;for(u32 value:c.r)zero &= value==0;
    check("Boot reset selects BFC00000, BEV, vector mode and zero CPU/RAM state",reset && zero
        && c.pc==boot && c.next_pc==boot+4 && c.cp0.status==0x00400000 && !c.cp0.cause && !c.cp0.epc && !c.cp0.bad_vaddr
        && !c.instructions && !c.hi && !c.lo && !c.exception.valid && !c.exception_count && !c.delay_slot
        && c.stop==Stop::Running && !read(c,0x300) && c.exception_mode==ExceptionMode::Vector && c.has_rom());

    bool repeated=true;
    for(unsigned n=0;n<3;++n) {
        c.r[2]=0xffffffff;c.write(base,4,0xffffffff);c.write(0x300,4,0xffffffff);
        repeated &= c.reset_boot() && c.run(100)==Stop::Break && verify_iop_boot_smoke(c);
    }
    check("Repeated boot reset retains immutable ROM and reruns the ROM-to-RAM copy",repeated);

    check("Original IOP boot smoke completes copy, BEV exception and JR/RFE in 44 instructions",prepare_iop_boot_smoke(c)
        && c.run(100)==Stop::Break && verify_iop_boot_smoke(c));

    const auto finished=state(c);bool budgets=true;
    for(u64 budget=1;budget<=48;++budget) {
        c.reset_boot();
        for(unsigned n=0;n<64 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        budgets &= state(c)==finished && verify_iop_boot_smoke(c);
    }
    check("IOP boot matches uninterrupted execution for every work budget 1..48",budgets);

    c.reset_boot();bool bounded=c.run(0)==Stop::Budget && c.pc==boot && !c.instructions && !c.exception_count;
    c.stop=Stop::Cancelled;const auto stopped=state(c);bounded &= c.run(100)==Stop::Cancelled && state(c)==stopped;
    check("Zero budgets preserve boot entry and stopped boot CPUs stay stopped",bounded && c.reset_boot() && c.stop==Stop::Running);

    word(bytes,0x180,12);c.load_rom(bytes.data(),bytes.size());program(c,{12});
    c.cp0.status=IopCpu::status_bev;c.exception_mode=ExceptionMode::Vector;c.run(5);
    check("Nested ROM SYSCALL entries stay bounded and update the last-event EPC",c.stop==Stop::Budget
        && c.instructions==5 && c.exception_count==5 && c.pc==boot+0x180 && c.cp0.epc==boot+0x180 && c.cp0.cause==0x20);

    prepare_iop_boot_smoke(c);c.run(100);bool negative=verify_iop_boot_smoke(c);
    --c.instructions;negative &= !verify_iop_boot_smoke(c);++c.instructions;
    ++c.fault_pc;negative &= !verify_iop_boot_smoke(c);--c.fault_pc;
    c.cp0.status^=1;negative &= !verify_iop_boot_smoke(c);c.cp0.status^=1;
    c.write(base,4,0);negative &= !verify_iop_boot_smoke(c);c.write(base,4,ram_program[0]);
    c.exception.vector^=4;negative &= !verify_iop_boot_smoke(c);c.exception.vector^=4;
    c.clear_rom();negative &= !verify_iop_boot_smoke(c);
    check("Boot verifier rejects wrong count, PC, Status, RAM, vector and absent ROM",negative);

    prepare_iop_boot_smoke(c);program(c,{12,brk});c.write(0x80000080,4,brk);c.exception_mode=ExceptionMode::Vector;
    check("Installed ROM does not override RAM exception selection when BEV is clear",c.run(4)==Stop::Break
        && c.exception.vector==0x80000080 && c.exception_count==1 && c.fault_pc==0x80000080 && c.has_rom());
    return stats;
}
} // namespace vitasx2

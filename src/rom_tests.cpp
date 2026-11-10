// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000,rom=Cpu::rom_base,boot=0xbfc00000,bev=boot+0x380;
u32 imm(unsigned op,unsigned rs,unsigned rt,int value) {return (op<<26)|(rs<<21)|(rt<<16)|u16(value);}
u32 cp0(bool write,unsigned rt,unsigned rd) {return (0x10u<<26)|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
void put32(std::vector<u8>& bytes,unsigned at,u32 value) {for(unsigned i=0;i<4;++i)bytes[at+i]=u8(value>>(8*i));}
void words(std::vector<u8>& bytes,unsigned at,std::initializer_list<u32> values) {
    for(u32 value:values){put32(bytes,at,value);at+=4;}
}
std::vector<u8> fixture() {
    std::vector<u8> bytes(Cpu::rom_size);
    for(unsigned i=0;i<bytes.size();++i)bytes[i]=u8((i*37u)^(i>>7)^0xa5u);
    words(bytes,0,{imm(15,0,17,0x7000),imm(9,0,2,0x1357),imm(0x2b,17,2,0),
        (31u<<21)|8u,imm(9,2,2,1),13});
    words(bytes,0x380,{cp0(false,26,14),cp0(false,4,13),imm(0x2b,17,4,4),
        imm(9,26,26,4),cp0(true,26,14),0x42000018});
    put32(bytes,Cpu::rom_size-4,13);
    return bytes;
}
u64 value(const std::vector<u8>& image,unsigned at,unsigned bytes) {
    u64 v=0;for(unsigned i=0;i<bytes;++i)v|=u64(image[at+i])<<(8*i);return v;
}
u64 read(const Cpu& c,u32 at,unsigned bytes=4) {u64 v=0;c.read(at,bytes,v);return v;}
void restart(Cpu& c,std::initializer_list<u32> code) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;
    c.instructions=c.exception_count=0;c.exception={};c.cp0={};c.exception_mode=ExceptionMode::Stop;
    c.fcr31=c.fpu_acc=c.sa=0;
    std::memset(&c.GPR,0,sizeof(c.GPR));std::memset(&c.HI,0,sizeof(c.HI));std::memset(&c.LO,0,sizeof(c.LO));
    std::memset(c.fpr,0,sizeof(c.fpr));
    unsigned at=base;for(u32 word:code){c.write(at,4,word);at+=4;}
}
std::vector<u8> elf() {
    std::vector<u8> bytes(0x104,0);
    const u8 ident[]={0x7f,'E','L','F',1,1,1};std::memcpy(bytes.data(),ident,sizeof(ident));
    bytes[16]=2;bytes[18]=8;put32(bytes,20,1);put32(bytes,24,base);put32(bytes,28,52);
    bytes[40]=52;bytes[42]=32;bytes[44]=1;put32(bytes,52,1);put32(bytes,56,0x100);
    put32(bytes,60,base);put32(bytes,68,4);put32(bytes,72,4);put32(bytes,76,5);put32(bytes,80,4);
    put32(bytes,0x100,13);return bytes;
}
}

bool install_test_rom(Cpu& c) {const auto bytes=fixture();return c.load_rom(bytes.data(),bytes.size());}

TestStats rom_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total;if(ok)++stats.passed;
        char line[180];std::snprintf(line,sizeof(line),"%s %03u ROM %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.clear_rom();c.reset(base);auto image=fixture();
    const u32 aliases[]={rom,0x9fc00000,boot};
    c.write(0x100,4,0x12345678);c.GPR.r[7].UD[0]=0x76543210;c.cp0.epc=0x11223344;
    bool loaded=!c.load_rom(nullptr,Cpu::rom_size) && !c.load_rom(image.data(),0)
        && !c.load_rom(image.data(),Cpu::rom_size-1) && !c.load_rom(image.data(),Cpu::rom_size+1)
        && !c.has_rom() && c.load_rom(image.data(),image.size()) && c.has_rom();
    loaded &= read(c,0x100)==0x12345678 && c.GPR.r[7].UD[0]==0x76543210 && c.cp0.epc==0x11223344 && !c.instructions;
    check("Exact-size install preserves CPU and RAM state",loaded);
    if(!c.has_rom()) {emit(context,"ROM allocation failed; remaining ROM checks skipped");return stats;}
    bool aliases_ok=true;
    for(u32 alias:aliases)for(unsigned offset: {0u,1u,0x380u,0x1000u,Cpu::rom_size-8})for(unsigned width: {1u,2u,4u,8u}) {
        u64 actual=0;aliases_ok &= c.read(alias+offset,width,actual) && actual==value(image,offset,width)
            && c.mapped(alias+offset,width) && !c.writable_mapped(alias+offset,width) && !c.main_ram_mapped(alias+offset,width);
    }
    check("All three ROM aliases read identical bytes",aliases_ok);
    bool bounds=true;
    for(u32 alias:aliases) {
        bounds &= !c.mapped(alias-1,2) && !c.mapped(alias+Cpu::rom_size-4,8)
            && !c.mapped(alias,std::numeric_limits<std::size_t>::max());
        if(alias==0x9fc00000)bounds &= c.main_ram_mapped(alias+Cpu::rom_size,1) && c.writable_mapped(alias+Cpu::rom_size,1);
        else bounds &= !c.mapped(alias+Cpu::rom_size,1);
    }
    for(u32 fake: {0x3fc00000u,0x5fc00000u,0x7fc00000u,0xdfc00000u,0xffc00000u})bounds &= !c.mapped(fake,1);
    check("ROM boundaries reject cross-region and fake aliases",bounds);
    bool host_writes=true;
    for(u32 alias:aliases)for(unsigned width: {1u,2u,4u,8u})host_writes &= !c.write(alias+0x1000,width,~u64(0))
        && read(c,alias+0x1000,8)==value(image,0x1000,8);
    check("Host write API cannot modify installed ROM",host_writes);
    bool bulk=true;
    for(u32 alias:aliases)bulk &= !c.copy_to_ram(alias,image.data(),16) && !c.zero_ram(alias,16)
        && !c.copy_to_ram(alias,image.data(),0) && !c.zero_ram(alias,0);
    check("RAM bulk-copy and zero helpers reject ROM",bulk);
    c.write(0x100,4,~u32(0));c.write(Cpu::scratch_base,4,~u32(0));c.reset(base);
    check("CPU reset retains ROM but clears RAM/scratchpad",c.has_rom() && read(c,rom)==value(image,0,4)
        && read(c,0x100)==0 && read(c,Cpu::scratch_base)==0 && c.cp0.status==0 && c.GPR.r[7].UD[0]==0);
    c.clear_rom();bool cleared=!c.has_rom();for(u32 alias:aliases)cleared &= !c.mapped(alias,4);
    check("Explicit unload removes every ROM alias",cleared);
    bool copied=c.load_rom(image.data(),image.size());const u8 old=image[0x1000];image[0x1000]^=0xff;
    copied &= read(c,rom+0x1000,1)==old && !c.load_rom(nullptr,Cpu::rom_size) && !c.load_rom(image.data(),4)
        && read(c,rom+0x1000,1)==old && c.load_rom(image.data(),image.size())
        && read(c,boot+0x1000,1)==image[0x1000];
    image[0x1000]=old;copied &= c.load_rom(image.data(),image.size());
    check("Install copies bytes; replacement/rejection is transactional",copied);
    bool fetch=true;
    for(u32 alias:aliases) {
        restart(c,{13});c.pc=alias;c.next_pc=alias+4;c.GPR.r[31].UD[0]=base;
        fetch &= c.run(16)==Stop::Break && c.instructions==6 && c.fault_pc==base && c.GPR.r[2].UD[0]==0x1358
            && read(c,Cpu::scratch_base)==0x1357 && !c.exception_count;
    }
    check("Instruction fetch and JR delay work through ROM aliases",fetch);
    bool end_fetch=true;c.write(0,4,13);
    for(u32 alias:aliases) {
        restart(c,{13});c.pc=alias+Cpu::rom_size-4;c.next_pc=c.pc+4;
        end_fetch &= c.run(1)==Stop::Break && c.fault_pc==alias+Cpu::rom_size-4 && c.instructions==1;
        c.stop=Stop::Running;
        if(alias==0x9fc00000)end_fetch &= c.run(1)==Stop::Break && c.fault_pc==0xa0000000 && c.instructions==2;
        else end_fetch &= c.run(1)==Stop::AddressError && c.fault_pc==alias+Cpu::rom_size && c.instructions==1;
    }
    check("Final ROM word and next-region RAM/unmapped fetch rules",end_fetch);
    bool loads=true;
    for(u32 alias:aliases)for(unsigned op: {0x20u,0x24u,0x21u,0x25u,0x23u,0x27u,0x37u,0x31u}) {
        restart(c,{imm(op,1,2,0x1000),13});c.GPR.r[1].UD[0]=alias;
        const unsigned width=(op==0x20 || op==0x24) ? 1 : (op==0x21 || op==0x25) ? 2 : op==0x37 ? 8 : 4;
        u64 expected=value(image,0x1000,width);
        if(op==0x20 || op==0x21 || op==0x23)if(expected & (u64(1)<<(width*8-1)))expected |= ~u64(0)<<(width*8);
        loads &= c.run(4)==Stop::Break && (op==0x31 ? c.fpr[2]==expected : c.GPR.r[2].UD[0]==expected) && !c.exception_count;
    }
    restart(c,{imm(0x23,1,0,1),13});c.GPR.r[1].UD[0]=boot;
    loads &= c.run(2)==Stop::AddressError && c.exception.cause==0x10 && c.cp0.bad_vaddr==boot+1;
    check("Scalar/COP1 ROM loads retain sign and alignment rules",loads);
    bool quad=true;
    for(u32 alias:aliases)for(unsigned offset=0;offset<16;++offset)for(unsigned rd: {0u,1u,2u}) {
        restart(c,{imm(0x1e,1,rd,int(offset)),13});c.GPR.r[1].UD[0]=alias+Cpu::rom_size-16;
        quad &= c.run(4)==Stop::Break && !c.exception_count;
        if(rd)quad &= c.GPR.r[rd].UD[0]==value(image,Cpu::rom_size-16,8)
            && c.GPR.r[rd].UD[1]==value(image,Cpu::rom_size-8,8);
        else quad &= c.GPR.r[0].UD[0]==0 && c.GPR.r[0].UD[1]==0;
    }
    check("LQ ROM align-down, r0, alias and final-block cases",quad);
    bool merge=true;
    for(u32 alias:aliases)for(unsigned op: {0x22u,0x26u,0x1au,0x1bu})for(unsigned off=0;off<8;++off) {
        const unsigned width=(op==0x22 || op==0x26) ? 4 : 8,offset=off%width;
        const bool left=op==0x22 || op==0x1a;u64 expected=0x123456789abcdef0ULL;
        const unsigned count=left ? offset+1 : width-offset;
        for(unsigned i=0;i<count;++i) {
            const unsigned dst=left ? width-count+i : i,src=left ? i : offset+i;
            expected=(expected & ~(u64(255)<<(8*dst))) | (u64(image[0x1000+src])<<(8*dst));
        }
        if(width==4 && (left || offset==0))expected=u64(s64(s32(expected)));
        restart(c,{imm(op,1,2,offset),13});c.GPR.r[1].UD[0]=alias+0x1000;c.GPR.r[2].UD[0]=0x123456789abcdef0ULL;
        merge &= c.run(4)==Stop::Break && c.GPR.r[2].UD[0]==expected && !c.exception_count;
    }
    check("Unaligned 32/64-bit merge loads read ROM bytes",merge);
    bool stores=true;
    for(u32 alias:aliases)for(unsigned op: {0x28u,0x29u,0x2bu,0x3fu,0x39u}) {
        restart(c,{imm(op,1,2,0x1000),13});c.GPR.r[1].UD[0]=alias;c.GPR.r[2].UD[0]=~u64(0);c.fpr[2]=0xdeadbeef;
        c.cp0.epc=0x12345678;
        stores &= c.run(4)==Stop::AddressError && c.instructions==1 && c.fault_pc==base && c.fault_address==alias+0x1000
            && !c.exception_count && !c.exception.valid && c.cp0.epc==0x12345678 && read(c,alias+0x1000,8)==value(image,0x1000,8);
    }
    check("Scalar/COP1 ROM stores stop without fake CP0 exceptions",stores);
    bool sq=true;
    for(u32 alias:aliases)for(unsigned off=0;off<16;++off) {
        restart(c,{imm(0x1f,1,2,off),13});c.GPR.r[1].UD[0]=alias+0x1000;c.GPR.r[2].UD[0]=c.GPR.r[2].UD[1]=~u64(0);
        sq &= c.run(4)==Stop::AddressError && c.instructions==1 && c.fault_address==alias+0x1000+off
            && read(c,alias+0x1000,8)==value(image,0x1000,8) && read(c,alias+0x1008,8)==value(image,0x1008,8);
    }
    check("SQ ROM store is rejected before either half writes",sq);
    bool merge_stores=true;
    for(u32 alias:aliases)for(unsigned op: {0x2au,0x2eu,0x2cu,0x2du})for(unsigned off=0;off<8;++off) {
        restart(c,{imm(op,1,2,off),13});c.GPR.r[1].UD[0]=alias+0x1000;c.GPR.r[2].UD[0]=~u64(0);
        merge_stores &= c.run(4)==Stop::AddressError && c.instructions==1 && c.fault_address==alias+0x1000+off
            && !c.exception_count && read(c,alias+0x1000,8)==value(image,0x1000,8);
    }
    check("SWL/SWR/SDL/SDR ROM stores reject every byte offset",merge_stores);
    restart(c,{12,imm(9,0,2,42),13});c.GPR.r[17].UD[0]=Cpu::scratch_base;
    c.cp0.status=Cpu::status_bev;c.exception_mode=ExceptionMode::Vector;
    check("BEV SYSCALL enters ROM handler and ERET resumes RAM",c.run(16)==Stop::Break && c.instructions==9
        && c.GPR.r[2].UD[0]==42 && read(c,Cpu::scratch_base+4)==0x20 && c.cp0.epc==base+4
        && c.cp0.status==Cpu::status_bev && c.exception_count==1 && c.exception.vector==bev && c.exception.dispatched);
    restart(c,{(4u<<26)|2u,12,imm(9,0,2,7),13});c.GPR.r[17].UD[0]=Cpu::scratch_base;
    c.cp0.status=Cpu::status_bev;c.exception_mode=ExceptionMode::Vector;
    bool delayed=c.run(1)==Stop::Budget && c.delay_slot && c.run(1)==Stop::Budget && c.pc==bev
        && c.exception.epc==base && c.exception.cause==0x80000020u;
    for(unsigned i=0;i<16 && (c.stop==Stop::Running || c.stop==Stop::Budget);++i)c.run(1);
    // The fixture advances EPC by four; this resumes the original delay-slot
    // instruction once as a normal instruction, then the handler advances again.
    delayed &= c.stop==Stop::Break && c.GPR.r[2].UD[0]==7 && c.exception_count==2 && c.cp0.epc==base+8 && !c.delay_slot;
    check("BEV delay exception and repeated ERET across budgets",delayed);
    restart(c,{(4u<<26)|2u,imm(0x2b,1,2,0),0,13});c.GPR.r[1].UD[0]=boot;c.GPR.r[2].UD[0]=0;
    check("Read-only ROM store in delay slot stops at that instruction",c.run(8)==Stop::AddressError
        && c.fault_pc==base+4 && c.fault_address==boot && c.instructions==2 && !c.exception_count && read(c,boot)==value(image,0,4));
    auto bytes=elf();std::string error;c.cp0.epc=0x12345678;c.write(0x100,4,0x98765432);
    put32(bytes,60,rom);bool elf_ok=!load_elf(c,bytes,error) && c.has_rom() && c.cp0.epc==0x12345678 && read(c,0x100)==0x98765432;
    put32(bytes,60,base);put32(bytes,24,boot);
    elf_ok &= !load_elf(c,bytes,error) && c.has_rom() && c.cp0.epc==0x12345678;
    put32(bytes,24,base);elf_ok &= load_elf(c,bytes,error) && !c.has_rom() && c.run(1)==Stop::Break;
    check("ELF rejects ROM segments/entry transactionally; valid ELF unloads ROM",elf_ok);
    c.clear_rom();
    return stats;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,local=IopCpu::local_base;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
void put(std::vector<u8>& v,unsigned off,u32 value,unsigned width=4){for(unsigned n=0;n<width;++n)v[off+n]=u8(value>>(8*n));}
u32 read(const IopCpu& c,u32 at){u32 v=0;c.read(at,4,v);return v;}
std::vector<u64> state(const IopCpu& c,const SifRegisters& b) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,u64(c.stop),u64(c.exception_mode),c.delay_slot,c.fault_delay,
        c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.exception_count,c.exception.valid,c.exception.cause,c.exception.epc,
        c.exception.bad_vaddr,c.exception.vector,c.exception.dispatched,c.hi,c.lo,c.has_rom(),c.intc_status(),c.intc_mask(),c.intc_control(),
        b.mscom(),b.smcom(),b.msflg(),b.smflg(),b.control(),b.iop_request_pending()};
    for(u32 r:c.r)v.push_back(r);
    for(u32 at:{0u,0x200u,0x204u,0x208u,0x20cu,base,base+4,base+36,base+40,0x1ffffcu,local,local+0xfec,local+0xffc,IopCpu::rom_base,IopCpu::rom_base+IopCpu::rom_size-4})v.push_back(read(c,at));
    return v;
}
void seed(IopCpu& c,const std::shared_ptr<SifRegisters>& b){
    c.reset();c.attach_sif(b);b->reset();b->write_ee(SifRegisters::ee_base,4,0x1234);b->write_ee(SifRegisters::ee_base+0x40,4,SifRegisters::request_iop|0x100);
    c.write(0,4,0x89abcdef);c.write(0x200,4,0xaabbccdd);c.write(base,4,0x12345678);c.write(local,4,0x76543210);c.write(local+0xffc,4,0x89abcdef);
    c.r[7]=0x12345678;c.hi=1;c.lo=2;c.instructions=77;c.pc=base+8;c.next_pc=base+20;c.stop=Stop::Budget;c.delay_slot=c.fault_delay=true;
    c.cp0={0x400001,0x80000020,0x1234,0x5678};c.exception={true,3,4,5,6,true};c.exception_count=9;c.exception_mode=ExceptionMode::Vector;
}
}
std::vector<u8> make_iop_elf_smoke() {
    std::vector<u8> v(0x204,0);v[0]=0x7f;v[1]='E';v[2]='L';v[3]='F';v[4]=v[5]=v[6]=1;
    put(v,16,2,2);put(v,18,8,2);put(v,20,1);put(v,24,base);put(v,28,52);put(v,36,0x1001);
    put(v,40,52,2);put(v,42,32,2);put(v,44,2,2);
    const u32 code[]={imm(15,0,29,0x1f80),imm(13,29,29,0xff0),imm(9,0,8,0x200),imm(0x23,8,2,0),imm(0x23,8,4,4),
        imm(9,2,2,1),imm(0x2b,29,2,-4),imm(0x21,29,3,-2),imm(0x2b,8,2,4),13};
    const u32 text[]={1,0x100,base,base,40,40,5,4},data[]={1,0x200,0x200,0x200,4,16,6,4};
    for(unsigned n=0;n<8;++n){put(v,52+4*n,text[n]);put(v,84+4*n,data[n]);}
    for(unsigned n=0;n<10;++n)put(v,0x100+4*n,code[n]);
    put(v,0x200,0x12345678);return v;
}
bool verify_iop_elf_smoke(const IopCpu& c,u32 entry) {
    return c.stop==Stop::Break && c.instructions==10 && c.code==13 && c.fault_pc==entry+36 && c.pc==entry+40 && c.next_pc==entry+44
        && !c.fault_address && !c.fault_delay && !c.delay_slot && !c.r[0] && c.r[2]==0x12345679 && c.r[3]==0x1234 && !c.r[4]
        && c.r[8]==0x200 && c.r[29]==local+0xff0 && !c.r[28] && !c.hi && !c.lo && !c.has_rom() && !c.exception_count && !c.exception.valid
        && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.cp0.bad_vaddr && !c.intc_status() && !c.intc_mask() && !c.intc_control()
        && read(c,0x200)==0x12345678 && read(c,0x204)==0x12345679 && !read(c,0x208) && !read(c,0x20c) && read(c,local+0xfec)==0x12345679;
}
TestStats iop_elf_tests(IopCpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[190];
        std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    const auto original=make_iop_elf_smoke();std::string error;const auto old=c.sif();const auto b=std::make_shared<SifRegisters>();c.attach_sif(b);
    std::vector<u8> rom(IopCpu::rom_size,0);rom[0]=0xa5;c.load_rom(rom.data(),rom.size());seed(c,b);
    bool success=load_elf(c,original,error) && error.empty() && !c.has_rom() && c.pc==base && c.stop==Stop::Running && !c.r[7] && !c.instructions
        && !c.cp0.status && !c.exception_count && !read(c,local) && read(c,0x200)==0x12345678 && !read(c,0x204) && !read(c,0x20c)
        && c.sif()==b && b->mscom()==0x1234 && b->control()==0x100 && b->iop_request_pending();
    check("IOP ELF success resets core/local/BSS, clears ROM and preserves shared SIF ownership/data",success);

    const u8 bytes[]={1,2,3,4};bool bulk=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned bank=0;bank<4;++bank){const u32 at=(bank*IopCpu::ram_size+0x300)|alias;
        bulk &= c.main_ram_mapped(at,4) && c.copy_to_ram(at,bytes,4) && read(c,0x300)==0x04030201;}
    const u32 prior=read(c,0x300);bulk &= !c.copy_to_ram(0x300,nullptr,4) && c.copy_to_ram(0x300,nullptr,0) && !c.copy_to_ram(local,bytes,4)
        && !c.copy_to_ram(0x1fffff,bytes,4) && !c.main_ram_mapped(local,1) && read(c,0x300)==prior;
    check("Bulk IOP copy is main-RAM-only, alias-aware and atomic on invalid source/span",bulk);

    c.load_rom(rom.data(),rom.size());
    auto reject=[&](const std::vector<u8>& v){seed(c,b);const auto before=state(c,*b);error="stale";return !load_elf(c,v,error) && !error.empty() && state(c,*b)==before && c.sif()==b;};
    bool truncated=true;for(unsigned n=0;n<52;++n)truncated &= reject(std::vector<u8>(original.begin(),original.begin()+n));
    check("Every truncated header rejects without changing CPU/RAM/local/ROM/SIF",truncated);

    bool identity=true;for(unsigned off:{0u,1u,2u,3u,4u,5u,6u,7u,8u}){auto v=original;v[off]^=2;identity &= reject(v);}
    check("Wrong ELF identity, class, endian, version and OS ABI reject transactionally",identity);

    bool machine=true;for(u32 type:{0u,1u,3u,0xff80u}){auto v=original;put(v,16,type,2);machine &= reject(v);}
    for(unsigned off:{18u,20u}){auto v=original;put(v,off,0,off==18 ? 2:4);machine &= reject(v);}
    check("Wrong machine/version and REL/DYN/IRX containers never enter the static IOP loader",machine);

    bool flags=true;for(u32 flag:{2u,4u,0x20u,0x2000u,0x3000u,0x10000000u,0x20924001u,0x02000000u,0x100u,0x400u,0x80000000u}){
        auto v=original;put(v,36,flag);flags &= reject(v);}
    check("PIC, EE/R5900, other MIPS ISAs/ABIs and unknown ELF flags reject",flags);

    bool table=true;for(auto field:std::vector<std::pair<unsigned,u32>>{{40,0},{42,31},{44,0},{44,129},{44,65535},{28,0},{28,0xfffffff0}}){
        auto v=original;put(v,field.first,field.second,field.first==28 ? 4:2);table &= reject(v);}
    check("Invalid header sizes, program-table counts/offsets and overflow reject before reset",table);

    bool entries=true;for(u32 entry:{base+1,0x800000u,0x1ffffcu,local,IopCpu::rom_base,IopCpu::intc_stat_address,0xd0010000u}){
        auto v=original;put(v,24,entry);entries &= reject(v);}
    check("Entry must be aligned main RAM and inside an executable file-backed segment",entries);

    bool executable=true;
    for(unsigned kind=0;kind<4;++kind){auto v=original;if(kind==0)put(v,52+24,4);if(kind==1)put(v,24,0x204);
        if(kind==2){put(v,52+20,80);put(v,24,base+40);}if(kind==3)put(v,52+16,3);executable &= reject(v);}
    check("Non-executable, BSS-only and short entry words reject",executable);

    bool data=true;for(auto field:std::vector<std::pair<unsigned,u32>>{{84+4,0xfffffff0},{84+16,17},{84+20,0},{84+16,0xffffffff}}){
        auto v=original;put(v,field.first,field.second);data &= reject(v);}
    auto short_file=original;short_file.pop_back();data &= reject(short_file);
    check("Late segment truncation/filesz/memsz/offset overflow cannot partially commit earlier code",data);

    bool bounds=true;for(u32 at:{local,IopCpu::rom_base,IopCpu::intc_stat_address,0x800000u,0x1ffffcu,0xfff00000u}){
        auto v=original;put(v,84+8,at);bounds &= reject(v);}
    check("PT_LOAD rejects local/ROM/MMIO/unmapped targets and bank-crossing BSS",bounds);

    bool alignment=true;for(auto field:std::vector<std::pair<unsigned,u32>>{{84+28,3},{84+8,0x201},{84+24,8},{84+24,0x80000000}}){
        auto v=original;put(v,field.first,field.second);alignment &= reject(v);}
    check("Segment alignment congruence and selected permission flag bits are validated",alignment);

    bool overlaps=true;for(u32 at:{base,base+4,0x210004u,0x410004u,0x610004u,0x80010004u,0xa0010004u}){
        auto v=original;put(v,84+8,at);overlaps &= reject(v);}
    check("PT_LOAD overlap detects every physical RAM mirror and KSEG alias",overlaps);

    auto bss_overlap=original;put(bss_overlap,52+20,80);put(bss_overlap,84+8,base+48);
    check("Overlap includes zero-filled memory tails rather than just file bytes",reject(bss_overlap));

    bool dynamic=true;for(u32 type:{2u,3u,5u,7u}){auto v=original;put(v,84,type);dynamic &= reject(v);}
    check("Dynamic/interpreter/shared-library/TLS program headers reject transactionally",dynamic);

    auto no_load=original;put(no_load,52,0);put(no_load,84,0);bool empty=reject(no_load);
    auto zero_text=original;put(zero_text,52+16,0);put(zero_text,52+20,0);empty &= reject(zero_text);
    check("Files without a nonempty executable load reject even if header entry is RAM",empty);

    bool views=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned bank=0;bank<4;++bank){
        auto v=original;const u32 entry=(base+bank*IopCpu::ram_size)|alias;put(v,24,entry);put(v,52+8,entry);b->reset();
        views &= load_elf(c,v,error) && c.run(64)==Stop::Break && verify_iop_elf_smoke(c,entry);
    }
    check("Valid code loads and executes through all twelve IOP main-RAM views",views);

    auto mixed=original;put(mixed,52+8,0x210000);put(mixed,24,0xa0010000);b->reset();
    check("Entry and segment may use different aliases of the same executable backing",load_elf(c,mixed,error) && c.run(64)==Stop::Break && verify_iop_elf_smoke(c,0xa0010000));

    bool ownership=true;for(u32 flag:{0u,1u,0x1000u,0x1001u}){auto v=original;put(v,36,flag);b->reset();ownership &= load_elf(c,v,error);v.assign(v.size(),0);
        ownership &= read(c,base)==0x3c1d1f80 && c.run(64)==Stop::Break && verify_iop_elf_smoke(c,base);}
    check("Supported MIPS-I flag variants load owned bytes independent of the source vector",ownership);

    b->reset();bool smoke=load_elf(c,original,error);smoke &= c.run(64)==Stop::Break;
    check("Original two-segment ELF reads zero BSS, uses local stack and completes in ten instructions",smoke && verify_iop_elf_smoke(c,base));

    auto touching=original;put(touching,84+8,base+40);b->reset();bool adjacent=load_elf(c,touching,error) && read(c,base+40)==0x12345678 && !read(c,base+44);
    auto zero_data=original;put(zero_data,84+16,0);put(zero_data,84+20,0);adjacent &= load_elf(c,zero_data,error) && !read(c,0x200);
    check("Adjacent segments and empty data loads are accepted without inventing overlap",adjacent);

    b->reset();load_elf(c,original,error);c.run(64);const auto expected=state(c,*b);bool budgets=true;
    load_elf(c,original,error);auto initial=state(c,*b);initial[3]=base;initial[6]=u64(Stop::Budget);c.run(0);budgets &= state(c,*b)==initial;
    c.stop=Stop::Cancelled;const auto stopped=state(c,*b);budgets &= !c.step() && c.run(64)==Stop::Cancelled && state(c,*b)==stopped;
    for(u64 budget=1;budget<=16;++budget){load_elf(c,original,error);for(unsigned n=0;n<20 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        budgets &= state(c,*b)==expected && verify_iop_elf_smoke(c,base);}
    load_elf(c,original,error);for(unsigned n=0;n<10;++n)c.step();
    check("Loaded ELF agrees with public step, zero/stopped work and budgets 1..16",budgets && state(c,*b)==expected);

    const auto completed=state(c,*b);auto malformed=original;put(malformed,84+8,local);error="stale";
    check("Rejecting a new ELF preserves a completed guest and its local-stack result",!load_elf(c,malformed,error) && !error.empty() && state(c,*b)==completed);

    bool negative=verify_iop_elf_smoke(c,base);--c.instructions;negative &= !verify_iop_elf_smoke(c,base);++c.instructions;
    c.r[29]^=4;negative &= !verify_iop_elf_smoke(c,base);c.r[29]^=4;c.write(0x208,4,1);negative &= !verify_iop_elf_smoke(c,base);c.write(0x208,4,0);
    c.write(local+0xfec,4,0);negative &= !verify_iop_elf_smoke(c,base);c.write(local+0xfec,4,0x12345679);
    check("ELF verifier rejects wrong instruction count, SP, BSS tail and local result",negative && verify_iop_elf_smoke(c,base));
    c.attach_sif(old);return stats;
}
} // namespace vitasx2

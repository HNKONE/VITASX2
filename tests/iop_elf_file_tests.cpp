// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/elf.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
u32 read(const IopCpu& c,u32 at){u32 v=0;c.read(at,4,v);return v;}
std::vector<u64> state(const IopCpu& c,const SifRegisters& b) {
    std::vector<u64> v={c.pc,c.next_pc,c.instructions,c.code,c.fault_pc,c.fault_address,u64(c.stop),u64(c.exception_mode),c.delay_slot,c.fault_delay,
        c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.exception_count,c.exception.valid,c.exception.cause,c.exception.epc,c.exception.vector,
        c.hi,c.lo,c.has_rom(),c.intc_status(),c.intc_mask(),c.intc_control(),b.mscom(),b.control(),b.iop_request_pending()};
    for(u32 r:c.r)v.push_back(r);
    for(u32 at:{0u,0x200u,0x204u,IopCpu::lab_entry,IopCpu::local_base,IopCpu::local_base+0xfec,IopCpu::rom_base})v.push_back(read(c,at));
    return v;
}
}
int main(int argc,char** argv) {
    if(argc!=2)return 1;const std::string root=argv[1];auto path=[&](const char* n){return root+"/"+n;};
    IopCpu c;auto b=std::make_shared<SifRegisters>();c.attach_sif(b);std::vector<u8> rom(IopCpu::rom_size,0xa5);
    if(!c.ready() || !c.load_rom(rom.data(),rom.size()))return 1;
    c.r[7]=0x12345678;c.instructions=77;c.stop=Stop::Budget;c.cp0={1,2,3,4};c.exception={true,5,6,7,8,true};c.exception_count=9;
    c.write(0x200,4,0x89abcdef);c.write(IopCpu::local_base,4,0x76543210);b->write_ee(SifRegisters::ee_base,4,0x1234);
    b->write_ee(SifRegisters::ee_base+0x40,4,SifRegisters::request_iop|0x100);
    std::string error;unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;
        std::printf("%s IOP-ELF-FILE %02u %s\n",ok ? "PASS":"FAIL",total,name);};
    auto reject=[&](const char* name,const char* file){const auto before=state(c,*b);error="stale";
        check(name,!load_elf_file(c,file,error) && !error.empty() && state(c,*b)==before && c.sif()==b);};
    reject("null path",nullptr);reject("empty path","");
    for(const char* name:{"missing.elf","empty.elf","short.elf","huge.elf","directory","badflags.elf","truncated.elf"})reject(name,path(name).c_str());
    const auto expected=make_iop_elf_smoke();std::vector<u8> actual(expected.size());FILE* fp=std::fopen(path("valid.elf").c_str(),"rb");bool identical=false;
    if(fp){identical=std::fread(actual.data(),1,actual.size(),fp)==actual.size() && std::fgetc(fp)==EOF && actual==expected;std::fclose(fp);}
    check("generated file exactly matches the independent native fixture",identical);
    b->reset();error="stale";check("valid file clears stale error and executes original program",load_elf_file(c,path("valid.elf").c_str(),error)
        && error.empty() && c.run(64)==Stop::Break && verify_iop_elf_smoke(c));
    bool owned=load_elf_file(c,path("valid.elf").c_str(),error);fp=std::fopen(path("valid.elf").c_str(),"r+b");
    if(fp){const u8 zero[4]={};owned &= std::fseek(fp,0x100,SEEK_SET)==0 && std::fwrite(zero,1,4,fp)==4;std::fclose(fp);}else owned=false;
    owned &= read(c,IopCpu::lab_entry)==0x3c1d1f80 && c.run(64)==Stop::Break && verify_iop_elf_smoke(c);
    fp=std::fopen(path("valid.elf").c_str(),"wb");if(fp){owned &= std::fwrite(expected.data(),1,expected.size(),fp)==expected.size();std::fclose(fp);}else owned=false;
    check("loaded IOP code owns bytes independently of the source file",owned);
    std::printf("IOP ELF FILE TEST %u/%u %s\n",passed,total,passed==total ? "PASS":"FAIL");return passed==total && total==12 ? 0:1;
}

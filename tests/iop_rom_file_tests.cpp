// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/rom.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include <cstdio>
#include <string>
#include <vector>

using namespace vitasx2;
namespace {
u32 read(const IopCpu& c,u32 address){u32 v=0;c.read(address,4,v);return v;}
std::vector<u64> state(const IopCpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.hi,c.lo,c.code,c.fault_pc,c.fault_address,c.instructions,
        u64(c.stop),u64(c.exception_mode),c.delay_slot,c.fault_delay,c.cp0.status,c.cp0.cause,c.cp0.epc,
        c.cp0.bad_vaddr,c.exception.valid,c.exception.cause,c.exception.epc,c.exception.bad_vaddr,
        c.exception.vector,c.exception.dispatched,c.exception_count};
    for(u32 value:c.r)v.push_back(value);
    for(u32 at:{0u,0x300u,IopCpu::lab_entry,IopCpu::ram_size-4})v.push_back(read(c,at));
    return v;
}
void seed(IopCpu& c) {
    c.reset();c.r[7]=0x12345678;c.hi=1;c.lo=2;c.instructions=77;c.pc+=8;c.next_pc+=12;
    c.cp0={0x00400001,0x80000020,0x100,0x200};c.exception={true,3,4,5,6,true};c.exception_count=9;
    c.stop=Stop::Budget;c.delay_slot=true;c.exception_mode=ExceptionMode::Vector;c.write(0x300,4,0xaabbccdd);
}
}
int main(int argc,char** argv) {
    if(argc!=2)return 1;
    const std::string root=argv[1];auto path=[&](const char* name){return root+"/"+name;};
    IopCpu c;std::string error;
    if(!load_rom_file(c,path("valid.rom").c_str(),error))return 1;
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){
        ++total;passed+=ok;std::printf("%s IOP-ROM-FILE %02u %s\n",ok ? "PASS" : "FAIL",total,name);
    };
    auto reject=[&](const char* name,const char* file){
        seed(c);const auto before=state(c);const u32 first=read(c,IopCpu::boot_entry),last=read(c,IopCpu::boot_entry+IopCpu::rom_size-4);
        error="stale";check(name,!load_rom_file(c,file,error) && !error.empty() && state(c)==before && c.has_rom()
            && read(c,IopCpu::boot_entry)==first && read(c,IopCpu::boot_entry+IopCpu::rom_size-4)==last);
    };
    reject("null path",nullptr);reject("empty path","");
    for(const char* name:{"missing.rom","empty.rom","short.rom","long.rom","huge.rom","directory"})reject(name,path(name).c_str());
    seed(c);const auto before=state(c);error="stale";
    check("valid install preserves IOP state and clears error",load_rom_file(c,path("valid.rom").c_str(),error) && error.empty() && state(c)==before);
    const u32 first=read(c,IopCpu::boot_entry);bool owned=true;
    FILE* fp=std::fopen(path("valid.rom").c_str(),"r+b");
    if(fp){const u8 zeros[4]={};owned=std::fwrite(zeros,1,4,fp)==4;owned &= std::fclose(fp)==0;}else owned=false;
    owned &= read(c,IopCpu::boot_entry)==first;
    fp=std::fopen(path("valid.rom").c_str(),"r+b");
    if(fp){u8 b[4];for(unsigned i=0;i<4;++i)b[i]=u8(first>>(8*i));owned &= std::fwrite(b,1,4,fp)==4;owned &= std::fclose(fp)==0;}else owned=false;
    check("installed IOP ROM owns its bytes independently of the file",owned);
    seed(c);const auto saved=state(c);
    check("raw zero ROM installs without claiming BIOS compatibility",load_rom_file(c,path("zero.rom").c_str(),error)
        && state(c)==saved && !read(c,IopCpu::boot_entry) && !read(c,IopCpu::boot_entry+IopCpu::rom_size-4));
    check("file-backed IOP boot completes the 44-instruction fixture",load_rom_file(c,path("valid.rom").c_str(),error)
        && c.reset_boot() && c.run(100)==Stop::Break && verify_iop_boot_smoke(c));
    std::printf("IOP ROM FILE TEST %u/%u %s\n",passed,total,passed==total ? "PASS" : "FAIL");
    return passed==total && total==12 ? 0 : 1;
}

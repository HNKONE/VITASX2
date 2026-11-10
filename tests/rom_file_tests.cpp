// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/rom.hpp"
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <string>
#include <vector>
#include <initializer_list>

using namespace vitasx2;
namespace {
constexpr u32 base=0x00100000;
u64 read(const Cpu& c,u32 address,unsigned bytes=4){u64 v=0;c.read(address,bytes,v);return v;}
std::vector<u64> state(const Cpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,c.exception_count,
        u64(c.stop),u64(c.exception_mode),c.delay_slot,c.sa,c.fpu_acc,c.fcr31,c.cp0.status,c.cp0.cause,
        c.cp0.epc,c.cp0.error_epc,c.cp0.bad_vaddr,c.cp0_config(),c.intc_status(),c.intc_mask(),c.intc_pending(),c.exception.valid,c.exception.dispatched,
        c.exception.cause,c.exception.epc,c.exception.bad_vaddr,c.exception.vector};
    for(unsigned i=0;i<32;++i){v.push_back(c.GPR.r[i].UD[0]);v.push_back(c.GPR.r[i].UD[1]);v.push_back(c.fpr[i]);}
    for(const Gpr* g:{&c.HI,&c.LO}){v.push_back(g->UD[0]);v.push_back(g->UD[1]);}
    for(u32 at:{0u,base,Cpu::ram_size-8,Cpu::scratch_base,Cpu::scratch_base+Cpu::scratch_size-8})v.push_back(read(c,at,8));
    return v;
}
void seed(Cpu& c) {
    c.reset(base);c.write(base,4,(0x10u<<26)|(4u<<21)|(1u<<16)|(16u<<11));c.GPR.r[1].UD[0]=0x89abcdef;c.run(1);
    c.request_intc(2);c.request_intc(31);c.write(Cpu::intc_mask_address,4,4);
    c.instructions=77;c.pc=base+8;c.next_pc=base+12;c.stop=Stop::Budget;c.delay_slot=true;
    c.cp0.status=0x12345678;c.cp0.epc=0x87654321;c.fcr31=0xa583c078;c.fpu_acc=0xdeadbeef;c.sa=7;
    c.GPR.r[7].UD[0]=0x1122334455667788ULL;c.GPR.r[31].UD[1]=0x8877665544332211ULL;
    c.fpr[31]=0x7fc12345;c.HI.UD[1]=0x1234;c.LO.UD[0]=0x5678;
    for(u32 at:{0u,base,Cpu::ram_size-8,Cpu::scratch_base,Cpu::scratch_base+Cpu::scratch_size-8})c.write(at,8,0x9abcdef012345678ULL);
}
}
int main(int argc,char** argv) {
    if(argc!=2)return 1;
    const std::string root=argv[1];auto path=[&](const char* name){return root+"/"+name;};
    Cpu c;std::string error;
    if(!load_rom_file(c,path("valid.rom").c_str(),error)){std::fprintf(stderr,"ROM fixture setup: %s\n",error.c_str());return 1;}
    unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s ROM-FILE %02u %s\n",ok ? "PASS" : "FAIL",total,name);};
    auto reject=[&](const char* name,const char* file){
        seed(c);const auto before=state(c);const u64 first=read(c,Cpu::boot_entry,8),last=read(c,Cpu::boot_entry+Cpu::rom_size-8,8);
        error="stale";const bool ok=!load_rom_file(c,file,error) && !error.empty() && state(c)==before && c.has_rom()
            && read(c,Cpu::boot_entry,8)==first && read(c,Cpu::boot_entry+Cpu::rom_size-8,8)==last;
        check(name,ok);
    };
    reject("null path",nullptr);reject("empty path","");
    for(const char* name:{"missing.rom","empty.rom","short.rom","long.rom","huge.rom","directory"})reject(name,path(name).c_str());
    seed(c);const auto before=state(c);error="stale";
    check("valid install preserves CPU/RAM and clears error",load_rom_file(c,path("valid.rom").c_str(),error) && error.empty() && state(c)==before);
    const u64 first=read(c,Cpu::boot_entry);bool owned=true;
    FILE* fp=std::fopen(path("valid.rom").c_str(),"r+b");
    if(fp){const u8 zero[4]={};const bool written=std::fwrite(zero,1,4,fp)==4;owned=std::fclose(fp)==0 && written;}else owned=false;
    owned &= read(c,Cpu::boot_entry)==first;
    fp=std::fopen(path("valid.rom").c_str(),"r+b");
    if(fp){u8 bytes[4];for(unsigned i=0;i<4;++i)bytes[i]=u8(first>>(8*i));owned &= std::fwrite(bytes,1,4,fp)==4;owned &= std::fclose(fp)==0;}else owned=false;
    check("installed bytes are independent of source file",owned);
    seed(c);const auto seeded=state(c);
    check("exact-size raw zero image is accepted without BIOS claims",load_rom_file(c,path("zero.rom").c_str(),error)
        && state(c)==seeded && read(c,Cpu::boot_entry,8)==0 && read(c,Cpu::boot_entry+Cpu::rom_size-8,8)==0);
    check("file-backed boot executes the verified 46-instruction fixture",load_rom_file(c,path("valid.rom").c_str(),error)
        && c.reset_boot() && c.run(64)==Stop::Break && verify_boot_test(c));
    std::printf("ROM FILE TEST %u/%u %s\n",passed,total,passed==total ? "PASS" : "FAIL");
    return passed==total && total==12 ? 0 : 1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
using namespace vitasx2;
namespace {
u32 le32(const std::vector<u8>& b,unsigned a){return b[a]|u32(b[a+1])<<8|u32(b[a+2])<<16|u32(b[a+3])<<24;}
void word(std::vector<u8>& b,unsigned a,u32 value){for(unsigned n=0;n<4;++n)b[a+n]=u8(value>>(8*n));}
std::vector<u64> state(const Cpu& c){std::vector<u64> v={c.pc,c.next_pc,c.instructions,u64(c.stop),c.fault_pc,c.fault_address,c.code,c.delay_slot,c.has_rom(),c.exception_count,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,u64(c.exception_mode)};
    for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}
    for(u32 a:{0x100000u,0x200000u,Cpu::scratch_base,Cpu::rom_base}){u64 x=0;v.push_back(c.read(a,8,x));v.push_back(x);}
    return v;
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    std::ifstream f(argv[1],std::ios::binary);const std::vector<u8> elf{std::istreambuf_iterator<char>(f),{}};if(elf.size()<52)return 2;
    Cpu c;if(!c.ready())return 2;std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s EE-ELF %02u %s\n",ok?"PASS":"FAIL",total,name);};
    bool accepted=true;for(auto profile:std::vector<std::pair<u32,unsigned>>{{0,0},{0x1001,0},{0x10001001,0},{0x20001101,0},{0x20924001,0},{0x20923001,0},{0x20920025,1}}){auto b=elf;word(b,36,profile.first);b[8]=u8(profile.second);accepted &= load_elf(c,b,error)&&error.empty()&&c.pc==le32(elf,24);}
    check("Legacy EE EABI, current R5900 ABI2 and bare-metal O32 profiles load",accepted);
    c.reset();c.GPR.r[7].UD[0]=0xfedcba9876543210ULL;c.GPR.r[7].UD[1]=0xabcdef01;c.pc=0x1234;c.next_pc=0x1238;c.cp0.status=0x123;c.cp0.cause=0x80000020;c.cp0.epc=0x4567;c.cp0.bad_vaddr=0x9876;c.instructions=17;c.exception_count=3;c.exception_mode=ExceptionMode::Vector;
    c.write(0x100000,8,0x1234);c.write(0x200000,8,0xabcd);c.write(Cpu::scratch_base,8,0x9abc);
    std::vector<u8> rom(Cpu::rom_size,0x5a);c.load_rom(rom.data(),rom.size());auto gs=std::make_shared<GifGs>();auto dma=std::make_shared<GifDma>();c.attach_gif(gs);c.attach_gif_dma(dma);const auto before=state(c);
    auto reject=[&](const std::vector<u8>& b){const bool no=!load_elf(c,b,error);return no&&!error.empty()&&state(c)==before&&c.gif()==gs&&c.gif_dma()==dma;};
    bool isas=true;for(unsigned arch=3;arch<16;++arch){auto b=elf;word(b,36,(arch<<28)|0x1001);isas &= reject(b);}check("MIPS-IV/V, MIPS32/64 and R2/R6 ISA flags reject transactionally",isas);
    bool machines=true;for(u32 value:{0x20811001u,0x20841001u,0x20931001u,0x00920001u,0x10921001u}){auto b=elf;word(b,36,value);machines &= reject(b);}check("Other MIPS machines and inconsistent R5900 ISA combinations reject",machines);
    bool abis=true;for(u32 value:{0x20002001u,0x20003001u,0x20004001u,0x20000021u,0x20921021u,0x20920065u}){auto b=elf;word(b,36,value);abis &= reject(b);}check("Unsupported generic EABI/O64 and contradictory ABI2 encodings reject",abis);
    bool flags=true;for(u32 bit:{2u,8u,0x10u,0x40u,0x80u,0x200u,0x800u,0x01000000u,0x02000000u,0x04000000u,0x08000000u}){auto b=elf;word(b,36,0x10001001|bit);flags &= reject(b);}check("PIC, compressed/extended ISA and unknown reserved flags reject",flags);
    auto b=elf;b[7]=3;bool abi=reject(b);b=elf;b[8]=2;abi &= reject(b);b=elf;b[8]=1;abi &= reject(b);check("OSABI and ABI-version checks preserve System V EE profiles",abi);
    b=elf;word(b,28,0);check("Program table cannot overlap the ELF header",reject(b));
    const u32 ph=le32(elf,28);unsigned first=ph;const unsigned count=elf[44]|unsigned(elf[45])<<8;for(unsigned n=0;n<count;++n)if(le32(elf,ph+n*32)==1&&(le32(elf,ph+n*32+24)&1)){first=ph+n*32;break;}
    bool segments=true;for(u32 value:{2u,3u,5u,7u}){b=elf;word(b,first,value);segments &= reject(b);}check("Dynamic/interpreter/shared-library/TLS program segments reject",segments);
    b=elf;word(b,first+24,0x80000005);check("Reserved PT_LOAD permission bits reject",reject(b));
    b=elf;word(b,first+16,3);check("Entry requires four file-backed executable bytes, not implicit BSS",reject(b));
    b=elf;word(b,first+16,0);check("An entirely zero-filled executable entry rejects",reject(b));
    b.assign(16u*1024u*1024u+1,0);check("Memory ELF API enforces the same 16 MiB file bound",reject(b));
    check("Null and empty paths return errors without altering CPU or devices",!load_elf_file(c,nullptr,error)&&!error.empty()&&state(c)==before&&!load_elf_file(c,"",error)&&state(c)==before);
    {std::ofstream out(argv[2],std::ios::binary);out.write("ELF",3);}check("Truncated file read retains all caller state",!load_elf_file(c,argv[2],error)&&state(c)==before);std::remove(argv[2]);
    check("A valid file still loads and clears installed ROM after rejected attempts",load_elf_file(c,argv[1],error)&&error.empty()&&!c.has_rom()&&c.pc==le32(elf,24)&&c.gif()==gs&&c.gif_dma()==dma);
    std::printf("EE ELF PROFILE %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

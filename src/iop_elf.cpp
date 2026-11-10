// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/elf.hpp"
#include "vitasx2/iop.hpp"
#include <cstdio>
#include <cstring>

namespace vitasx2 {
namespace {
constexpr std::size_t max_file=4u*1024u*1024u;
u16 le16(const u8* p){return u16(p[0])|(u16(p[1])<<8);}
u32 le32(const u8* p){return u32(p[0])|(u32(p[1])<<8)|(u32(p[2])<<16)|(u32(p[3])<<24);}
// Main RAM has four physical mirrors in addition to its KSEG views.
u32 backing(u32 address){return address&(IopCpu::ram_size-1);}
struct Segment {u32 offset,address,filesz,memsz,flags;};
}
bool load_elf(IopCpu& cpu,const std::vector<u8>& file,std::string& error) {
    error.clear();auto bad=[&](const char* text){error=text;return false;};
    if(!cpu.ready())return bad("Could not allocate 2 MiB IOP RAM");
    if(file.size()<52 || file.size()>max_file)return bad("IOP ELF must be between 52 bytes and 4 MiB");
    const auto* h=file.data();
    if(std::memcmp(h,"\x7f" "ELF",4))return bad("Not an ELF file");
    if(h[4]!=1 || h[5]!=1 || h[6]!=1 || h[7]!=0 || h[8]!=0)return bad("Requires ELF32 little-endian System V version 1");
    if(le16(h+16)!=2 || le16(h+18)!=8 || le32(h+20)!=1)return bad("Requires a static MIPS ET_EXEC IOP program; IRX is unsupported");
    // Selected MIPS-I bare-metal profile: unspecified or O32 ABI, optional
    // NOREORDER. Reject PIC, EE/R5900, other ISAs/ABIs and unknown flag bits.
    if(le32(h+36)&~u32(0x1001))return bad("Requires MIPS-I/O32 flags without PIC or architectural extensions");
    if(le16(h+40)!=52 || le16(h+42)!=32)return bad("Unexpected ELF/program-header size");
    const u32 entry=le32(h+24),phoff=le32(h+28);const unsigned count=le16(h+44);
    if(!count || count>128 || phoff<52 || u64(phoff)+u64(count)*32>file.size())return bad("Invalid program-header table");
    if((entry&3) || !cpu.main_ram_mapped(entry,4))return bad("Entry must be aligned main IOP RAM");
    std::vector<Segment> segments;bool executable=false;
    for(unsigned n=0;n<count;++n) {
        const auto* p=h+phoff+n*32;const u32 type=le32(p);
        if(type==2 || type==3 || type==5 || type==7)return bad("Dynamic linking, shared libraries and TLS are unsupported");
        if(type!=1)continue;
        const Segment s{le32(p+4),le32(p+8),le32(p+16),le32(p+20),le32(p+24)};const u32 alignment=le32(p+28);
        if(s.filesz>s.memsz || u64(s.offset)+s.filesz>file.size())return bad("Truncated or invalid PT_LOAD data");
        if((s.flags&~u32(7)) || (alignment>1 && ((alignment&(alignment-1)) || ((s.address-s.offset)&(alignment-1)))))return bad("Invalid PT_LOAD flags/alignment");
        if(!s.memsz)continue;
        if(!cpu.main_ram_mapped(s.address,s.memsz))return bad("PT_LOAD must fit one main IOP RAM bank");
        const u64 start=backing(s.address),end=start+s.memsz;
        for(const auto& other:segments)if(start<u64(backing(other.address))+other.memsz && backing(other.address)<end)
            return bad("PT_LOAD overlaps another segment through an IOP RAM mirror");
        const u64 ep=backing(entry);
        if((s.flags&1) && ep>=start && ep+4<=start+s.filesz)executable=true;
        segments.push_back(s);
    }
    if(!executable)return bad("Entry needs four file-backed bytes in executable PT_LOAD");
    // Validation completed before any CPU/RAM/local/ROM or bus state changes.
    // Reset clears BSS and INTC but retains the attachment and peer SIF data.
    cpu.clear_rom();cpu.reset(entry);
    for(const auto& s:segments)if(s.filesz)cpu.copy_to_ram(s.address,h+s.offset,s.filesz);
    return true;
}
bool load_elf_file(IopCpu& cpu,const char* path,std::string& error) {
    error.clear();
    if(!path || !*path){error="IOP ELF path is empty";return false;}
    FILE* fp=std::fopen(path,"rb");if(!fp){error="Cannot open IOP ELF file";return false;}
    if(std::fseek(fp,0,SEEK_END)!=0){std::fclose(fp);error="Cannot seek IOP ELF file";return false;}
    const long length=std::ftell(fp);
    if(length<52 || u64(length)>max_file){std::fclose(fp);error="IOP ELF must be between 52 bytes and 4 MiB";return false;}
    if(std::fseek(fp,0,SEEK_SET)!=0){std::fclose(fp);error="Cannot rewind IOP ELF file";return false;}
    std::vector<u8> file(static_cast<std::size_t>(length));
    const bool read_ok=std::fread(file.data(),1,file.size(),fp)==file.size();
    const bool complete=read_ok && std::fgetc(fp)==EOF && !std::ferror(fp);const bool close_ok=std::fclose(fp)==0;
    if(!complete || !close_ok){error="Could not read complete IOP ELF file";return false;}
    return load_elf(cpu,file,error);
}
} // namespace vitasx2

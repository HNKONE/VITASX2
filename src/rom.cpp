// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/rom.hpp"
#include "vitasx2/iop.hpp"
#include <cstdio>
#include <memory>
#include <new>

namespace vitasx2 {
namespace {
template<class Processor>
bool load_image(Processor& cpu,const char* path,std::string& error,const char* ram_error) {
    error.clear();
    auto bad=[&](const char* message){error=message;return false;};
    if(!cpu.ready())return bad(ram_error);
    if(!path || !*path)return bad("ROM path is empty");
    FILE* fp=std::fopen(path,"rb");
    if(!fp)return bad("Cannot open ROM file");
    if(std::fseek(fp,0,SEEK_END)!=0){std::fclose(fp);return bad("Cannot seek ROM file");}
    const long length=std::ftell(fp);
    if(length!=static_cast<long>(Processor::rom_size)){
        std::fclose(fp);return bad("ROM file must be exactly 4 MiB");
    }
    if(std::fseek(fp,0,SEEK_SET)!=0){std::fclose(fp);return bad("Cannot rewind ROM file");}
    std::unique_ptr<u8[]> bytes(new(std::nothrow) u8[Processor::rom_size]);
    if(!bytes){std::fclose(fp);return bad("Could not allocate ROM input buffer");}
    const bool read_ok=std::fread(bytes.get(),1,Processor::rom_size,fp)==Processor::rom_size;
    const int tail=std::fgetc(fp);
    const bool complete=read_ok && tail==EOF && !std::ferror(fp);
    const int close_result=std::fclose(fp);
    if(!complete || close_result!=0)return bad("Could not read one complete, exact-size ROM image");
    if(!cpu.load_rom(bytes.get(),Processor::rom_size))return bad("Could not allocate installed ROM image");
    return true;
}
}
bool load_rom_file(Cpu& cpu,const char* path,std::string& error) {
    return load_image(cpu,path,error,"EE RAM is not allocated");
}
bool load_rom_file(IopCpu& cpu,const char* path,std::string& error) {
    return load_image(cpu,path,error,"IOP RAM is not allocated");
}
} // namespace vitasx2

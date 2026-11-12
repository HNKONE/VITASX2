// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
namespace vitasx2 {
namespace {
void put32(std::array<u8,BootstrapKernel::argument_bytes>& b,unsigned at,u32 value){for(unsigned n=0;n<4;++n)b[at+n]=u8(value>>(n*8));}
}
bool BootstrapKernel::set_arguments(const std::vector<std::string>& args,std::string& error){
    error.clear();if(root_.active){error="Arguments are fixed after SetupThread";return false;}
    if(args.size()>15){error="Bootstrap accepts at most 15 arguments plus argv terminator";return false;}
    std::array<u8,argument_bytes> bytes{};unsigned at=68;
    for(unsigned n=0;n<args.size();++n){const auto& arg=args[n];
        if(arg.find('\0')!=std::string::npos||arg.size()>=bytes.size()-at){error="Bootstrap argument payload exceeds 256 bytes or contains NUL";return false;}
        put32(bytes,4+n*4,at);for(char c:arg)bytes[at++]=u8(c);bytes[at++]=0;
    }
    put32(bytes,0,u32(args.size()));arguments_=bytes;argc_=unsigned(args.size());return true;
}
bool BootstrapKernel::executable(u32 address) const {
    if(address&3)return false;
    for(const auto& r:image_.ranges)if((r.flags&1)&&address>=r.begin&&u64(address)+4<=r.files_end)return true;
    return false;
}
bool BootstrapKernel::argument_storage(u32 address) const {
    if(address&3)return false;
    // Selected bootstrap accepts the SDK's writable BSS argument object only.
    for(const auto& r:image_.ranges)if((r.flags&2)&&address>=r.files_end&&u64(address)+argument_bytes<=r.end)return true;
    return false;
}
bool BootstrapKernel::call(Cpu& c,u32 at,bool delay){
    if(delay||c.exception_mode!=ExceptionMode::Stop||(c.cp0.status&(Cpu::status_exl|Cpu::status_erl))||image_.ranges.empty())return false;
    const u32 service=c.GPR.r[3].UL[0];u32 result=0;bool returns=true;
    switch(service){
    case 60:{
        if(root_.active)return false;
        const u32 gp=c.GPR.r[4].UL[0],requested=c.GPR.r[5].UL[0],size=c.GPR.r[6].UL[0],args=c.GPR.r[7].UL[0],exit=c.GPR.r[8].UL[0];
        const u64 top=requested==0xffffffffu?u64(Cpu::ram_size-4096):u64(requested)+size;
        if((gp&3)||gp>=Cpu::ram_size||size<context_bytes+32||(size&15)||size>0x7fffffffu||top>Cpu::ram_size||top<size||(top&15))return false;
        const u32 base=u32(top-size),sp=u32(top-context_bytes);
        if(base<image_.end||!c.main_ram_mapped(base,size)||!executable(exit)||!argument_storage(args)||!c.main_ram_mapped(args,argument_bytes))return false;
        auto bytes=arguments_;
        for(unsigned n=0;n<argc_;++n){u32 offset=0;for(unsigned k=0;k<4;++k)offset|=u32(bytes[4+n*4+k])<<(k*8);put32(bytes,4+n*4,args+offset);}
        // Both complete direct RAM ranges are preflighted before any effect.
        if(!c.copy_to_ram(args,bytes.data(),bytes.size())||!c.zero_ram(sp,context_bytes))return false;
        root_={true,1,gp,base,size,u32(top),sp,args,exit,0};result=sp;break;
    }
    case 61:{
        if(!root_.active)return false;
        const u32 begin=c.GPR.r[4].UL[0],size=c.GPR.r[5].UL[0];
        const u64 end=size==0xffffffffu?root_.stack_base:u64(begin)+size;
        if(begin<image_.end||begin>root_.stack_base||end<begin||end>root_.stack_base||(size!=0xffffffffu&&size>0x7fffffffu))return false;
        heap_={true,begin,u32(end)};result=u32(end);break;
    }
    case 62:if(!heap_.active)return false;result=heap_.end;break;
    case 47:if(!root_.active)return false;result=root_.id;break;
    case 127:result=Cpu::ram_size;break;
    case 100:
        // Interpreter RAM has no deferred stores or separate I-cache copies.
        // Select only SDK WRITEBACK_DCACHE and INVALIDATE_ICACHE here.
        if(!root_.active||(c.GPR.r[4].UL[0]!=0&&c.GPR.r[4].UL[0]!=2))return false;
        ++cache_syncs_;returns=false;break;
    default:return false;
    }
    if(returns)c.GPR.r[2].UD[0]=result; // Preserve the independent upper 64 bits.
    ++handled_;last_service_=service;last_pc_=at;return true;
}
} // namespace vitasx2

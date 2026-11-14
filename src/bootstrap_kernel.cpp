// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/sif0_dma.hpp"
#include "vitasx2/sif1_dma.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstring>
namespace vitasx2 {
namespace {
void put32(std::array<u8,BootstrapKernel::argument_bytes>& b,unsigned at,u32 value){for(unsigned n=0;n<4;++n)b[at+n]=u8(value>>(n*8));}
u32 canonical(u32 a){return Cpu::canonical_address(a);}
}
const u8* BootstrapKernel::gate(u32 address,std::size_t bytes) const {
    static constexpr u8 code[]={u8(return_opcode),u8(return_opcode>>8),u8(return_opcode>>16),u8(return_opcode>>24)};
    static constexpr u8 irq[]={u8(interrupt_return_opcode),u8(interrupt_return_opcode>>8),u8(interrupt_return_opcode>>16),u8(interrupt_return_opcode>>24)};
    static constexpr u8 exit[]={u8(thread_exit_opcode),u8(thread_exit_opcode>>8),u8(thread_exit_opcode>>16),u8(thread_exit_opcode>>24)};
    if(image_.ranges.empty()||bytes!=4)return nullptr;
    if(canonical(address)==return_pc)return code;
    if(canonical(address)==interrupt_return_pc)return irq;
    return canonical(address)==thread_exit_pc?exit:nullptr;
}
bool BootstrapKernel::callback_address(u32 address) const {
    const u32 a=canonical(address);if(a&3)return false;
    if(executable(a))return true;
    // Explicit SDK kernel-work window; guest kCopy populates it through RAM.
    if(a<0x70000u||a>=0x90000u)return false;
    for(const auto& r:image_.ranges)if(a<r.end&&u64(a)+4>r.begin)return false;
    return true;
}
void BootstrapKernel::capture(Frame& f,const Cpu& c){
    std::memcpy(f.gpr.data(),c.GPR.r,sizeof(c.GPR.r));f.hi=c.HI;f.lo=c.LO;
    std::memcpy(f.fpr.data(),c.fpr,sizeof(c.fpr));f.cp0=c.cp0;f.exception=c.exception;f.exceptions=c.exception_count;
    f.pc=c.pc;f.next_pc=c.next_pc;f.sa=c.sa;f.fcr31=c.fcr31;f.fpu_acc=c.fpu_acc;f.config=c.cp0_config_;f.delay=c.delay_slot;
}
void BootstrapKernel::restore(const Frame& f,Cpu& c){
    std::memcpy(c.GPR.r,f.gpr.data(),sizeof(c.GPR.r));c.HI=f.hi;c.LO=f.lo;
    std::memcpy(c.fpr,f.fpr.data(),sizeof(c.fpr));c.cp0=f.cp0;c.exception=f.exception;
    c.pc=f.pc;c.next_pc=f.next_pc;c.delay_slot=f.delay;c.sa=f.sa;c.fcr31=f.fcr31;c.fpu_acc=f.fpu_acc;c.cp0_config_=f.config;
}
bool BootstrapKernel::enter(Cpu& c,u32 service,u32 at){
    if(!root_.active||depth_==max_depth||!callback_address(handlers_[service]))return false;
    auto& f=frames_[depth_];capture(f,c);f.service=service;f.at=at;
    ++depth_;if(depth_>peak_depth_)peak_depth_=depth_;
    c.GPR.r[31].UD[0]=return_pc;c.pc=handlers_[service];c.next_pc=c.pc+4;c.delay_slot=false;
    ++dispatches_;++handled_;last_service_=service;last_pc_=at;return true;
}
bool BootstrapKernel::leave(Cpu& c,bool delay){
    if(delay||c.exception_mode!=ExceptionMode::Stop||!depth_)return false;
    if(interrupt_active_&&depth_<=interrupt_depth_)return false;
    const auto& f=frames_[depth_-1];if(c.exception_count!=f.exceptions)return false;
    const u64 result=c.GPR.r[2].UD[0];
    restore(f,c);c.GPR.r[2].UD[0]=result;
    frames_[--depth_]={};++returns_;return true;
}
bool BootstrapKernel::interrupt(Cpu& c,u32 lines){
    // Selected single-source HLE ABI: mixed/unknown lines retain native traps.
    if(c.stop!=Stop::Running||!root_.active||interrupt_active_||c.exception_mode!=ExceptionMode::Stop
        ||(c.cp0.status&0x10007u)!=0x10001u)return false;
    if(lines==0x800u&&(c.cp0.status&0x800u))return interrupt_dmac(c,c.dmac_pending());
    if(lines!=0x400u||!(c.cp0.status&0x400u))return false;
    const u32 pending=c.intc_status_&c.intc_mask_;
    if(pending!=(1u<<12))return interrupt_list(c,pending);
    if(!intc12_handler_||!callback_address(intc12_handler_))return false;
    interrupt_general_=false;interrupt_cause_=12;
    capture(interrupt_frame_,c);interrupt_depth_=depth_;interrupt_active_=true;
    c.intc_status_&=~(1u<<12);c.intc_active_=c.intc_pending();
    // The explicit HLE dispatcher runs in kernel mode with IE clear. This is
    // not native BIOS exception entry; the complete interrupted PC pair is saved.
    c.cp0.status&=~0x1bu;
    c.GPR.r[31].UD[0]=interrupt_return_pc;c.pc=intc12_handler_;c.next_pc=c.pc+4;c.delay_slot=false;
    c.code=0;++interrupts_;return true;
}
bool BootstrapKernel::leave_interrupt(Cpu& c,bool delay){
    if(delay||c.exception_mode!=ExceptionMode::Stop||!interrupt_active_||depth_!=interrupt_depth_
        ||c.exception_count!=interrupt_frame_.exceptions)return false;
    if(interrupt_dmac_){
        ++dmac_callback_returns_;
        if(s32(c.GPR.r[2].UL[0])>=0&&next_dmac_callback(c))return true;
        ++dmac_returns_;pending_dmac_={};pending_dmac_size_=pending_dmac_next_=0;
    }else if(interrupt_general_){
        ++list_callback_returns_;
        if(s32(c.GPR.r[2].UL[0])>=0&&next_intc_callback(c))return true;
        ++list_returns_;pending_handlers_={};pending_size_=pending_next_=0;
    }else ++interrupt_returns_;
    restore(interrupt_frame_,c);interrupt_frame_={};interrupt_active_=false;interrupt_general_=interrupt_dmac_=false;
    // An idle callback must either select a thread made ready by guest code or
    // park again. Never execute the stale continuation of a waiting thread.
    if(interrupt_idle_){interrupt_idle_=false;schedule_pending_=true;}
    return true;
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
    address=canonical(address);
    if(address&3)return false;
    for(const auto& r:image_.ranges)if((r.flags&1)&&address>=r.begin&&u64(address)+4<=r.files_end)return true;
    return false;
}
bool BootstrapKernel::argument_storage(u32 address) const {
    address=canonical(address);
    if(address&3)return false;
    // Selected bootstrap accepts the SDK's writable BSS argument object only.
    for(const auto& r:image_.ranges)if((r.flags&2)&&address>=r.files_end&&u64(address)+argument_bytes<=r.end)return true;
    return false;
}
bool BootstrapKernel::call(Cpu& c,u32 at,bool delay){
    if(process_exit_.complete)return false;
    if(canonical(at)==return_pc&&c.code==return_opcode){if(!leave(c,delay))return false;schedule(c);return true;}
    if(canonical(at)==interrupt_return_pc&&c.code==interrupt_return_opcode){if(!leave_interrupt(c,delay))return false;schedule(c);return true;}
    const bool thread_return=canonical(at)==thread_exit_pc&&c.code==thread_exit_opcode;
    if(thread_return&&(current_thread_<=1||depth_||interrupt_active_))return false;
    if(delay||c.exception_mode!=ExceptionMode::Stop||(c.cp0.status&(Cpu::status_exl|Cpu::status_erl))||image_.ranges.empty())return false;
    const u32 service=thread_return?35:c.GPR.r[3].UL[0];u64 result=0;bool returns=true;
    if(!thread_return&&service<syscall_slots&&handlers_[service])return enter(c,service,at);
    switch(service){
    case 4:
        if(!exit_process(c,at))return false;
        returns=false;break;
    case 2:{
        const auto control=c.gs_control();
        if(!root_.active||interrupt_active_||!control||!control->kernel_crt_enabled()
            ||!control->set_crt(c.GPR.r[4].UL[0],c.GPR.r[5].UL[0],c.GPR.r[6].UL[0],(osd_config_&8)!=0))return false;
        returns=false;break; // The SDK declares SetGsCrt void.
    }

    case 112:case 113:case u32(-112):case u32(-113):{
        const auto control=c.gs_control();
        if(!root_.active||!control||!control->kernel_imr_enabled()
            ||(interrupt_active_&&(service==112||service==113)))return false;
        if(service==112||service==u32(-112)){
            if(!control->get_imr(result))return false;
        }else if(!control->put_imr(c.GPR.r[4].UD[0],result))return false;
        break;
    }
    case 118:case u32(-118):case 119:case u32(-119):{
        if(!root_.active||!sif_attached(c)||!c.sif1_dma()||!c.sif1_dma()->attached(c)
            ||(interrupt_active_&&(service==118||service==119)))return false;
        if(service==118||service==u32(-118))result=u64(s64(c.sif1_dma()->status(c.GPR.r[4].UL[0])));
        else {u32 id=0;if(!c.sif1_dma()->submit(c,c.GPR.r[4].UL[0],c.GPR.r[5].UL[0],id))return false;result=id;}
        break;
    }
    case 121:case 122:
        if(!sif_call(c,service,result))return false;
        break;
    case 18:case 19:case 22:case 23:case u32(-28):case u32(-29):
        if(!dmac_call(c,service,result))return false;
        break;
    case 120:case u32(-120):
        if(!root_.active||(interrupt_active_&&service==120)||!c.sif0_dma()
            ||!c.write(Sif0Dma::chcr_address,4,0x184))return false;
        returns=false;break;
    case 110:case 111:{
        if(!root_.active||interrupt_active_)return false;
        const u32 address=c.GPR.r[4].UL[0],size=c.GPR.r[5].UL[0],offset=c.GPR.r[6].UL[0];
        if(size>0x7fffffffu||offset>0x7fffffffu)return false;
        // Byte buffers, clipped to the SDK replacement's 128-byte bank.
        // Empty transfers never dereference their pointer. Preflight the
        // complete effective range before changing either bank or guest RAM.
        const u32 count=offset<osd_extended_bytes?(size<osd_extended_bytes-offset?size:osd_extended_bytes-offset):0;
        if(count&&(!address||!c.main_ram_mapped(address,count)))return false;
        if(service==110){
            std::array<u8,osd_extended_bytes> bytes{};
            for(u32 n=0;n<count;++n){u64 v=0;if(!c.read(address+n,1,v))return false;bytes[n]=u8(v);}
            for(u32 n=0;n<count;++n)osd_extended_[offset+n]=bytes[n];
            ++osd_extended_writes_;returns=false;
        }else{
            if(count&&!c.copy_to_ram(address,osd_extended_.data()+offset,count))return false;
            ++osd_extended_reads_;result=0; // Selected system-configuration result, not a byte count.
        }
        break;
    }
    case 74:case 75:{
        const u32 address=c.GPR.r[4].UL[0];
        // These SDK services are void. Invalid requests retain the native
        // syscall exception rather than fabricating a success/error return.
        if(!root_.active||interrupt_active_||!address||(address&3)||!c.main_ram_mapped(address,4))return false;
        if(service==74){
            u64 value=0;if(!c.read(address,4,value))return false;
            osd_config_=u32(value);++osd_writes_;
        }else{
            std::array<u8,4> bytes{};for(unsigned n=0;n<4;++n)bytes[n]=u8(osd_config_>>(8*n));
            if(!c.copy_to_ram(address,bytes.data(),bytes.size()))return false;
            ++osd_reads_;
        }
        returns=false;break;
    }
    case 32:case 33:case 34:case 35:case 41:case 43:
        if(!thread_call(c,service,result))return false;
        break;
    case 64:case 65:case 66:case 68:case 69:case 71:
    case u32(-67):case u32(-70):case u32(-72):case u32(-73):
        if(!semaphore_call(c,service,result))return false;
        break;
    case 16:case 17:case 20:case 21:case u32(-26):case u32(-27):
        if(!intc_call(c,service,result))return false;
        break;
    case 116:{
        const u32 id=c.GPR.r[4].UL[0],address=c.GPR.r[5].UL[0];
        if(id==300){
            if(!root_.active||(address&&!callback_address(address)))return false;
            intc12_handler_=address;++interrupt_updates_;result=0;break;
        }
        if(!root_.active||id>=syscall_slots||id==116||(address&&!callback_address(address)))return false;
        handlers_[id]=address;++table_updates_;result=0;break;
    }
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
        root_={true,1,gp,base,size,u32(top),sp,args,exit,0};initialize_root_thread(c);result=sp;break;
    }
    case 61:{
        if(!root_.active)return false;
        const u32 begin=c.GPR.r[4].UL[0],size=c.GPR.r[5].UL[0];
        const u64 end=size==0xffffffffu?root_.stack_base:u64(begin)+size;
        if(begin<image_.end||begin>root_.stack_base||end<begin||end>root_.stack_base||(size!=0xffffffffu&&size>0x7fffffffu))return false;
        heap_={true,begin,u32(end)};result=u32(end);break;
    }
    case 62:if(!heap_.active)return false;result=heap_.end;break;
    case 47:case u32(-47):if(!root_.active||!current_thread_)return false;result=current_thread_;break;
    case 127:result=Cpu::ram_size;break;
    case 100:
        // Interpreter RAM has no deferred stores or separate I-cache copies.
        // Select only SDK WRITEBACK_DCACHE and INVALIDATE_ICACHE here.
        if(!root_.active||(c.GPR.r[4].UL[0]!=0&&c.GPR.r[4].UL[0]!=2))return false;
        ++cache_syncs_;returns=false;break;
    default:return false;
    }
    if(returns)c.GPR.r[2].UD[0]=result; // Preserve the independent upper 64 bits.
    ++handled_;last_service_=service;last_pc_=at;schedule(c);return true;
}
} // namespace vitasx2

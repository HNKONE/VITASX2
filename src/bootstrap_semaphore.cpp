// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
namespace vitasx2 {
namespace {
bool descriptor(const Cpu& c,u32 address){return address&&!(address&3)&&c.main_ram_mapped(address,24);}
void put32(std::array<u8,24>& bytes,unsigned at,u32 value){for(unsigned n=0;n<4;++n)bytes[at+n]=u8(value>>(n*8));}
}
const BootstrapKernel::Semaphore* BootstrapKernel::semaphore(u32 id) const {
    if(id)for(const auto& s:semaphores_)if(s.id==id)return &s;
    return nullptr;
}
bool BootstrapKernel::semaphore_call(Cpu& c,u32 service,u64& result){
    // Scheduling is deferred while an interrupt/call capsule owns the CPU.
    const bool interrupt_variant=service==u32(-67)||service==u32(-70)||service==u32(-72)||service==u32(-73);
    if(!root_.active||(interrupt_active_&&!interrupt_variant))return false;
    result=~u64(0);
    if(service==64){
        const u32 address=c.GPR.r[4].UL[0];
        if(!descriptor(c,address)||next_semaphore_id_>0x7fffffffu)return true;
        u64 maximum=0,initial=0,option=0;
        // The SDK leaves count/wait_threads/attr uninitialized on creation.
        // Read only the input fields selected by the SDK/Play! convention.
        if(!c.read(address+4,4,maximum)||!c.read(address+8,4,initial)||!c.read(address+20,4,option))return true;
        if(!maximum||maximum>0x7fffffffu||initial>maximum)return true;
        for(auto& s:semaphores_)if(!s.id){
            s={next_semaphore_id_++,u32(initial),u32(maximum),u32(initial),u32(option)};
            result=s.id;++semaphore_updates_;return true;
        }
        return true;
    }
    const u32 id=c.GPR.r[4].UL[0];
    for(auto& s:semaphores_)if(s.id&&s.id==id){
        switch(service){
        case 65:case u32(-73):
            result=s.id;while(wake_semaphore(s.id,~u64(0))){}
            s={};++semaphore_updates_;return true;
        case 66:case u32(-67):
            if(wake_semaphore(s.id,s.id)){result=s.id;++semaphore_updates_;return true;}
            if(s.count==s.maximum)return true;
            ++s.count;result=s.id;++semaphore_updates_;return true;
        case 68:case 69:case u32(-70):
            if(!s.count){
                if(service!=68)return true;
                if(!wait_semaphore(c,s.id))return false;
                result=s.id;++semaphore_updates_;return true;
            }
            --s.count;result=s.id;++semaphore_updates_;return true;
        case 71:case u32(-72):{
            const u32 address=c.GPR.r[5].UL[0];if(!descriptor(c,address))return true;
            std::array<u8,24> bytes{};
            // Preserve SDK init_count/attr bytes; only the selected status
            // fields are outputs. Complete direct-RAM preflight precedes writes.
            for(unsigned n=0;n<6;++n){u64 value=0;if(!c.read(address+n*4,4,value))return true;put32(bytes,n*4,u32(value));}
            put32(bytes,0,s.count);put32(bytes,4,s.maximum);put32(bytes,12,semaphore_waiters(s.id));put32(bytes,20,s.option);
            if(!c.copy_to_ram(address,bytes.data(),bytes.size()))return true;
            result=s.id;++semaphore_queries_;return true;
        }
        default:return false;
        }
    }
    return true;
}
} // namespace vitasx2

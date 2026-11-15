// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee.hpp"
#include "vitasx2/ee_tlb.hpp"
namespace vitasx2 {
bool Cpu::set_native_mmu(bool enabled){
    if(enabled&&(!tlb_||bootstrap_))return false;
    native_mmu_=enabled;return true;
}
void Cpu::memory_fault(const MemoryFault& fault,u32 at,u32 address){
    if(!fault.code){fail(Stop::Unsupported,at,address);return;}
    raise(fault.code,at,address,fault.code==4||fault.code==5?Stop::AddressError:Stop::Exception,fault.refill);
}
bool Cpu::resolve_guest(u32 address,unsigned bytes,bool store,bool fetch,u32& bus,MemoryFault& fault) const {
    fault={};
    if(!tlb_||bootstrap_||!bytes)return false;
    const unsigned mode=cp0.status&(status_exl|status_erl)?0:(cp0.status>>3)&3;
    if(mode==3)return false;
    if(address>=0x80000000u&&(mode==2||(mode==1&&(address<0xc0000000u||address>=0xe0000000u)))){
        fault.code=store?5:4;return false;
    }
    if(address>=0x80000000u&&address<0xc0000000u)bus=address&0x1fffffffu;
    else if(address<0x80000000u&&(cp0.status&status_erl))bus=address;
    else {
        const auto result=tlb_->translate_native(address,fetch?EeTlb::Access::Fetch:store?EeTlb::Access::Write:EeTlb::Access::Read);
        switch(result.status){
        case EeTlb::TranslationStatus::Mapped:
            if(bytes>result.contiguous_bytes)return false;
            if(result.target==EeTlb::Target::Scratchpad){
                // Only an explicit SPR result may enter the host scratch view.
                // Ordinary physical PFNs still pass the isolation check below.
                if(fetch||result.scratch_offset>=scratch_size||bytes>scratch_size-result.scratch_offset)return false;
                bus=scratch_base+result.scratch_offset;return true;
            }
            bus=result.physical;break;
        case EeTlb::TranslationStatus::Miss:fault={store?3u:2u,true};return false;
        case EeTlb::TranslationStatus::Invalid:fault.code=store?3:2;return false;
        case EeTlb::TranslationStatus::Modified:fault.code=1;return false;
        default:return false; // Ambiguous/illegal/unqualified accesses are Unsupported.
        }
    }
    // Existing flat helpers recognize virtual SDK aliases above 0x20000000.
    // Never reinterpret a translated physical address as one of those aliases.
    if(bus>=0x20000000u||bytes>0x20000000u-bus){fault.code=fetch?6:7;return false;}
    return true;
}
} // namespace vitasx2

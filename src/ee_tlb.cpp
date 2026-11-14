// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
namespace vitasx2 {
u32* EeTlb::selected(unsigned reg){
    switch(reg){case 0:return &registers_.index;case 2:return &registers_.lo0;
    case 3:return &registers_.lo1;case 5:return &registers_.mask;
    case 6:return &registers_.wired;case 10:return &registers_.hi;default:return nullptr;}
}
bool EeTlb::read(unsigned reg,u32& value){const auto p=selected(reg);if(!p)return false;value=*p;++reads_;return true;}
bool EeTlb::write(unsigned reg,u32 value){const auto p=selected(reg);if(!p)return false;*p=value;++writes_;return true;}
bool EeTlb::write_indexed(){
    const u32 index=registers_.index&63;if(index>=entries_.size())return false;
    Entry entry{registers_.mask,registers_.hi,registers_.lo0,registers_.lo1,true};
    // R5900/PCSX2 descriptor cache-mode normalization. No host mapping occurs.
    const bool scratch=(entry.lo0&0x80000000u)!=0;
    for(auto p:{&entry.lo0,&entry.lo1}){
        const u32 mode=(*p>>3)&7;
        if(scratch)*p=(*p&~0x38u)|0x18;
        else if(mode!=2&&mode!=3&&mode!=7)*p=(*p&~0x38u)|0x10;
    }
    entries_[index]=entry;++indexed_writes_;return true;
}
bool EeTlb::read_indexed(){
    const u32 index=registers_.index&63;if(index>=entries_.size())return false;
    const auto& e=entries_[index];const u32 global=e.lo0&e.lo1&1;
    registers_.mask=e.mask&0x01ffe000u;
    registers_.hi=e.hi&~(registers_.mask|0x1f00u);
    registers_.lo0=(e.lo0&0x03fffffeu)|global;
    registers_.lo1=(e.lo1&0x83fffffeu)|global;
    ++indexed_reads_;return true;
}
void EeTlb::probe(){
    // EntryHi contains VPN2 in bits 31:13 and ASID in bits 7:0.
    // Use each stored PageMask, never the staging PageMask. V/D/PFN/SPR
    // do not participate in a tag probe. `written` is diagnostic only.
    registers_.index=0x80000000u;
    for(unsigned i=0;i<entries_.size();++i){
        const auto& e=entries_[i];
        const u32 tag_mask=0xffffe000u&~(e.mask&0x01ffe000u);
        const bool global=(e.lo0&e.lo1&1u)!=0;
        if(((e.hi^registers_.hi)&tag_mask)==0 &&
           (global||((e.hi^registers_.hi)&0xffu)==0)){
            // Multiple matches are architecturally indeterminate. The lab
            // selects the first slot deterministically, as PCSX2 does.
            registers_.index=i;break;
        }
    }
    ++probes_;
}
} // namespace vitasx2

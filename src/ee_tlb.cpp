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
bool EeTlb::read_native(unsigned reg,u32& value){
    if(reg!=1&&reg!=6)return read(reg,value);
    const u32 wired=registers_.wired&63u;
    if(wired>47||(reg==1&&(random_<wired||random_>47)))return false;
    value=reg==1?random_:wired;++reads_;return true;
}
bool EeTlb::write_native(unsigned reg,u32 value){
    if(reg==1)return false; // Random is read-only; do not guess a write effect.
    if(reg!=6)return write(reg,value);
    const u32 wired=value&63u;if(wired>47)return false;
    registers_.wired=wired;random_=47;++wired_generation_;++writes_;return true;
}
void EeTlb::tick_native(){
    const u32 wired=registers_.wired&63u;if(wired>47)return;
    random_=random_<=wired||random_>47?47:random_-1;
}
bool EeTlb::write_indexed(){
    if(!write_slot(registers_.index&63u))return false;
    ++indexed_writes_;return true;
}
bool EeTlb::write_random_native(){
    const u32 wired=registers_.wired&63u;
    if(wired>47||random_<wired||!write_slot(random_))return false;
    ++random_writes_;return true;
}
bool EeTlb::write_slot(u32 index){
    if(index>=entries_.size())return false;
    Entry entry{registers_.mask,registers_.hi,registers_.lo0,registers_.lo1,true};
    // R5900/PCSX2 descriptor cache-mode normalization. No host mapping occurs.
    const bool scratch=(entry.lo0&0x80000000u)!=0;
    for(auto p:{&entry.lo0,&entry.lo1}){
        const u32 mode=(*p>>3)&7;
        if(scratch)*p=(*p&~0x38u)|0x18;
        else if(mode!=2&&mode!=3&&mode!=7)*p=(*p&~0x38u)|0x10;
    }
    entries_[index]=entry;return true;
}
bool EeTlb::read_indexed(){
    return read_indexed_profile(false);
}
bool EeTlb::read_indexed_native(){
    return read_indexed_profile(true);
}
bool EeTlb::read_indexed_profile(bool native){
    const u32 index=registers_.index&63;if(index>=entries_.size())return false;
    const auto& e=entries_[index];const u32 global=e.lo0&e.lo1&1;
    registers_.mask=e.mask&0x01ffe000u;
    registers_.hi=e.hi&~(registers_.mask|0x1f00u);
    // EE Core register layout: S is bit 31 of EntryLo0 only. Dropping it
    // turns a guest TLBR -> permission update -> TLBWI into a RAM mapping.
    registers_.lo0=(e.lo0&(native?0x83fffffeu:0x03fffffeu))|global;
    registers_.lo1=(e.lo1&(native?0x03fffffeu:0x83fffffeu))|global;
    ++indexed_reads_;return true;
}
bool EeTlb::matches(const Entry& e,u32 hi){
    const u32 tag_mask=0xffffe000u&~(e.mask&0x01ffe000u);
    return ((e.hi^hi)&tag_mask)==0 &&
        ((e.lo0&e.lo1&1u)!=0||((e.hi^hi)&0xffu)==0);
}
void EeTlb::probe(){
    // EntryHi contains VPN2 in bits 31:13 and ASID in bits 7:0.
    // Use each stored PageMask, never the staging PageMask. V/D/PFN/SPR
    // do not participate in a tag probe. `written` is diagnostic only.
    registers_.index=0x80000000u;
    for(unsigned i=0;i<entries_.size();++i){
        if(matches(entries_[i],registers_.hi)){
            // Multiple matches are architecturally indeterminate. The lab
            // selects the first slot deterministically, as PCSX2 does.
            registers_.index=i;break;
        }
    }
    ++probes_;
}
EeTlb::Translation EeTlb::translate(u32 address,Access access) const {
    return resolve(address,access,false);
}
EeTlb::Translation EeTlb::translate_native(u32 address,Access access) const {
    return resolve(address,access,true);
}
EeTlb::Translation EeTlb::resolve(u32 address,Access access,bool native) const {
    Translation result;
    if(access!=Access::Read&&access!=Access::Write&&access!=Access::Fetch){
        result.status=TranslationStatus::Unsupported;return result;
    }
    const u32 hi=(address&0xffffe000u)|(registers_.hi&0xffu);
    for(unsigned i=0;i<entries_.size();++i){
        const auto& e=entries_[i];
        // SPR uses one aligned 16 KiB window (PS2SDK kernelTLB[0]
        // and PCSX2 tlbs::VPN2). The low fourteen bits index its array.
        const bool spr=native&&(e.lo0&0x80000000u);
        const bool hit=spr?(((e.hi^address)&0xffffc000u)==0&&
            ((e.lo0&e.lo1&1u)||((e.hi^hi)&0xffu)==0)):matches(e,hi);
        if(!hit)continue;
        if(result.slot!=0xffffffffu){result.status=TranslationStatus::MultipleMatch;return result;}
        result.slot=i;
    }
    if(result.slot==0xffffffffu)return result;
    const auto& entry=entries_[result.slot];
    const u32 mask=entry.mask&0x01ffe000u;
    if(native&&(entry.lo0&0x80000000u)){
        // EE Core manual 5.2.5 / 6.4.3: mask=0, equal V/D in both
        // halves; PFN/cache fields ignored. Undefined layouts and instruction
        // fetch remain explicit Unsupported until independently qualified.
        if(mask||(entry.hi&0x2000u)||((entry.lo0^entry.lo1)&6u)||
           ((entry.lo0&6u)==4u)||access==Access::Fetch){
            result.status=TranslationStatus::Unsupported;return result;
        }
        result.page_size=0x4000;result.cache_mode=2;
        if(!(entry.lo0&2)){result.status=TranslationStatus::Invalid;return result;}
        if(access==Access::Write&&!(entry.lo0&4)){result.status=TranslationStatus::Modified;return result;}
        result.target=Target::Scratchpad;result.scratch_offset=address&0x3fffu;
        result.contiguous_bytes=0x4000-result.scratch_offset;
        result.status=TranslationStatus::Mapped;return result;
    }
    switch(mask){
    case 0:case 0x6000:case 0x1e000:case 0x7e000:
    case 0x1fe000:case 0x7fe000:case 0x1ffe000:break;
    default:result.status=TranslationStatus::Unsupported;return result;
    }
    // Scratchpad mappings use a separate fixed-size contract, not ordinary
    // PFN pages. Do not silently route SPR entries into physical RAM.
    if(entry.lo0&0x80000000u){result.status=TranslationStatus::Unsupported;return result;}
    result.page_size=(mask+0x2000u)/2;
    result.odd=(address&result.page_size)!=0;
    const u32 lo=result.odd?entry.lo1:entry.lo0;
    result.cache_mode=(lo>>3)&7;
    if(!(lo&2)){result.status=TranslationStatus::Invalid;return result;}
    if(access==Access::Write&&!(lo&4)){result.status=TranslationStatus::Modified;return result;}
    const u32 offset=address&(result.page_size-1);
    result.physical=(((lo>>6)&0xfffffu)<<12)&~(result.page_size-1);
    result.physical|=offset;
    result.contiguous_bytes=result.page_size-offset;
    result.status=TranslationStatus::Mapped;return result;
}
} // namespace vitasx2

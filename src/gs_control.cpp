// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gs_control.hpp"
namespace vitasx2 {
bool GsControl::mapped(u32 address,std::size_t bytes) {
    const u32 a=Cpu::canonical_address(address);
    return (bytes==4||bytes==8)&&(a==csr_address||a==imr_address);
}
bool GsControl::read(u32 address,unsigned bytes,u64& value) const {
    if(!mapped(address,bytes))return false;
    // PCSX2 gsRead32/64: privileged addresses other than SIGLBLID mirror CSR.
    value=initial_csr;return true;
}
bool GsControl::write(u32 address,unsigned bytes,u64 value) {
    if(!mapped(address,bytes))return false;
    if(Cpu::canonical_address(address)==imr_address)imr_=(u32(value)&0x1f00)|0x6000;
    else if(value&reset_command){imr_=0x7f00;++soft_resets_;}
    // CSR commands are never retained. No pending events or queued FIFO work
    // exist in this synchronous profile, so W1C and FLUSH are idempotent.
    ++writes_;return true;
}
bool GsControl::get_imr(u64& result){
    if(!kernel_imr_enabled())return false;
    result=imr_;++imr_gets_;return true;
}
bool GsControl::put_imr(u64 value,u64& previous){
    if(!kernel_imr_enabled())return false;
    const u32 old=imr_;
    if(!write(imr_address,8,value))return false;
    previous=old;++imr_puts_;return true;
}
void GsControl::reset(){imr_=0x7f00;writes_=soft_resets_=imr_gets_=imr_puts_=0;}
} // namespace vitasx2

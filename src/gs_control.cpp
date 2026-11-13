// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gs_control.hpp"
namespace vitasx2 {
namespace {
int timing_register(u32 address){
    const u32 a=Cpu::canonical_address(address);
    return a>=0x12000010u&&a<=0x12000060u&&!(a&15)?int((a-0x12000010u)/16):-1;
}
int display_register(u32 address){
    switch(Cpu::canonical_address(address)){
    case 0x12000000:return 0;
    case 0x12000070:return 1;case 0x12000080:return 2;
    case 0x12000090:return 3;case 0x120000a0:return 4;
    case 0x120000e0:return 5;default:return -1;
    }
}
}
bool GsControl::mapped_register(u32 address,std::size_t bytes) const {
    return mapped(address,bytes)||((bytes==4||bytes==8)&&
        ((kernel_crt_enabled()&&timing_register(address)>=0)||(display_enabled()&&display_register(address)>=0)));
}

bool GsControl::mapped(u32 address,std::size_t bytes) {
    const u32 a=Cpu::canonical_address(address);
    return (bytes==4||bytes==8)&&(a==csr_address||a==imr_address);
}
bool GsControl::read(u32 address,unsigned bytes,u64& value) const {
    if(!mapped_register(address,bytes))return false;
    // PCSX2 gsRead32/64: privileged addresses other than SIGLBLID mirror CSR.
    value=initial_csr;return true;
}
bool GsControl::write(u32 address,unsigned bytes,u64 value) {
    if(!mapped_register(address,bytes))return false;
    const int display=display_register(address);
    if(display_enabled()&&display>=0){
        auto& target=display_.registers[unsigned(display)];
        target=bytes==8?value:(target&0xffffffff00000000ULL)|u32(value);
        ++display_writes_;return true;
    }
    const int reg=timing_register(address);
    if(kernel_crt_enabled()&&reg>=0){
        auto& target=crt_.registers[unsigned(reg)];
        target=bytes==8?value:(target&0xffffffff00000000ULL)|u32(value);
        crt_.configured=false;++crt_writes_;return true;
    }
    if(Cpu::canonical_address(address)==imr_address)imr_=(u32(value)&0x1f00)|0x6000;
    else if(value&reset_command){imr_=0x7f00;crt_={};display_={};++soft_resets_;}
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
bool GsControl::set_crt(u32 interlace,u32 mode,u32 field,bool component){
    if(!kernel_crt_enabled()||interlace>1||(mode!=2&&mode!=3)||field>1)return false;
    // Published PS2 Linux TV timing rows. Commit only the settled state;
    // PLL settling, DVE hardware and scanout clocks are outside this profile.
    CrtState next{};next.configured=true;next.interlace=interlace;
    next.mode=mode;next.field=field;next.component=component;
    next.registers[0]=(mode==2?0x0000000740804504ULL:0x0000000740806504ULL)|(u64(component)<<25);
    next.registers[1]=interlace|(u64(field)<<1);
    next.registers[2]=8;
    next.registers[3]=mode==2?0x0007f5b61f06f040ULL:0x0007f5c21fc83030ULL;
    next.registers[4]=mode==2?0x000000000033a4d8ULL:0x00000000003484bcULL;
    next.registers[5]=mode==2?(interlace?0x00c7800601a01801ULL:0x00c7800601a01802ULL)
                                   :(interlace?0x00a9000502101401ULL:0x00a9000502101404ULL);
    crt_=next;++crt_sets_;return true;
}
void GsControl::reset(){
    imr_=0x7f00;writes_=soft_resets_=imr_gets_=imr_puts_=0;
    crt_={};crt_sets_=crt_writes_=0;
    display_={};display_writes_=0;
}
} // namespace vitasx2

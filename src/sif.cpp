// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sif.hpp"

namespace vitasx2 {
int SifRegisters::index(u32 address,u32 base) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    if(address<base || address>base+0x30 || ((address-base)&15))return -1;
    return int((address-base)>>4);
}
bool SifRegisters::ee_mapped(u32 address,std::size_t bytes){return bytes==4 && index(address,ee_base)>=0;}
bool SifRegisters::ee_writable_mapped(u32 address,std::size_t bytes){return ee_mapped(address,bytes) && index(address,ee_base)!=1;}
bool SifRegisters::iop_mapped(u32 address,std::size_t bytes){return bytes==4 && index(address,iop_base)>=0;}
bool SifRegisters::read_ee(u32 address,unsigned bytes,u32& value) const {
    if(!ee_mapped(address,bytes))return false;
    switch(index(address,ee_base)) {
    case 0:value=mscom_;break;case 1:value=smcom_;break;
    case 2:value=msflg_;break;case 3:value=smflg_;break;
    }
    return true;
}
bool SifRegisters::read_iop(u32 address,unsigned bytes,u32& value) const {
    if(!iop_mapped(address,bytes))return false;
    return read_ee(ee_base+u32(index(address,iop_base))*16,bytes,value);
}
bool SifRegisters::write_ee(u32 address,unsigned bytes,u32 value) {
    if(!ee_mapped(address,bytes))return false;
    switch(index(address,ee_base)) {
    case 0:mscom_=value;break;
    // EE stores to the IOP-owned SMCOM are outside this selected subset.
    case 1:return false;
    case 2:msflg_|=value;break;
    case 3:smflg_&=~value;break;
    }
    return true;
}
bool SifRegisters::write_iop(u32 address,unsigned bytes,u32 value) {
    if(!iop_mapped(address,bytes))return false;
    switch(index(address,iop_base)) {
    case 0:break; // Selected upstream word behavior: IOP MSCOM writes are ignored.
    case 1:smcom_=value;break;
    case 2:msflg_&=~value;break;
    case 3:smflg_|=value;break;
    }
    return true;
}
} // namespace vitasx2

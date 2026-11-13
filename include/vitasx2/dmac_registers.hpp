// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
namespace vitasx2 {
// Shared selected DMAC control/status. The legacy GIF-only profile retains its
// original command subset; the bootstrap profile also exposes channel5/masks.
class DmacRegisters {
public:
    explicit DmacRegisters(bool sif0=false):sif0_(sif0){}
    void reset(){control_=status_=0;}
    bool has_sif0() const {return sif0_;}
    u32 control() const {return control_;}
    u32 status() const {return status_;}
    u32 pending() const {return sif0_&&control_==1?(status_&(status_>>16)&0x24u):0;}
    bool write_control(u32 value){if(value>1)return false;control_=value;return true;}
    bool write_status(u32 value){
        const u32 flags=sif0_?0x24u:4u,masks=sif0_?0x00240000u:0u;
        if(value&~(flags|masks))return false;
        status_=(status_&~(value&flags))^(value&masks);return true;
    }
    void complete_gif(){status_|=4;}
    void complete_sif0(){if(sif0_)status_|=0x20;}
private:
    const bool sif0_;
    u32 control_=0,status_=0;
};
} // namespace vitasx2

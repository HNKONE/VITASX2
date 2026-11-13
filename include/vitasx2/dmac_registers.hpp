// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
namespace vitasx2 {
// Shared selected DMAC control/status. The legacy GIF-only profile retains its
// original command subset; the bootstrap profile also exposes channel5/masks.
class DmacRegisters {
public:
    explicit DmacRegisters(bool sif0=false):sif0_(sif0){}
    void reset(){control_=status_=0;initialization_writes_=0;}
    // Selected SDK initialization slots; only zero configuration is supported. No interleave, priority arbitration,
    // MFIFO or scratchpad GIF DMA is implied by accepting their zero writes.
    static constexpr u32 gif_unused_address=0x1000a080,pcr_address=0x1000e020,
        sqwc_address=0x1000e030,rbsr_address=0x1000e040,rbor_address=0x1000e050;
    bool initialization_mapped(u32 address,std::size_t bytes) const {
        if(!sif0_||bytes!=4)return false;
        address=physical(address);
        return address==gif_unused_address||address==pcr_address||address==sqwc_address||address==rbsr_address||address==rbor_address;
    }
    bool read_initialization(u32 address,unsigned bytes,u32& value) const {
        if(!initialization_mapped(address,bytes))return false;
        value=0;return true;
    }
    bool write_initialization(u32 address,unsigned bytes,u32 value){
        if(!initialization_mapped(address,bytes)||value)return false;
        ++initialization_writes_;return true;
    }
    u64 initialization_writes() const {return initialization_writes_;}
    bool has_sif0() const {return sif0_;}
    u32 control() const {return control_;}
    u32 status() const {return status_;}
    u32 pending() const {return sif0_&&control_==1?(status_&(status_>>16)&0x24u):0;}
    bool write_control(u32 value){if(value>1)return false;control_=value;return true;}
    bool write_status(u32 value){
        // SDK bulk resets acknowledge all lower-half flags, including inactive
        // channels/reserved positions. Only GIF/SIF0 can generate flags here;
        // unsupported upper-half interrupt-mask commands still reject.
        const u32 flags=sif0_?0xffffu:4u,masks=sif0_?0x00240000u:0u;
        if(value&~(flags|masks))return false;
        status_=(status_&~(value&flags))^(value&masks);return true;
    }
    void complete_gif(){status_|=4;}
    void complete_sif0(){if(sif0_)status_|=0x20;}
private:
    static u32 physical(u32 a){return a>=0x80000000u&&a<0xc0000000u?a&0x1fffffffu:a;}
    const bool sif0_;
    u32 control_=0,status_=0;
    u64 initialization_writes_=0;
};
} // namespace vitasx2

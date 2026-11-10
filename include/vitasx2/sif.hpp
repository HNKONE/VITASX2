// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
// Four shared word registers only. No CTRL, DMA, IRQ generation or RPC/HLE.
class SifRegisters {
public:
    static constexpr u32 ee_base=0x1000f200,iop_base=0x1d000000;
    void reset(){mscom_=smcom_=msflg_=smflg_=0;}
    static bool ee_mapped(u32 address,std::size_t bytes);
    static bool ee_writable_mapped(u32 address,std::size_t bytes);
    static bool iop_mapped(u32 address,std::size_t bytes);
    bool read_ee(u32 address,unsigned bytes,u32& value) const;
    bool read_iop(u32 address,unsigned bytes,u32& value) const;
    bool write_ee(u32 address,unsigned bytes,u32 value);
    bool write_iop(u32 address,unsigned bytes,u32 value);
    u32 mscom() const {return mscom_;}
    u32 smcom() const {return smcom_;}
    u32 msflg() const {return msflg_;}
    u32 smflg() const {return smflg_;}
private:
    static int index(u32 address,u32 base);
    u32 mscom_=0,smcom_=0,msflg_=0,smflg_=0;
};
} // namespace vitasx2

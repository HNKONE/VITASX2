// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
// Shared mailbox/CTRL words and one queued EE-to-IOP SBUS notification.
// No DMA, FIFO, PS1 reset mode or RPC/HLE.
class SifRegisters {
public:
    static constexpr u32 ee_base=0x1000f200,iop_base=0x1d000000;
    static constexpr u32 request_iop=1u<<18,ps1_reset=1u<<19;
    void reset(){mscom_=smcom_=msflg_=smflg_=control_=0;iop_request_=false;}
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
    u32 control() const {return control_;}
    bool iop_request_pending() const {return iop_request_;}
    bool take_iop_request(){const bool pending=iop_request_;iop_request_=false;return pending;}
private:
    static int index(u32 address,u32 base);
    u32 mscom_=0,smcom_=0,msflg_=0,smflg_=0,control_=0;
    bool iop_request_=false;
};
} // namespace vitasx2

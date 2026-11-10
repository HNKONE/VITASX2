// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
// Synchronous, transactional normal-mode lab profile; no DMAC scheduler/IRQ.
class GifDma {
public:
    static constexpr u32 chcr_address=0x1000a000,madr_address=0x1000a010,qwc_address=0x1000a020;
    static constexpr u32 ctrl_address=0x1000e000,stat_address=0x1000e010,max_qwc=1024;
    static bool mapped(u32 address,std::size_t count);
    bool read(u32 address,unsigned bytes,u32& value) const;
    bool write(u32 address,unsigned bytes,u32 value,Cpu& cpu);
    void reset(){ctrl_=stat_=chcr_=madr_=qwc_=0;transfers_=qwords_=0;}
    u32 control() const{return ctrl_;} u32 status() const{return stat_;}
    u32 chcr() const{return chcr_;} u32 madr() const{return madr_;} u32 qwc() const{return qwc_;}
    u64 transfers() const{return transfers_;} u64 qwords() const{return qwords_;}
private:
    static u32 physical(u32 address);
    u32 ctrl_=0,stat_=0,chcr_=0,madr_=0,qwc_=0;
    u64 transfers_=0,qwords_=0;
};
} // namespace vitasx2

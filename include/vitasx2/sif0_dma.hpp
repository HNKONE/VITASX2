// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/dmac_registers.hpp"
#include <vector>
namespace vitasx2 {
// Bounded whole-packet IOP->EE receive seam. No fabricated source/FIFO data,
// IOP DMA9 execution or stall control. Completion uses the shared selected
// DMAC status/interrupt route; bootstrap guest callbacks are explicit HLE.
class Sif0Dma {
public:
    struct Qword {u64 low=0,high=0;};
    static constexpr u32 chcr_address=0x1000c000,madr_address=0x1000c010,qwc_address=0x1000c020;
    static constexpr unsigned max_qwc=1024,max_tags=64;
    explicit Sif0Dma(std::shared_ptr<DmacRegisters> dmac):dmac_(std::move(dmac)){}
    static bool mapped(u32 address,std::size_t bytes);
    bool read(u32 address,unsigned bytes,u32& value) const;
    bool write(u32 address,unsigned bytes,u32 value,const Cpu& cpu);
    bool receive(Cpu& cpu,const std::vector<Qword>& stream);
    void reset(){chcr_=madr_=qwc_=0;reads_=writes_=starts_=stops_=packets_=tags_=qwords_=0;}
    const std::shared_ptr<DmacRegisters>& dmac() const {return dmac_;}
    u32 chcr() const {return chcr_;} u32 madr() const {return madr_;} u32 qwc() const {return qwc_;}
    bool armed() const {return (chcr_&0x100)!=0;}
    u64 reads() const {return reads_;} u64 writes() const {return writes_;}
    u64 starts() const {return starts_;} u64 stops() const {return stops_;}
    u64 packets() const {return packets_;} u64 tags() const {return tags_;} u64 qwords() const {return qwords_;}
private:
    static u32 physical(u32 address){return address>=0x80000000u&&address<0xc0000000u?address&0x1fffffffu:address;}
    std::shared_ptr<DmacRegisters> dmac_;
    u32 chcr_=0,madr_=0,qwc_=0;
    mutable u64 reads_=0;
    u64 writes_=0,starts_=0,stops_=0,packets_=0,tags_=0,qwords_=0;
};
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include "vitasx2/dmac_registers.hpp"

namespace vitasx2 {
// Synchronous, transactional normal/selected-chain lab; no DMAC scheduler/IRQ.
class GifDma {
public:
    explicit GifDma(std::shared_ptr<DmacRegisters> dmac=std::make_shared<DmacRegisters>()):dmac_(dmac?std::move(dmac):std::make_shared<DmacRegisters>()){}
    const std::shared_ptr<DmacRegisters>& dmac() const {return dmac_;}
    static constexpr u32 chcr_address=0x1000a000,madr_address=0x1000a010,qwc_address=0x1000a020,tadr_address=0x1000a030;
    static constexpr u32 asr0_address=0x1000a040,asr1_address=0x1000a050;
    static constexpr u32 ctrl_address=0x1000e000,stat_address=0x1000e010,max_qwc=1024;
    static constexpr unsigned max_tags=64;
    static bool mapped(u32 address,std::size_t count);
    bool mapped_register(u32 address,std::size_t count) const {return mapped(address,count)||dmac_->initialization_mapped(address,count);}
    bool read(u32 address,unsigned bytes,u32& value) const;
    bool write(u32 address,unsigned bytes,u32 value,Cpu& cpu);
    void reset(){dmac_->reset();chcr_=madr_=qwc_=tadr_=asr0_=asr1_=peak_depth_=0;transfers_=qwords_=chains_=tags_=0;}
    u32 control() const{return dmac_->control();} u32 status() const{return dmac_->status();}
    u32 chcr() const{return chcr_;} u32 madr() const{return madr_;} u32 qwc() const{return qwc_;}
    u64 transfers() const{return transfers_;} u64 qwords() const{return qwords_;}
    u32 tadr() const{return tadr_;} u64 chains() const{return chains_;} u64 tags() const{return tags_;}
    u32 asr0() const{return asr0_;} u32 asr1() const{return asr1_;}
    unsigned stack_depth() const{return (chcr_>>4)&3;} unsigned peak_depth() const{return peak_depth_;}
private:
    static u32 physical(u32 address);
    std::shared_ptr<DmacRegisters> dmac_;
    u32 chcr_=0,madr_=0,qwc_=0,tadr_=0;
    u32 asr0_=0,asr1_=0,peak_depth_=0;
    u64 transfers_=0,qwords_=0,chains_=0,tags_=0;
};
} // namespace vitasx2

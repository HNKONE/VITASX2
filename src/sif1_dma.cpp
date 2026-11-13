// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sif1_dma.hpp"
#include "vitasx2/iop.hpp"
#include "vitasx2/sif.hpp"
#include <new>
namespace vitasx2 {
bool Sif1Dma::attached(const Cpu& ee) const {return bridge_&&ee.sif()==bridge_&&ee.sif1_dma().get()==this;}
Sif1Dma::Summary Sif1Dma::summary(unsigned index) const {return index<size_?batches_[(head_+index)%capacity].info:Summary{};}
const Sif1Dma::Transfer* Sif1Dma::transfer(unsigned batch,unsigned index) const {
    if(batch>=size_)return nullptr;
    const auto& b=batches_[(head_+batch)%capacity];return index<b.info.transfers?&b.transfers[index]:nullptr;
}
bool Sif1Dma::submit(const Cpu& ee,u32 descriptors,u32 count,u32& handle){
    if(!attached(ee)||!descriptors||(descriptors&3)||!count||count>max_transfers||!ee.main_ram_mapped(descriptors,std::size_t(count)*16))return false;
    Batch pending;
    for(unsigned n=0;n<count;++n){
        u64 values[4]{};for(unsigned k=0;k<4;++k)if(!ee.read(descriptors+n*16+k*4,4,values[k]))return false;
        auto& t=pending.transfers[n];t.source=u32(values[0]);t.destination=u32(values[1]);t.size=u32(values[2]);t.attributes=u32(values[3]);
        // EE sources use CPU RAM aliases; IOP destinations are physical words.
        // Selected ERT is only a final descriptor. INT_O remains receipt metadata;
        // INT_I and unsupported flags require native interrupt/tag integration.
        if((t.source&15)||(t.destination&3)||!t.size||t.size>max_bytes||(t.attributes&~0x44u)
            ||((t.attributes&0x40u)&&n+1!=count))return false;
        t.bytes=(t.size+15)&~15u;
        if(t.destination>=IopCpu::ram_size||t.bytes>IopCpu::ram_size-t.destination
            ||!ee.main_ram_mapped(t.source,t.bytes)||t.bytes>max_bytes-pending.info.payload_bytes)return false;
        pending.info.logical_bytes+=t.size;pending.info.payload_bytes+=t.bytes;
    }
    if(size_==capacity||next_id_>0x7fffffffu){handle=0;return true;}
    pending.payload.reset(new(std::nothrow) u8[pending.info.payload_bytes]);
    if(!pending.payload){handle=0;return true;}
    unsigned at=0;u32 hash=2166136261u;
    for(unsigned n=0;n<count;++n){const auto& t=pending.transfers[n];
        for(unsigned k=0;k<t.bytes;++k){u64 v=0;if(!ee.read(t.source+k,1,v))return false;pending.payload[at++]=u8(v);hash=(hash^u8(v))*16777619u;}
    }
    pending.info.id=next_id_;pending.info.transfers=count;pending.info.hash=hash;
    const u32 bytes=pending.info.payload_bytes;
    batches_[(head_+size_)%capacity]=std::move(pending);++size_;handle=next_id_++;
    ++submissions_;submitted_bytes_+=bytes;return true;
}
s32 Sif1Dma::status(u32 handle){
    ++status_queries_;for(unsigned n=0;n<size_;++n)if(summary(n).id==handle)return 1;
    return -1; // Completed or unknown handle, as in the selected SDK polling ABI.
}
bool Sif1Dma::receive(const Cpu& ee,IopCpu& iop,Receipt& receipt){
    if(!attached(ee)||!size_||iop.sif()!=bridge_||iop.sif1_dma().get()!=this)return false;
    auto& b=batches_[head_];
    for(unsigned n=0;n<b.info.transfers;++n){const auto& t=b.transfers[n];if(!iop.main_ram_mapped(t.destination,t.bytes))return false;}
    Receipt result{b.info.id,b.info.transfers,b.info.payload_bytes,0};unsigned at=0;
    // Complete spans are direct IOP RAM. No fallible operation or allocation
    // remains; overlapping destinations commit in descriptor order.
    for(unsigned n=0;n<b.info.transfers;++n){const auto& t=b.transfers[n];
        iop.copy_to_ram(t.destination,b.payload.get()+at,t.bytes);at+=t.bytes;
        if(t.attributes&4)++result.interrupt_requests;
    }
    delivered_bytes_+=b.info.payload_bytes;last_completed_=b.info.id;++completions_;
    b=Batch{};head_=(head_+1)%capacity;--size_;receipt=result;return true;
}
} // namespace vitasx2

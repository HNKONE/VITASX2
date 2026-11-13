// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
namespace vitasx2 {
class IopCpu;
// Explicit bounded EE->IOP packet seam, not a native DMA6/DMA10/FIFO scheduler.
class Sif1Dma {
public:
    static constexpr unsigned capacity=8,max_transfers=16,max_bytes=16384;
    struct Transfer {u32 source=0,destination=0,size=0,bytes=0,attributes=0;};
    struct Summary {u32 id=0,transfers=0,logical_bytes=0,payload_bytes=0,hash=0;};
    struct Receipt {u32 id=0,transfers=0,payload_bytes=0,interrupt_requests=0;};
    explicit Sif1Dma(std::shared_ptr<SifRegisters> bridge):bridge_(std::move(bridge)){}
    bool attached(const Cpu& ee) const;
    // Valid request returns a positive handle, or zero for bounded backpressure.
    // False means outside the selected descriptor/ownership profile, no effects.
    bool submit(const Cpu& ee,u32 descriptors,u32 count,u32& handle);
    s32 status(u32 handle);
    // Whole-batch explicit consumer; both CPUs must own this exact transport/bus.
    bool receive(const Cpu& ee,IopCpu& iop,Receipt& receipt);
    Summary summary(unsigned index) const;
    const Transfer* transfer(unsigned batch,unsigned index) const;
    unsigned queued() const {return size_;}
    u32 next_id() const {return next_id_;}
    u32 last_completed() const {return last_completed_;}
    u64 submissions() const {return submissions_;}
    u64 completions() const {return completions_;}
    u64 submitted_bytes() const {return submitted_bytes_;}
    u64 delivered_bytes() const {return delivered_bytes_;}
    u64 status_queries() const {return status_queries_;}
private:
    struct Batch {Summary info{};std::array<Transfer,max_transfers> transfers{};std::unique_ptr<u8[]> payload;};
    std::shared_ptr<SifRegisters> bridge_;
    std::array<Batch,capacity> batches_{};
    unsigned head_=0,size_=0;
    u32 next_id_=1,last_completed_=0;
    u64 submissions_=0,completions_=0,submitted_bytes_=0,delivered_bytes_=0,status_queries_=0;
};
} // namespace vitasx2

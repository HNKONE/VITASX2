// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
namespace vitasx2 {
// Selected ungated BUSCLK counters. The caller supplies EE cycles explicitly.
class EeTimers {
public:
    struct Counter {u16 count=0,mode=0,target=0xffff;};
    static constexpr u32 base=0x10000000;
    static bool mapped(u32 address,std::size_t bytes);
    bool read(u32 address,unsigned bytes,u32& value) const;
    bool write(u32 address,unsigned bytes,u32 value);
    // O(4), including large deltas. Returns newly asserted INTC bits 9..12.
    u32 advance(u64 ee_cycles);
    // Pure prediction: positive EE-cycle distance to first unlatched enabled
    // IRQ, with ties preserved in the result. Zero leaves distance untouched.
    u32 next_irq(u32 enabled_intc,u64& distance) const;
    const std::array<Counter,4>& counters() const {return counters_;}
    u64 cycles() const {return cycles_;}
    u64 reads() const {return reads_;}
    u64 writes() const {return writes_;}
    u64 irq_events() const {return irq_events_;}
private:
    static bool decode(u32 address,std::size_t bytes,unsigned& index,unsigned& reg);
    std::array<Counter,4> counters_{};
    u64 cycles_=0,writes_=0,irq_events_=0;
    mutable u64 reads_=0;
};
} // namespace vitasx2

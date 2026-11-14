// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
namespace vitasx2 {
// Explicit descriptor/probe lab. No bus translation, refill, Random or TLBWR.
class EeTlb {
public:
    struct Entry {u32 mask=0,hi=0,lo0=0,lo1=0;bool written=false;};
    struct Registers {u32 index=0,mask=0,hi=0,lo0=0,lo1=0,wired=0;};
    bool read(unsigned reg,u32& value);
    bool write(unsigned reg,u32 value);
    bool write_indexed();
    bool read_indexed();
    void probe();
    const Registers& registers() const {return registers_;}
    const std::array<Entry,48>& entries() const {return entries_;}
    u64 reads() const {return reads_;}
    u64 writes() const {return writes_;}
    u64 indexed_reads() const {return indexed_reads_;}
    u64 indexed_writes() const {return indexed_writes_;}
    u64 probes() const {return probes_;}
private:
    u32* selected(unsigned reg);
    Registers registers_{};
    std::array<Entry,48> entries_{};
    u64 reads_=0,writes_=0,indexed_reads_=0,indexed_writes_=0,probes_=0;
};
} // namespace vitasx2

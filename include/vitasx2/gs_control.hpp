// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
namespace vitasx2 {
// Explicit, untimed CSR/IMR initialization profile. No GS event producer.
class GsControl {
public:
    static constexpr u32 csr_address=0x12001000, imr_address=0x12001010;
    static constexpr u32 reset_command=0x200, initial_csr=0x551b4000;
    static bool mapped(u32 address,std::size_t bytes);
    bool read(u32 address,unsigned bytes,u64& value) const;
    bool write(u32 address,unsigned bytes,u64 value);
    void reset();
    u32 csr() const {return initial_csr;}
    u32 imr() const {return imr_;} // Observer; MMIO reads mirror CSR.
    u64 writes() const {return writes_;}
    u64 soft_resets() const {return soft_resets_;}
private:
    u32 imr_=0x7f00;
    u64 writes_=0,soft_resets_=0;
};
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
namespace vitasx2 {
// Explicit, untimed CSR/IMR initialization profile. No GS event producer.
class GsControl {
public:
    enum class Profile { Registers, KernelImr };
    explicit GsControl(Profile profile=Profile::Registers):profile_(profile){}
    static constexpr u32 csr_address=0x12001000, imr_address=0x12001010;
    static constexpr u32 reset_command=0x200, initial_csr=0x551b4000;
    static bool mapped(u32 address,std::size_t bytes);
    bool read(u32 address,unsigned bytes,u64& value) const;
    bool write(u32 address,unsigned bytes,u64 value);
    void reset();
    bool kernel_imr_enabled() const {return profile_==Profile::KernelImr;}
    // Explicit kernel ABI: get retained mask; put returns the previous mask.
    bool get_imr(u64& result);
    bool put_imr(u64 value,u64& previous);
    u64 imr_gets() const {return imr_gets_;}
    u64 imr_puts() const {return imr_puts_;}
    u32 csr() const {return initial_csr;}
    u32 imr() const {return imr_;} // Observer; MMIO reads mirror CSR.
    u64 writes() const {return writes_;}
    u64 soft_resets() const {return soft_resets_;}
private:
    const Profile profile_;
    u32 imr_=0x7f00;
    u64 writes_=0,soft_resets_=0;
    u64 imr_gets_=0,imr_puts_=0;
};
} // namespace vitasx2

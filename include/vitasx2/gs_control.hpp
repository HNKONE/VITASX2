// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
namespace vitasx2 {
// Explicit, untimed CSR/IMR initialization profile. No GS event producer.
class GsControl {
public:
    enum class Profile { Registers, KernelImr, KernelCrt, KernelDisplay };
    struct DisplayState {
        // PMODE, DISPFB1, DISPLAY1, DISPFB2, DISPLAY2, BGCOLOR.
        // Raw bus values; retaining a value does not start scanout.
        std::array<u64,6> registers{};
    };
    struct CrtState {
        bool configured=false;
        u32 interlace=0,mode=0,field=0,component=0;
        // SMODE1, SMODE2, SRFSH, SYNCH1, SYNCH2, SYNCV.
        std::array<u64,6> registers{};
    };
    explicit GsControl(Profile profile=Profile::Registers):profile_(profile){}
    static constexpr u32 csr_address=0x12001000, imr_address=0x12001010;
    static constexpr u32 reset_command=0x200, initial_csr=0x551b4000;
    // Legacy CSR/IMR bases; the instance adds its selected timing/display banks.
    static bool mapped(u32 address,std::size_t bytes);
    bool mapped_register(u32 address,std::size_t bytes) const;
    bool read(u32 address,unsigned bytes,u64& value) const;
    bool write(u32 address,unsigned bytes,u64 value);
    void reset();
    bool kernel_imr_enabled() const {return profile_==Profile::KernelImr||kernel_crt_enabled();}
    bool kernel_crt_enabled() const {return profile_==Profile::KernelCrt||display_enabled();}
    bool display_enabled() const {return profile_==Profile::KernelDisplay;}
    const DisplayState& display() const {return display_;}
    u64 display_writes() const {return display_writes_;}
    bool set_crt(u32 interlace,u32 mode,u32 field,bool component);
    const CrtState& crt() const {return crt_;}
    u64 crt_sets() const {return crt_sets_;}
    u64 crt_writes() const {return crt_writes_;}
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
    CrtState crt_{};
    u64 crt_sets_=0,crt_writes_=0;
    DisplayState display_{};
    u64 display_writes_=0;
};
} // namespace vitasx2

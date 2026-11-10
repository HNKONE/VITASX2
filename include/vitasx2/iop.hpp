// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
struct IopCp0State {
    u32 status=0, cause=0, epc=0, bad_vaddr=0;
};

// Independent RAM-only IOP lab with selected CP0/exception operations.
// No IRQ, BIOS, devices, cache behavior or EE scheduling yet.
class IopCpu {
public:
    static constexpr u32 ram_size=2u*1024u*1024u,window_size=8u*1024u*1024u;
    static constexpr u32 lab_entry=0x00010000;
    static constexpr u32 status_bev=1u<<22, prid=0x1f;
    IopCpu();
    bool ready() const {return bool(ram_);}
    void reset(u32 entry=lab_entry);
    bool mapped(u32 address,std::size_t count) const;
    bool read(u32 address,unsigned bytes,u32& value) const;
    bool write(u32 address,unsigned bytes,u32 value);
    bool step();
    Stop run(u64 budget);
    u32 r[32]{},hi=0,lo=0,pc=lab_entry,next_pc=lab_entry+4,code=0,fault_pc=0,fault_address=0;
    u64 instructions=0;
    IopCp0State cp0{};
    ExceptionState exception{};
    ExceptionMode exception_mode=ExceptionMode::Stop;
    u64 exception_count=0;
    bool delay_slot=false,fault_delay=false;
    Stop stop=Stop::Running;
private:
    static bool physical(u32 address,std::size_t count,u32& offset);
    void fail(Stop reason,u32 at,u32 address=0);
    void raise(unsigned exception_code,u32 at,u32 address=0,Stop reason=Stop::Exception);
    bool instruction_in_delay_=false;
    std::unique_ptr<u8[]> ram_;
};
} // namespace vitasx2

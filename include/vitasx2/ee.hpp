// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace vitasx2 {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;

union alignas(16) Gpr {
    u64 UD[2];
    s64 SD[2];
    u32 UL[4];
    s32 SL[4];
    u16 US[8];
    u8 UC[16];
};
static_assert(sizeof(Gpr) == 16, "EE registers must preserve all 128 bits");

enum class Stop { Running, Break, Unsupported, AddressError, Budget, Cancelled };
const char* stop_name(Stop reason);

// Single EE CPU only. No BIOS, IOP, VU, GS, devices, TLB or PS2 timing yet.
class Cpu {
public:
    static constexpr u32 ram_size = 32u * 1024u * 1024u;
    Cpu();
    bool ready() const { return static_cast<bool>(ram_); }
    void reset(u32 entry = 0x00100000);
    bool read(u32 address, unsigned bytes, u64& value) const;
    bool write(u32 address, unsigned bytes, u64 value);
    bool copy_to_ram(u32 address, const u8* bytes, std::size_t count);
    bool zero_ram(u32 address, std::size_t count);
    bool mapped(u32 address, std::size_t count) const;
    bool step();
    Stop run(u64 budget);

    struct { Gpr r[32]; } GPR{};
    Gpr HI{}, LO{};
    u32 sa = 0;
    u32 code = 0;
    u32 pc = 0;
    u32 next_pc = 0;
    u32 fault_pc = 0;
    u32 fault_address = 0;
    u64 instructions = 0;
    bool delay_slot = false;
    Stop stop = Stop::Running;

private:
    static bool physical(u32 address, std::size_t count, u32& offset);
    bool memory_instruction(unsigned opcode, u32 instruction_pc);
    void fail(Stop reason, u32 instruction_pc, u32 address = 0);
    std::unique_ptr<u8[]> ram_;
};
} // namespace vitasx2

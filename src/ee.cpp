// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee.hpp"

#include <cstring>
#include <new>

namespace vitasx2 {
namespace ops {
#define _Rs_ ((cpuRegs.code >> 21) & 31)
#define _Rt_ ((cpuRegs.code >> 16) & 31)
#define _Rd_ ((cpuRegs.code >> 11) & 31)
#define _Sa_ ((cpuRegs.code >> 6) & 31)
#define _Imm_ (s16(cpuRegs.code))
#define _ImmU_ (cpuRegs.code & 0xffff)
#include "ee_integer_ops.inc"
#undef _Rs_
#undef _Rt_
#undef _Rd_
#undef _Sa_
#undef _Imm_
#undef _ImmU_
} // namespace ops

const char* stop_name(Stop reason) {
    switch (reason) {
    case Stop::Running: return "RUNNING";
    case Stop::Break: return "BREAK";
    case Stop::Unsupported: return "UNSUPPORTED";
    case Stop::AddressError: return "ADDRESS ERROR";
    case Stop::Budget: return "INSTRUCTION LIMIT";
    case Stop::Cancelled: return "CANCELLED";
    }
    return "UNKNOWN";
}

Cpu::Cpu() : ram_(new (std::nothrow) u8[ram_size]) { reset(); }

void Cpu::reset(u32 entry) {
    std::memset(&GPR, 0, sizeof(GPR));
    std::memset(&HI, 0, sizeof(HI));
    std::memset(&LO, 0, sizeof(LO));
    if (ram_) std::memset(ram_.get(), 0, ram_size);
    sa = code = fault_pc = fault_address = 0;
    instructions = 0;
    pc = entry;
    next_pc = entry + 4;
    delay_slot = false;
    stop = Stop::Running;
}

bool Cpu::physical(u32 address, std::size_t count, u32& offset) {
    // Only main RAM and the unmapped KSEG0/KSEG1 aliases. No blanket masking
    // of MMIO/TLB addresses: unsupported devices must fail visibly.
    offset = address;
    if (address >= 0x80000000u && address < 0xc0000000u)
        offset &= 0x1fffffffu;
    return offset < ram_size && count <= ram_size - offset;
}

bool Cpu::mapped(u32 address, std::size_t count) const {
    u32 offset;
    return ram_ && physical(address, count, offset);
}

bool Cpu::read(u32 address, unsigned bytes, u64& value) const {
    u32 offset;
    if (!ram_ || bytes == 0 || bytes > 8 || !physical(address, bytes, offset)) return false;
    value = 0;
    for (unsigned i = 0; i < bytes; ++i) value |= u64(ram_[offset + i]) << (8 * i);
    return true;
}

bool Cpu::write(u32 address, unsigned bytes, u64 value) {
    u32 offset;
    if (!ram_ || bytes == 0 || bytes > 8 || !physical(address, bytes, offset)) return false;
    for (unsigned i = 0; i < bytes; ++i) ram_[offset + i] = u8(value >> (8 * i));
    return true;
}

bool Cpu::copy_to_ram(u32 address, const u8* bytes, std::size_t count) {
    u32 offset;
    if (!ram_ || !physical(address, count, offset)) return false;
    if (count) std::memcpy(ram_.get() + offset, bytes, count);
    return true;
}

bool Cpu::zero_ram(u32 address, std::size_t count) {
    u32 offset;
    if (!ram_ || !physical(address, count, offset)) return false;
    std::memset(ram_.get() + offset, 0, count);
    return true;
}

void Cpu::fail(Stop reason, u32 instruction_pc, u32 address) {
    stop = reason;
    fault_pc = instruction_pc;
    fault_address = address;
}

bool Cpu::memory_instruction(unsigned op, u32 at) {
    const unsigned rs = (code >> 21) & 31, rt = (code >> 16) & 31;
    const u32 address = GPR.r[rs].UL[0] + u32(s32(s16(code)));
    unsigned width;
    bool store = false, sign = false;
    switch (op) {
    case 0x20: width = 1; sign = true; break; // LB
    case 0x24: width = 1; break;
    case 0x21: width = 2; sign = true; break;
    case 0x25: width = 2; break;
    case 0x23: width = 4; sign = true; break;
    case 0x27: width = 4; break;
    case 0x37: width = 8; break;
    case 0x28: width = 1; store = true; break;
    case 0x29: width = 2; store = true; break;
    case 0x2b: width = 4; store = true; break;
    case 0x3f: width = 8; store = true; break;
    default: fail(Stop::Unsupported, at); return false;
    }
    if ((address & (width - 1)) || !mapped(address, width)) {
        fail(Stop::AddressError, at, address);
        return false;
    }
    if (store) return write(address, width, GPR.r[rt].UD[0]);
    u64 value;
    if (!read(address, width, value)) { fail(Stop::AddressError, at, address); return false; }
    if (sign) {
        if (width == 1) value = u64(s64(s8(value)));
        else if (width == 2) value = u64(s64(s16(value)));
        else value = u64(s64(s32(value)));
    }
    if (rt) GPR.r[rt].UD[0] = value;
    return true;
}

bool Cpu::step() {
    if (stop != Stop::Running) return false;
    const u32 at = pc;
    u64 fetched;
    if ((at & 3) || !read(at, 4, fetched)) {
        fail(Stop::AddressError, at, at);
        return false;
    }
    code = u32(fetched);
    const unsigned op = code >> 26, rs = (code >> 21) & 31;
    const unsigned rt = (code >> 16) & 31, rd = (code >> 11) & 31;
    const unsigned fn = code & 63;
    const bool was_delay = delay_slot;
    const bool is_branch = (op == 1 && rt != 0x18 && rt != 0x19) || op == 2 || op == 3 || (op >= 4 && op <= 7)
        || (op >= 0x14 && op <= 0x17) || (op == 0 && (fn == 8 || fn == 9));
    if (was_delay && is_branch) {
        // Branches in delay slots are not implemented; do not silently guess.
        fail(Stop::Unsupported, at);
        return false;
    }
    pc = next_pc;
    next_pc += 4;
    delay_slot = false;
    ++instructions;

    auto branch = [&](bool taken, bool likely = false) {
        if (!taken && likely) { pc += 4; next_pc += 4; return; }
        delay_slot = true;
        if (taken) next_pc = at + 4 + u32(s32(s16(code)) * 4);
    };
    auto unsupported = [&] { fail(Stop::Unsupported, at); };
    if (op == 0) {
        switch (fn) {
        case 0x00: ops::SLL(*this); break;
        case 0x02: ops::SRL(*this); break;
        case 0x03: ops::SRA(*this); break;
        case 0x04: ops::SLLV(*this); break;
        case 0x06: ops::SRLV(*this); break;
        case 0x07: ops::SRAV(*this); break;
        case 0x08: case 0x09: {
            const u32 target = GPR.r[rs].UL[0];
            if (fn == 9 && rd) GPR.r[rd].UD[0] = u64(s64(s32(at + 8)));
            next_pc = target; delay_slot = true; break;
        }
        case 0x0a: ops::MOVZ(*this); break;
        case 0x0b: ops::MOVN(*this); break;
        case 0x0d: fail(Stop::Break, at); break; // Debug harness stop, not BIOS exception handling.
        case 0x0f: ops::SYNC(*this); break;
        case 0x10: ops::MFHI(*this); break;
        case 0x11: ops::MTHI(*this); break;
        case 0x12: ops::MFLO(*this); break;
        case 0x13: ops::MTLO(*this); break;
        case 0x14: ops::DSLLV(*this); break;
        case 0x16: ops::DSRLV(*this); break;
        case 0x17: ops::DSRAV(*this); break;
        case 0x18: ops::MULT(*this); break;
        case 0x19: ops::MULTU(*this); break;
        case 0x1a: ops::DIV(*this); break;
        case 0x1b: ops::DIVU(*this); break;
        case 0x21: ops::ADDU(*this); break;
        case 0x23: ops::SUBU(*this); break;
        case 0x24: ops::AND(*this); break;
        case 0x25: ops::OR(*this); break;
        case 0x26: ops::XOR(*this); break;
        case 0x27: ops::NOR(*this); break;
        case 0x28: ops::MFSA(*this); break;
        case 0x29: ops::MTSA(*this); break;
        case 0x2a: ops::SLT(*this); break;
        case 0x2b: ops::SLTU(*this); break;
        case 0x2d: ops::DADDU(*this); break;
        case 0x2f: ops::DSUBU(*this); break;
        case 0x38: ops::DSLL(*this); break;
        case 0x3a: ops::DSRL(*this); break;
        case 0x3b: ops::DSRA(*this); break;
        case 0x3c: ops::DSLL32(*this); break;
        case 0x3e: ops::DSRL32(*this); break;
        case 0x3f: ops::DSRA32(*this); break;
        default: unsupported(); break;
        }
    } else {
        switch (op) {
        case 1:
            switch (rt) {
            case 0: branch(GPR.r[rs].SD[0] < 0); break;
            case 1: branch(GPR.r[rs].SD[0] >= 0); break;
            case 2: branch(GPR.r[rs].SD[0] < 0, true); break;
            case 3: branch(GPR.r[rs].SD[0] >= 0, true); break;
            case 0x18: ops::MTSAB(*this); break;
            case 0x19: ops::MTSAH(*this); break;
            default: unsupported(); break;
            }
            break;
        case 2: case 3:
            if (op == 3) GPR.r[31].UD[0] = u64(s64(s32(at + 8)));
            next_pc = ((at + 4) & 0xf0000000u) | ((code & 0x03ffffffu) << 2);
            delay_slot = true; break;
        case 4: case 0x14: branch(GPR.r[rs].UD[0] == GPR.r[rt].UD[0], op == 0x14); break;
        case 5: case 0x15: branch(GPR.r[rs].UD[0] != GPR.r[rt].UD[0], op == 0x15); break;
        case 6: case 0x16:
            if (rt) unsupported(); else branch(GPR.r[rs].SD[0] <= 0, op == 0x16);
            break;
        case 7: case 0x17:
            if (rt) unsupported(); else branch(GPR.r[rs].SD[0] > 0, op == 0x17);
            break;
        case 9: ops::ADDIU(*this); break;
        case 0x0a: ops::SLTI(*this); break;
        case 0x0b: ops::SLTIU(*this); break;
        case 0x0c: ops::ANDI(*this); break;
        case 0x0d: ops::ORI(*this); break;
        case 0x0e: ops::XORI(*this); break;
        case 0x0f: ops::LUI(*this); break;
        case 0x19: ops::DADDIU(*this); break;
        case 0x33: ops::PREF(*this); break;
        default: memory_instruction(op, at); break;
        }
    }
    std::memset(&GPR.r[0], 0, sizeof(Gpr));
    return stop == Stop::Running;
}

Stop Cpu::run(u64 budget) {
    if (stop == Stop::Budget) stop = Stop::Running;
    for (u64 i = 0; i < budget && stop == Stop::Running; ++i) step();
    if (stop == Stop::Running) fail(Stop::Budget, pc);
    return stop;
}
} // namespace vitasx2

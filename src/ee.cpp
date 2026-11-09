// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee.hpp"

#include <cstring>
#include <new>

namespace vitasx2 {
namespace ops {
using GPR_reg = Gpr;
#define _Rs_ ((cpuRegs.code >> 21) & 31)
#define _Rt_ ((cpuRegs.code >> 16) & 31)
#define _Rd_ ((cpuRegs.code >> 11) & 31)
#define _Sa_ ((cpuRegs.code >> 6) & 31)
#define _Imm_ (s16(cpuRegs.code))
#define _ImmU_ (cpuRegs.code & 0xffff)
#include "ee_integer_ops.inc"
#include "ee_mmi_ops.inc"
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
    case Stop::Exception: return "EE EXCEPTION";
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
    std::memset(fpr, 0, sizeof(fpr));
    exception = {};
    if (ram_) std::memset(ram_.get(), 0, ram_size);
    sa = code = fault_pc = fault_address = 0;
    instructions = 0;
    pc = entry;
    next_pc = entry + 4;
    delay_slot = false;
    instruction_in_delay_ = false;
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

void Cpu::raise(unsigned exception_code, u32 at, u32 address, Stop reason) {
    exception.valid = true;
    exception.cause = (exception_code << 2) | (instruction_in_delay_ ? 0x80000000u : 0);
    exception.epc = instruction_in_delay_ ? at - 4 : at;
    exception.bad_vaddr = (exception_code == 4 || exception_code == 5) ? address : 0;
    fail(reason, at, address);
}

void Cpu::checked_arithmetic(unsigned destination, u64 left, u64 right, bool wide, bool subtract, u32 at) {
    // Unsigned math avoids C++ signed-overflow/INT_MIN negation UB on ARMv7.
    const u64 mask = wide ? ~u64(0) : 0xffffffffu;
    const u64 sign = wide ? u64(1) << 63 : u64(1) << 31;
    left &= mask; right &= mask;
    const u64 result = (subtract ? left - right : left + right) & mask;
    const bool overflow = subtract ? ((left ^ right) & (left ^ result) & sign) != 0
        : (~(left ^ right) & (left ^ result) & sign) != 0;
    if (overflow) { raise(12, at); return; }
    if (destination) GPR.r[destination].UD[0] = wide ? result : u64(s64(s32(result)));
}

bool Cpu::mmi_instruction(u32 at) {
    const unsigned group = code & 63, sub = (code >> 6) & 31;
    using Fn = void (*)(Cpu&);
    Fn fn = nullptr;
    if (group == 8) {
        switch (sub) {
        case 18: fn = ops::PEXTLW; break; case 19: fn = ops::PPACW; break;
        case 22: fn = ops::PEXTLH; break; case 23: fn = ops::PPACH; break;
        case 26: fn = ops::PEXTLB; break; case 27: fn = ops::PPACB; break;
        }
    } else if (group == 0x28) {
        switch (sub) {
        case 18: fn = ops::PEXTUW; break; case 22: fn = ops::PEXTUH; break;
        case 26: fn = ops::PEXTUB; break;
        }
    } else if (group == 9) {
        switch (sub) {
        case 8: fn = ops::PMFHI; break; case 9: fn = ops::PMFLO; break;
        case 10: fn = ops::PINTH; break; case 14: fn = ops::PCPYLD; break;
        case 18: fn = ops::PAND; break; case 19: fn = ops::PXOR; break;
        case 26: fn = ops::PEXEH; break; case 30: fn = ops::PEXEW; break;
        case 31: fn = ops::PROT3W; break;
        }
    } else if (group == 0x29) {
        switch (sub) {
        case 8: fn = ops::PMTHI; break; case 9: fn = ops::PMTLO; break;
        case 10: fn = ops::PINTEH; break; case 14: fn = ops::PCPYUD; break;
        case 18: fn = ops::POR; break; case 19: fn = ops::PNOR; break;
        case 26: fn = ops::PEXCH; break; case 27: fn = ops::PCPYH; break;
        case 30: fn = ops::PEXCW; break;
        }
    }
    if (!fn) { fail(Stop::Unsupported, at); return false; }
    fn(*this);
    return true;
}

bool Cpu::memory_instruction(unsigned op, u32 at) {
    const unsigned rs = (code >> 21) & 31, rt = (code >> 16) & 31;
    const u32 address = GPR.r[rs].UL[0] + u32(s32(s16(code)));
    // LQ/SQ silently align down on EE, unlike the scalar aligned accesses.
    if (op == 0x1e || op == 0x1f) {
        const u32 aligned = address & ~u32(15);
        if (!mapped(aligned, 16)) { fail(Stop::AddressError, at, address); return false; }
        if (op == 0x1f) {
            write(aligned, 8, GPR.r[rt].UD[0]); write(aligned + 8, 8, GPR.r[rt].UD[1]);
        } else {
            u64 lo = 0, hi = 0;
            if (!read(aligned, 8, lo) || !read(aligned + 8, 8, hi)) {
                fail(Stop::AddressError, at, address); return false;
            }
            if (rt) { GPR.r[rt].UD[0] = lo; GPR.r[rt].UD[1] = hi; }
        }
        return true;
    }
    // Merge operations use little-endian byte lanes and never shift by 32/64.
    // A 32-bit LWR preserves the upper 32 bits when its offset is nonzero.
    const bool merge32 = op == 0x22 || op == 0x26 || op == 0x2a || op == 0x2e;
    const bool merge64 = op == 0x1a || op == 0x1b || op == 0x2c || op == 0x2d;
    if (merge32 || merge64) {
        const unsigned bytes = merge32 ? 4 : 8, offset = address & (bytes - 1);
        const bool left = op == 0x22 || op == 0x2a || op == 0x1a || op == 0x2c;
        const bool store = op == 0x2a || op == 0x2e || op == 0x2c || op == 0x2d;
        const u32 aligned = address & ~u32(bytes - 1);
        u64 memory;
        if (!read(aligned, bytes, memory)) { fail(Stop::AddressError, at, address); return false; }
        u64 result = store ? memory : GPR.r[rt].UD[0];
        const unsigned count = left ? offset + 1 : bytes - offset;
        for (unsigned i = 0; i < count; ++i) {
            const unsigned mem_lane = left ? i : offset + i;
            const unsigned reg_lane = left ? bytes - count + i : i;
            const unsigned dst = store ? mem_lane : reg_lane;
            const unsigned src = store ? reg_lane : mem_lane;
            const u64 source = store ? GPR.r[rt].UD[0] : memory;
            result = (result & ~(u64(255) << (dst * 8))) | (((source >> (src * 8)) & 255) << (dst * 8));
        }
        if (store) write(aligned, bytes, result);
        else if (rt) GPR.r[rt].UD[0] = merge32 && (left || offset == 0) ? u64(s64(s32(result))) : result;
        return true;
    }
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
    case 0x31: width = 4; break; // LWC1 raw bits
    case 0x39: width = 4; store = true; break; // SWC1 raw bits
    default: fail(Stop::Unsupported, at); return false;
    }
    if (address & (width - 1)) {
        raise(store ? 5 : 4, at, address, Stop::AddressError);
        return false;
    }
    if (!mapped(address, width)) {
        fail(Stop::AddressError, at, address);
        return false;
    }
    if (store) return write(address, width, op == 0x39 ? fpr[rt] : GPR.r[rt].UD[0]);
    u64 value;
    if (!read(address, width, value)) { fail(Stop::AddressError, at, address); return false; }
    if (op == 0x31) { fpr[rt] = u32(value); return true; }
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
    instruction_in_delay_ = delay_slot;
    u64 fetched;
    if (at & 3) {
        code = 0;
        raise(4, at, at, Stop::AddressError);
        return false;
    }
    if (!read(at, 4, fetched)) {
        code = 0;
        fail(Stop::AddressError, at, at);
        return false;
    }
    code = u32(fetched);
    const unsigned op = code >> 26, rs = (code >> 21) & 31;
    const unsigned rt = (code >> 16) & 31, rd = (code >> 11) & 31;
    const unsigned fn = code & 63;
    const bool was_delay = delay_slot;
    const bool is_branch = (op == 1 && rt <= 3) || op == 2 || op == 3 || (op >= 4 && op <= 7)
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
        case 0x0c: raise(8, at); break; // SYSCALL: snapshot, not a BIOS service.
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
        case 0x20: checked_arithmetic(rd, GPR.r[rs].UD[0], GPR.r[rt].UD[0], false, false, at); break;
        case 0x21: ops::ADDU(*this); break;
        case 0x22: checked_arithmetic(rd, GPR.r[rs].UD[0], GPR.r[rt].UD[0], false, true, at); break;
        case 0x23: ops::SUBU(*this); break;
        case 0x24: ops::AND(*this); break;
        case 0x25: ops::OR(*this); break;
        case 0x26: ops::XOR(*this); break;
        case 0x27: ops::NOR(*this); break;
        case 0x28: ops::MFSA(*this); break;
        case 0x29: ops::MTSA(*this); break;
        case 0x2a: ops::SLT(*this); break;
        case 0x2b: ops::SLTU(*this); break;
        case 0x2c: checked_arithmetic(rd, GPR.r[rs].UD[0], GPR.r[rt].UD[0], true, false, at); break;
        case 0x2d: ops::DADDU(*this); break;
        case 0x2e: checked_arithmetic(rd, GPR.r[rs].UD[0], GPR.r[rt].UD[0], true, true, at); break;
        case 0x2f: ops::DSUBU(*this); break;
        case 0x30: if (GPR.r[rs].SD[0] >= GPR.r[rt].SD[0]) raise(13, at); break;
        case 0x31: if (GPR.r[rs].UD[0] >= GPR.r[rt].UD[0]) raise(13, at); break;
        case 0x32: if (GPR.r[rs].SD[0] < GPR.r[rt].SD[0]) raise(13, at); break;
        case 0x33: if (GPR.r[rs].UD[0] < GPR.r[rt].UD[0]) raise(13, at); break;
        case 0x34: if (GPR.r[rs].UD[0] == GPR.r[rt].UD[0]) raise(13, at); break;
        case 0x36: if (GPR.r[rs].UD[0] != GPR.r[rt].UD[0]) raise(13, at); break;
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
            case 8: if (GPR.r[rs].SD[0] >= s64(s16(code))) raise(13, at); break;
            case 9: if (GPR.r[rs].UD[0] >= u64(s64(s16(code)))) raise(13, at); break;
            case 10: if (GPR.r[rs].SD[0] < s64(s16(code))) raise(13, at); break;
            case 11: if (GPR.r[rs].UD[0] < u64(s64(s16(code)))) raise(13, at); break;
            case 12: if (GPR.r[rs].SD[0] == s64(s16(code))) raise(13, at); break;
            case 14: if (GPR.r[rs].SD[0] != s64(s16(code))) raise(13, at); break;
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
        case 8: checked_arithmetic(rt, GPR.r[rs].UD[0], u64(s64(s16(code))), false, false, at); break;
        case 9: ops::ADDIU(*this); break;
        case 0x0a: ops::SLTI(*this); break;
        case 0x0b: ops::SLTIU(*this); break;
        case 0x0c: ops::ANDI(*this); break;
        case 0x0d: ops::ORI(*this); break;
        case 0x0e: ops::XORI(*this); break;
        case 0x0f: ops::LUI(*this); break;
        case 0x11: // Only raw MFC1/MTC1 transfers, not floating-point arithmetic.
            if ((code & 0x7ff) != 0) unsupported();
            else if (rs == 0) { if (rt) GPR.r[rt].UD[0] = u64(s64(s32(fpr[rd]))); }
            else if (rs == 4) fpr[rd] = GPR.r[rt].UL[0];
            else unsupported();
            break;
        case 0x18: checked_arithmetic(rt, GPR.r[rs].UD[0], u64(s64(s16(code))), true, false, at); break;
        case 0x19: ops::DADDIU(*this); break;
        case 0x1c: mmi_instruction(at); break;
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

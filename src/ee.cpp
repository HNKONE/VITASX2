// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee.hpp"
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/ee_timers.hpp"
#include "vitasx2/ee_tlb.hpp"
#include "vitasx2/fpu_math.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/sif0_dma.hpp"
#include "vitasx2/gif.hpp"
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/gs_control.hpp"

#include <cstring>
#include <new>
#include <algorithm>
#include <utility>

namespace vitasx2 {
namespace ops {
using GPR_reg = Gpr;
namespace Common {
// Portable binding for the upstream bit utility; no compiler ISA intrinsics.
unsigned CountLeadingSignBits(s32 value) {
    const u32 bits = value < 0 ? ~u32(value) : u32(value);
    unsigned count = 0;
    for (u32 mask = u32(1) << 31; mask && !(bits & mask); mask >>= 1) ++count;
    return count;
}
} // namespace Common
#define _Rs_ ((cpuRegs.code >> 21) & 31)
#define _Rt_ ((cpuRegs.code >> 16) & 31)
#define _Rd_ ((cpuRegs.code >> 11) & 31)
#define _Sa_ ((cpuRegs.code >> 6) & 31)
#define _Imm_ (s16(cpuRegs.code))
#define _ImmU_ (cpuRegs.code & 0xffff)
#include "ee_integer_ops.inc"
#include "ee_mmi_ops.inc"
#define _Fs_ ((cpuRegs.code >> 11) & 31)
#define _Ft_ ((cpuRegs.code >> 16) & 31)
#define _Fd_ ((cpuRegs.code >> 6) & 31)
#define _FsValUl_ cpuRegs.fpr[_Fs_]
#define _FtValUl_ cpuRegs.fpr[_Ft_]
#define _FdValUl_ cpuRegs.fpr[_Fd_]
#define _ContVal_ cpuRegs.fcr31
#define FPUflagC Cpu::fpu_condition
#define FPUflagO 0x00008000u
#define FPUflagU 0x00004000u
#define clearFPUFlags(flags) { _ContVal_ &= ~(flags); }
#include "ee_fpu_ops.inc"
#undef clearFPUFlags
#undef FPUflagU
#undef FPUflagO
#undef FPUflagC
#undef _ContVal_
#undef _FdValUl_
#undef _FtValUl_
#undef _FsValUl_
#undef _Fd_
#undef _Ft_
#undef _Fs_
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
    case Stop::Blocked: return "NO RUNNABLE THREAD";
    case Stop::Exited: return "PROCESS EXIT";
    }
    return "UNKNOWN";
}

Cpu::Cpu() : ram_(new (std::nothrow) u8[ram_size]) { reset(); }

void Cpu::attach_gif_dma(const std::shared_ptr<GifDma>& device){
    gif_dma_=device;dmac_poll_=device&&device->dmac()->has_sif0();
}
u32 Cpu::dmac_pending() const {return dmac_poll_&&gif_dma_?gif_dma_->dmac()->pending():0;}

void Cpu::reset(u32 entry) {
    bootstrap_.reset();
    timers_.reset();
    tlb_.reset();
    native_mmu_=false;cp0_context_=0;
    sif0_dma_.reset();
    sif1_dma_.reset();
    gs_control_.reset();
    std::memset(&GPR, 0, sizeof(GPR));
    std::memset(&HI, 0, sizeof(HI));
    std::memset(&LO, 0, sizeof(LO));
    std::memset(fpr, 0, sizeof(fpr));
    fcr31 = 0;
    fpu_acc = 0;
    exception = {};
    cp0 = {};
    cp0_config_ = 0x440;
    intc_status_ = intc_mask_ = 0;
    intc_active_ = false;
    exception_mode = ExceptionMode::Stop;
    exception_count = 0;
    if (ram_) std::memset(ram_.get(), 0, ram_size);
    std::memset(scratch_, 0, sizeof(scratch_));
    sa = code = fault_pc = fault_address = 0;
    instructions = 0;
    pc = entry;
    next_pc = entry + 4;
    delay_slot = false;
    instruction_in_delay_ = false;
    stop = Stop::Running;
}

bool Cpu::reset_boot() {
    if (!ready() || !has_rom()) return false;
    reset(boot_entry);
    cp0.status = 0x70400004;
    fcr31 = 0x01000001;
    exception_mode = ExceptionMode::Vector;
    return true;
}

bool Cpu::physical(u32 address, std::size_t count, u32& offset) {
    // Preserve the direct RAM path; SDK aliases are bounded to two 32-MiB
    // windows. Other guest virtual regions are not blanket-masked into RAM.
    offset = address < ram_size ? address : canonical_address(address);
    return offset < ram_size && count <= ram_size - offset;
}

bool Cpu::mapped(u32 address, std::size_t count) const {
    int reg;unsigned shift;
    return memory(address, count) != nullptr || intc_access(address, count, reg, shift)
        || (sif_ && SifRegisters::ee_mapped(address,count))
        || (sif0_dma_ && Sif0Dma::mapped(address,count))
        || (gif_dma_ && gif_dma_->mapped_register(address,count))
        || (gs_control_ && gs_control_->mapped_register(address,count))
        || (timers_ && EeTimers::mapped(address,count))
        || (bootstrap_ && bootstrap_->gate(address,count));
}

bool Cpu::writable_mapped(u32 address, std::size_t count) const {
    int reg;unsigned shift;
    return memory(address, count, true) != nullptr || intc_access(address, count, reg, shift)
        || (sif_ && SifRegisters::ee_writable_mapped(address,count))
        || (sif0_dma_ && Sif0Dma::mapped(address,count))
        || (gif_ && count==16 && GifGs::port(address))
        || (gif_dma_ && gif_dma_->mapped_register(address,count))
        || (gs_control_ && gs_control_->mapped_register(address,count))
        || (timers_ && EeTimers::mapped(address,count));
}

int Cpu::intc_register(u32 address) {
    if (address >= 0x80000000u && address < 0xc0000000u) address &= 0x1fffffffu;
    return address == intc_stat_address ? 0 : address == intc_mask_address ? 1 : -1;
}

bool Cpu::intc_access(u32 address, std::size_t count, int& reg, unsigned& shift) {
    if ((count != 1 && count != 2 && count != 4) || (address & (count - 1))) return false;
    reg = intc_register(address & ~u32(3));
    if (reg < 0) return false;
    shift = (address & 3) * 8;
    return true;
}

bool Cpu::request_intc(unsigned bit) {
    if (bit >= 32) return false;
    intc_status_ |= u32(1) << bit;
    intc_active_ = intc_pending();
    return true;
}

bool Cpu::rom_physical(u32 address, std::size_t count, u32& offset) {
    u32 physical_address = address;
    if (address >= 0x80000000u && address < 0xc0000000u)
        physical_address &= 0x1fffffffu;
    if (physical_address < rom_base) return false;
    offset = physical_address - rom_base;
    return offset < rom_size && count <= rom_size - offset;
}

bool Cpu::load_rom(const u8* bytes, std::size_t count) {
    if (!bytes || count != rom_size) return false;
    std::unique_ptr<u8[]> replacement(new (std::nothrow) u8[rom_size]);
    if (!replacement) return false;
    std::memcpy(replacement.get(), bytes, rom_size);
    rom_ = std::move(replacement);
    return true;
}

bool Cpu::main_ram_mapped(u32 address, std::size_t count) const {
    u32 offset;
    return ram_ && physical(address, count, offset);
}

const u8* Cpu::memory(u32 address, std::size_t count, bool writing) const {
    u32 offset;
    if (ram_ && physical(address, count, offset)) return ram_.get() + offset;
    if (address >= scratch_base) {
        offset = address - scratch_base;
        if (offset < scratch_size && count <= scratch_size - offset) return scratch_ + offset;
    }
    if (!writing && rom_ && rom_physical(address, count, offset)) return rom_.get() + offset;
    return nullptr;
}

u8* Cpu::memory(u32 address, std::size_t count) {
    return const_cast<u8*>(static_cast<const Cpu*>(this)->memory(address, count, true));
}

bool Cpu::read(u32 address, unsigned bytes, u64& value) const {
    if (bytes == 0 || bytes > 8) return false;
    const u8* ptr = memory(address, bytes);
    if(!ptr&&bootstrap_)ptr=bootstrap_->gate(address,bytes);
    if (!ptr) {
        if (gs_control_ && gs_control_->read(address,bytes,value)) return true;
        int reg;unsigned shift;
        if (!intc_access(address, bytes, reg, shift)) {
            u32 word;
            if(!(sif_ && sif_->read_ee(address,bytes,word)) && !(sif0_dma_ && sif0_dma_->read(address,bytes,word)) && !(gif_dma_ && gif_dma_->read(address,bytes,word))
                && !(timers_ && timers_->read(address,bytes,word)))return false;
            value=word;return true;
        }
        const u32 lane_mask = bytes == 4 ? ~u32(0) : (u32(1) << (bytes * 8)) - 1;
        value = ((reg == 0 ? intc_status_ : intc_mask_) >> shift) & lane_mask;
        return true;
    }
    value = 0;
    for (unsigned i = 0; i < bytes; ++i) value |= u64(ptr[i]) << (8 * i);
    return true;
}

bool Cpu::write(u32 address, unsigned bytes, u64 value) {
    if (bytes == 0 || bytes > 8) return false;
    u8* ptr = memory(address, bytes);
    if (!ptr) {
        if (gs_control_ && gs_control_->write(address,bytes,value)) {
            if (gif_ && canonical_address(address)==GsControl::csr_address
                && (value & GsControl::reset_command)) gif_->soft_reset();
            return true;
        }
        int reg;unsigned shift;
        if (!intc_access(address, bytes, reg, shift))return (sif_ && sif_->write_ee(address,bytes,u32(value)))
            || (sif0_dma_ && sif0_dma_->write(address,bytes,u32(value),*this))
            || (gif_dma_ && gif_dma_->write(address,bytes,u32(value),*this))
            || (timers_ && timers_->write(address,bytes,u32(value)));
        const u32 lane_mask = bytes == 4 ? ~u32(0) : (u32(1) << (bytes * 8)) - 1;
        const u32 command = (u32(value) & lane_mask) << shift;
        // Subword command writes contain zeroes in all other lanes. They must
        // not read/modify/write the full STAT (W1C) or MASK (XOR) register.
        if (reg == 0) intc_status_ &= ~command;
        else intc_mask_ ^= command & 0xffffu;
        intc_active_ = intc_pending();
        return true;
    }
    for (unsigned i = 0; i < bytes; ++i) ptr[i] = u8(value >> (8 * i));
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

void Cpu::raise(unsigned exception_code, u32 at, u32 address, Stop reason,bool refill) {
    const bool nested = (cp0.status & status_exl) != 0;
    const bool address_fault=exception_code>=1&&exception_code<=5;
    ++exception_count;
    exception.valid = true;
    exception.cause = (exception_code << 2) | (instruction_in_delay_ ? 0x80000000u : 0);
    exception.epc = instruction_in_delay_ ? at - 4 : at;
    exception.bad_vaddr = address_fault ? address : 0;
    exception.vector = refill&&!nested ? (cp0.status&status_bev?0xbfc00200u:0x80000000u)
        : (cp0.status&status_bev?0xbfc00380u:0x80000180u);
    exception.dispatched = false;
    // Only general level-1 exceptions are implemented. ERL/debug/NMI entry
    // needs different state and vectors, so it must not be silently approximated.
    if (exception_mode == ExceptionMode::Vector && (cp0.status & status_erl)) {
        fail(Stop::Unsupported, at, address); return;
    }
    cp0.cause = (cp0.cause & ~u32(0x7c)) | (exception_code << 2);
    if (!nested) {
        cp0.epc = exception.epc;
        cp0.cause = (cp0.cause & 0x7fffffffu) | (exception.cause & 0x80000000u);
    }
    if (address_fault) cp0.bad_vaddr = address;
    if(native_mmu_&&exception_code>=1&&exception_code<=3){
        cp0_context_=(cp0_context_&0xff800000u)|((address>>9)&0x007ffff0u);
        if(tlb_)tlb_->fault_address(address);
    }
    if(native_mmu_&&exception_code==11)cp0.cause&=~0x30000000u; // CE=0 for COP0.
    cp0.status |= status_exl;
    if (exception_mode == ExceptionMode::Stop) { fail(reason, at, address); return; }
    pc = exception.vector;
    next_pc = pc + 4;
    delay_slot = false;
    exception.dispatched = true;
    fault_pc = at; fault_address = address;
}

bool Cpu::cop0_instruction(u32 at) {
    if(native_mmu_&&!(cp0.status&(status_exl|status_erl))&&(cp0.status&0x18u)&&!(cp0.status&0x10000000u)){
        raise(11,at);return stop==Stop::Running;
    }
    const unsigned rs = (code >> 21) & 31, rt = (code >> 16) & 31, rd = (code >> 11) & 31;
    if(code==0x42000006u){
        if(!native_mmu_||!tlb_||!tlb_->write_random_native()){fail(Stop::Unsupported,at);return false;}
        return true;
    }
    if(code==0x42000008u){
        if(!tlb_){fail(Stop::Unsupported,at);return false;}
        tlb_->probe();return true;
    }
    if(code==0x42000001u||code==0x42000002u){
        if(!tlb_||!(code==0x42000001u?(native_mmu_?tlb_->read_indexed_native():tlb_->read_indexed()):tlb_->write_indexed())){fail(Stop::Unsupported,at);return false;}
        return true;
    }
    if (code == 0x42000038u || code == 0x42000039u) { // EI / DI: EIE only, no IRQ scheduler yet.
        const u32 status = cp0.status;
        if ((status & ((1u << 17) | status_exl | status_erl)) || !(status & 0x18u)) {
            if (code == 0x42000038u) cp0.status |= 1u << 16;
            else cp0.status &= ~(1u << 16);
        }
        return true;
    }
    if (code == 0x42000018u) { // ERET: immediate transfer, no delay slot.
        if (instruction_in_delay_) { fail(Stop::Unsupported, at); return false; }
        if (cp0.status & status_erl) { pc = cp0.error_epc; cp0.status &= ~status_erl; }
        else { pc = cp0.epc; cp0.status &= ~status_exl; }
        next_pc = pc + 4;
        delay_slot = false;
        return true;
    }
    if ((code & 0x7ff) != 0 || (rs != 0 && rs != 4)) {
        fail(Stop::Unsupported, at); return false;
    }
    u32 value = 0;
    if (rs == 0) {
        switch (rd) {
        case 4:if(!native_mmu_){fail(Stop::Unsupported,at);return false;}value=cp0_context_;break;
        case 8: value = cp0.bad_vaddr; break;
        case 12: value = cp0.status & 0xf0c79c1fu; break; // R5900 readable Status mask.
        case 13: value = cp0.cause; break;
        case 14: value = cp0.epc; break;
        case 15: value = 0x00002e20; break; // R5900 PRId.
        case 16: value = cp0_config_; break;
        case 30: value = cp0.error_epc; break;
        default: if(!tlb_||!(native_mmu_?tlb_->read_native(rd,value):tlb_->read(rd,value))){fail(Stop::Unsupported, at);return false;}break;
        }
        if (rt) GPR.r[rt].UD[0] = u64(s64(s32(value)));
    } else {
        value = GPR.r[rt].UL[0];
        switch (rd) {
        case 4:if(!native_mmu_){fail(Stop::Unsupported,at);return false;}cp0_context_=(cp0_context_&0x007ffff0u)|(value&0xff800000u);break;
        case 12: cp0.status = value; break;
        case 14: cp0.epc = value; break;
        case 16: cp0_config_ = (value & ~u32(0xfc0)) | 0x440; break;
        case 30: cp0.error_epc = value; break;
        default: if(!tlb_||!(native_mmu_?tlb_->write_native(rd,value):tlb_->write(rd,value))){fail(Stop::Unsupported, at);return false;}break;
        }
    }
    return true;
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

bool Cpu::cop1_instruction(u32 at) {
    const unsigned format = (code >> 21) & 31, rt = (code >> 16) & 31;
    const unsigned fs = (code >> 11) & 31, fd = (code >> 6) & 31, fn = code & 63;
    if (format == 0 || format == 2 || format == 4 || format == 6) {
        if (code & 0x7ff) { fail(Stop::Unsupported, at); return false; }
        switch (format) {
        case 0: if (rt) GPR.r[rt].UD[0] = u64(s64(s32(fpr[fs]))); break;
        case 2: ops::CFC1(*this); break;
        case 4: fpr[fs] = GPR.r[rt].UL[0]; break;
        case 6: ops::CTC1(*this); break;
        }
        return true;
    }
    if (format == 20 && fn == 0x20 && rt == 0) { // CVT.S.W, fixed chop/zero.
        const u32 input = fpr[fs];
        if (!input) fpr[fd] = 0;
        else {
            const u32 sign = input & 0x80000000u;
            const u32 magnitude = sign ? u32(0) - input : input;
            unsigned highest = 31;
            while (!(magnitude & (u32(1) << highest))) --highest;
            const u32 significand = highest > 23 ? magnitude >> (highest - 23) : magnitude << (23 - highest);
            fpr[fd] = sign | ((highest + 127) << 23) | (significand & 0x007fffffu);
        }
        return true;
    }
    if (format != 16) { fail(Stop::Unsupported, at); return false; }
    if (fn == 3 || (fn == 4 && fs == 0) || fn == 0x16) {
        fpu_div_sqrt(*this,fn == 0x16 ? 2u : fn == 4 ? 1u : 0u);
        return true;
    }
    if (fn == 0x1c || fn == 0x1d || ((fn == 0x1e || fn == 0x1f) && fd == 0)) {
        fpu_multiply_accumulate(*this,fn & 1,fn >= 0x1e);
        return true;
    }
    if (fn <= 2 || (fn >= 0x18 && fn <= 0x1a && fd == 0)) {
        fpu_arithmetic(*this,fn <= 2 ? fn : fn - 0x18,fn >= 0x18);
        return true;
    }
    if (fn == 0x24 && rt == 0) { // CVT.W.S: truncate, saturate; no host casts.
        const u32 input = fpr[fs], exponent = (input >> 23) & 255;
        const bool negative = (input >> 31) != 0;
        u32 result = 0;
        if (exponent >= 158) result = negative ? 0x80000000u : 0x7fffffffu;
        else if (exponent >= 127) {
            const unsigned power = exponent - 127;
            const u32 significand = (input & 0x007fffffu) | 0x00800000u;
            const u32 magnitude = power >= 23 ? significand << (power - 23) : significand >> (23 - power);
            result = negative ? u32(0) - magnitude : magnitude;
        }
        fpr[fd] = result;
        return true;
    }
    using Fn = void (*)(Cpu&);
    Fn operation = nullptr;
    if (fn >= 5 && fn <= 7 && rt == 0) {
        if (fn == 5) operation = ops::ABS_S;
        else if (fn == 6) operation = ops::MOV_S;
        else operation = ops::NEG_S;
    } else if (fn == 0x28) operation = ops::MAX_S;
    else if (fn == 0x29) operation = ops::MIN_S;
    else if (fd == 0 && fn == 0x30) operation = ops::C_F;
    else if (fd == 0 && (fn == 0x32 || fn == 0x34 || fn == 0x36)) {
        // Match pinned PCSX2 fpuDouble comparison inputs without host floats:
        // exponent 0 becomes signed zero, exponent 255 becomes signed Fmax.
        auto ordered = [](u32 bits) {
            const u32 exponent = bits & 0x7f800000u;
            if (!exponent) return 0x80000000u; // Both zero signs compare equal.
            if (exponent == 0x7f800000u) bits = (bits & 0x80000000u) | 0x7f7fffffu;
            return bits & 0x80000000u ? ~bits : bits ^ 0x80000000u;
        };
        const u32 left = ordered(fpr[fs]), right = ordered(fpr[rt]);
        const bool condition = fn == 0x32 ? left == right : fn == 0x34 ? left < right : left <= right;
        fcr31 = (fcr31 & ~fpu_condition) | (condition ? fpu_condition : 0);
        return true;
    }
    if (!operation) { fail(Stop::Unsupported, at); return false; }
    operation(*this);
    return true;
}

bool Cpu::mmi_instruction(u32 at) {
    const unsigned group = code & 63, sub = (code >> 6) & 31;
    using Fn = void (*)(Cpu&);
    Fn fn = nullptr;
    switch (group) {
    case 0: fn = ops::MADD; break; case 1: fn = ops::MADDU; break;
    case 4: fn = ops::PLZCW; break;
    case 0x10: fn = ops::MFHI1; break; case 0x11: fn = ops::MTHI1; break;
    case 0x12: fn = ops::MFLO1; break; case 0x13: fn = ops::MTLO1; break;
    case 0x18: fn = ops::MULT1; break; case 0x19: fn = ops::MULTU1; break;
    case 0x1a: fn = ops::DIV1; break; case 0x1b: fn = ops::DIVU1; break;
    case 0x20: fn = ops::MADD1; break; case 0x21: fn = ops::MADDU1; break;
    case 0x30: if (sub <= 4) fn = ops::PMFHL; break;
    case 0x31: if (sub == 0) fn = ops::PMTHL; break;
    case 0x34: fn = ops::PSLLH; break; case 0x36: fn = ops::PSRLH; break;
    case 0x37: fn = ops::PSRAH; break; case 0x3c: fn = ops::PSLLW; break;
    case 0x3e: fn = ops::PSRLW; break; case 0x3f: fn = ops::PSRAW; break;
    }
    if (group == 8) {
        switch (sub) {
        case 0: fn = ops::PADDW; break; case 1: fn = ops::PSUBW; break;
        case 2: fn = ops::PCGTW; break; case 3: fn = ops::PMAXW; break;
        case 4: fn = ops::PADDH; break; case 5: fn = ops::PSUBH; break;
        case 6: fn = ops::PCGTH; break; case 7: fn = ops::PMAXH; break;
        case 8: fn = ops::PADDB; break; case 9: fn = ops::PSUBB; break;
        case 10: fn = ops::PCGTB; break;
        case 16: fn = ops::PADDSW; break; case 17: fn = ops::PSUBSW; break;
        case 18: fn = ops::PEXTLW; break; case 19: fn = ops::PPACW; break;
        case 20: fn = ops::PADDSH; break; case 21: fn = ops::PSUBSH; break;
        case 22: fn = ops::PEXTLH; break; case 23: fn = ops::PPACH; break;
        case 24: fn = ops::PADDSB; break; case 25: fn = ops::PSUBSB; break;
        case 26: fn = ops::PEXTLB; break; case 27: fn = ops::PPACB; break;
        case 30: fn = ops::PEXT5; break; case 31: fn = ops::PPAC5; break;
        }
    } else if (group == 0x28) {
        switch (sub) {
        case 1: fn = ops::PABSW; break; case 2: fn = ops::PCEQW; break;
        case 3: fn = ops::PMINW; break; case 4: fn = ops::PADSBH; break;
        case 5: fn = ops::PABSH; break; case 6: fn = ops::PCEQH; break;
        case 7: fn = ops::PMINH; break; case 10: fn = ops::PCEQB; break;
        case 16: fn = ops::PADDUW; break; case 17: fn = ops::PSUBUW; break;
        case 18: fn = ops::PEXTUW; break; case 22: fn = ops::PEXTUH; break;
        case 20: fn = ops::PADDUH; break; case 21: fn = ops::PSUBUH; break;
        case 24: fn = ops::PADDUB; break; case 25: fn = ops::PSUBUB; break;
        case 26: fn = ops::PEXTUB; break;
        case 27: if (sa <= 15) fn = ops::QFSRV; break;
        }
    } else if (group == 9) {
        switch (sub) {
        case 0: fn = ops::PMADDW; break; case 4: fn = ops::PMSUBW; break;
        case 2: fn = ops::PSLLVW; break; case 3: fn = ops::PSRLVW; break;
        case 8: fn = ops::PMFHI; break; case 9: fn = ops::PMFLO; break;
        case 10: fn = ops::PINTH; break; case 14: fn = ops::PCPYLD; break;
        case 12: fn = ops::PMULTW; break; case 13: fn = ops::PDIVW; break;
        case 16: fn = ops::PMADDH; break; case 20: fn = ops::PMSUBH; break;
        case 17: fn = ops::PHMADH; break; case 21: fn = ops::PHMSBH; break;
        case 18: fn = ops::PAND; break; case 19: fn = ops::PXOR; break;
        case 26: fn = ops::PEXEH; break; case 30: fn = ops::PEXEW; break;
        case 27: fn = ops::PREVH; break; case 28: fn = ops::PMULTH; break;
        case 29: fn = ops::PDIVBW; break;
        case 31: fn = ops::PROT3W; break;
        }
    } else if (group == 0x29) {
        switch (sub) {
        case 0: fn = ops::PMADDUW; break; case 3: fn = ops::PSRAVW; break;
        case 8: fn = ops::PMTHI; break; case 9: fn = ops::PMTLO; break;
        case 10: fn = ops::PINTEH; break; case 14: fn = ops::PCPYUD; break;
        case 12: fn = ops::PMULTUW; break; case 13: fn = ops::PDIVUW; break;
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
    auto translate=[&](u32 virtual_address,unsigned bytes,bool store,u32& bus){
        bus=virtual_address;if(!native_mmu_)return true;
        MemoryFault fault;if(resolve_guest(virtual_address,bytes,store,false,bus,fault))return true;
        memory_fault(fault,at,address);return false;
    };
    auto bus_failure=[&](){
        if(native_mmu_)memory_fault({7,false},at,address);
        else fail(Stop::AddressError,at,address);
        return false;
    };
    // LQ/SQ silently align down on EE, unlike the scalar aligned accesses.
    if (op == 0x1e || op == 0x1f) {
        u32 aligned;if(!translate(address&~u32(15),16,op==0x1f,aligned))return false;
        if(op==0x1f && gif_ && GifGs::port(aligned)) {
            if(!gif_->push(GPR.r[rt].UD[0],GPR.r[rt].UD[1]))return bus_failure();
            return true;
        }
        if (!(op == 0x1f ? writable_mapped(aligned, 16) : mapped(aligned, 16))) {
            return bus_failure();
        }
        if (op == 0x1f) {
            write(aligned, 8, GPR.r[rt].UD[0]); write(aligned + 8, 8, GPR.r[rt].UD[1]);
        } else {
            u64 lo = 0, hi = 0;
            if (!read(aligned, 8, lo) || !read(aligned + 8, 8, hi)) {
                return bus_failure();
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
        u32 aligned;if(!translate(address&~u32(bytes-1),bytes,store,aligned))return false;
        // Merge accesses need a separate bus-width model for command registers.
        // Do not apply RAM read/modify/write semantics to INTC W1C/XOR writes.
        if (intc_register(aligned) >= 0 || (sif_ && SifRegisters::ee_mapped(aligned,4))
            || (sif0_dma_ && Sif0Dma::mapped(aligned,4))
            || (gif_dma_ && gif_dma_->mapped_register(aligned,4))
            || (timers_ && EeTimers::mapped(aligned,4))
            || (gs_control_ && gs_control_->mapped_register(aligned,4))) {
            return bus_failure();
        }
        u64 memory;
        if (!read(aligned, bytes, memory))return bus_failure();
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
        if (store) {
            if (!write(aligned, bytes, result))return bus_failure();
        }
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
        return stop == Stop::Running;
    }
    u32 bus;if(!translate(address,width,store,bus))return false;
    if (!mapped(bus, width))return bus_failure();
    if (store) {
        if (!write(bus, width, op == 0x39 ? fpr[rt] : GPR.r[rt].UD[0]))return bus_failure();
        // Only scalar MMIO stores can activate the current INTC model. Yield
        // after such a store so run() polls before the following instruction.
        return !intc_active_;
    }
    u64 value;
    if (!read(bus, width, value))return bus_failure();
    if (op == 0x31) { fpr[rt] = u32(value); return true; }
    if (sign) {
        if (width == 1) value = u64(s64(s8(value)));
        else if (width == 2) value = u64(s64(s16(value)));
        else value = u64(s64(s32(value)));
    }
    if (rt) GPR.r[rt].UD[0] = value;
    return true;
}

// Keep ROM lookup out of the RAM instruction path. Inlining the two address
// decoders together changed ARMv7 branch layout in 0.13.0's per-step hot loop.
[[gnu::noinline]] const u8* Cpu::rom_instruction(u32 address) const {
    if(bootstrap_)if(const auto p=bootstrap_->gate(address,4))return p;
    u32 offset;
    return rom_ && rom_physical(address,4,offset) ? rom_.get()+offset : nullptr;
}

bool Cpu::instruction_word(u32 address,u32& value) const {
    if(address&3)return false;
    if(native_mmu_){
        u32 bus;MemoryFault fault;if(!resolve_guest(address,4,false,true,bus,fault))return false;
        const auto p=memory(bus,4,false);if(!p)return false;
        value=u32(p[0])|(u32(p[1])<<8)|(u32(p[2])<<16)|(u32(p[3])<<24);return true;
    }
    u32 offset;const u8* p=nullptr;
    if(ram_&&physical(address,4,offset))p=ram_.get()+offset;
    else p=rom_instruction(address);
    if(!p)return false;
    value=u32(p[0])|(u32(p[1])<<8)|(u32(p[2])<<16)|(u32(p[3])<<24);return true;
}

// Instruction-boundary lab profile, without the upstream cycle/event scheduler.
// Live Status and extended DMAC pending state are checked at boundaries.
// The legacy raw loop retains its cached INTC fast path; extended controllers
// always use step(), including when no instruction-clock device is attached.
[[gnu::noinline, gnu::cold]] bool Cpu::take_interrupt() {
    const u32 lines=(intc_active_?0x400u:0u)|(dmac_pending()?0x800u:0u);
    if ((cp0.status & 0x10007u) != 0x10001u || !(cp0.status&lines)) return false;
    if(bootstrap_&&bootstrap_->interrupt(*this,lines))return true;
    const u32 at = pc;
    ++exception_count;
    exception.valid = true;
    exception.cause = lines | (delay_slot ? 0x80000000u : 0);
    exception.epc = delay_slot ? at - 4 : at;
    exception.bad_vaddr = 0;
    exception.vector = cp0.status & status_bev ? 0xbfc00400u : 0x80000200u;
    exception.dispatched = false;
    cp0.cause = exception.cause;
    cp0.epc = exception.epc;
    cp0.status |= status_exl;
    code = 0; // No guest instruction was fetched or counted for this entry.
    if (exception_mode == ExceptionMode::Stop) { fail(Stop::Exception, at); return true; }
    pc = exception.vector;
    next_pc = pc + 4;
    delay_slot = instruction_in_delay_ = false;
    exception.dispatched = true;
    fault_pc = at; fault_address = 0;
    return true;
}

bool Cpu::step() {
    if(stop==Stop::Blocked)return bootstrap_&&bootstrap_->resume_blocked_interrupt(*this);
    if (stop != Stop::Running) return false;
    if ((intc_active_ || dmac_pending()) && take_interrupt()) return stop == Stop::Running;
    const u64 before=instructions;
    if(native_mmu_)execute_native_instruction();else execute_instruction();
    if(timers_&&instructions!=before){
        // Deterministic lab clock: one EE cycle per counted instruction.
        // No cycle is added for an unfetched fault or an IRQ-only boundary.
        intc_status_|=timers_->advance(1);
        intc_active_=intc_pending();
    }
    if(bootstrap_)bootstrap_->schedule(*this);
    return stop == Stop::Running;
}

// No raw-line load here: run() enters this loop only while that line is clear,
// and a potentially activating store yields back to the polling boundary.
[[gnu::noinline]] bool Cpu::execute_instruction() {
    if (stop != Stop::Running) return false;
    const u32 at = pc;
    instruction_in_delay_ = delay_slot;
    if (at & 3) {
        code = 0;
        raise(4, at, at, Stop::AddressError);
        return stop == Stop::Running;
    }
    // Instructions may come from RAM or installed ROM; scratchpad stays data-only.
    u32 fetch_offset;
    const u8* instruction = nullptr;
    if(native_mmu_){
        u32 bus;MemoryFault fault;
        if(!resolve_guest(at,4,false,true,bus,fault)){code=0;memory_fault(fault,at,at);return stop==Stop::Running;}
        instruction=memory(bus,4,false);
        if(!instruction){code=0;memory_fault({6,false},at,at);return stop==Stop::Running;}
    }else if (ram_ && physical(at, 4, fetch_offset)) instruction = ram_.get() + fetch_offset;
    else instruction = rom_instruction(at);
    if (!instruction) {
        code = 0;
        fail(Stop::AddressError, at, at);
        return false;
    }
    code = u32(instruction[0]) | (u32(instruction[1]) << 8)
        | (u32(instruction[2]) << 16) | (u32(instruction[3]) << 24);
    const unsigned op = code >> 26, rs = (code >> 21) & 31;
    const unsigned rt = (code >> 16) & 31, rd = (code >> 11) & 31;
    const unsigned fn = code & 63;
    const bool was_delay = delay_slot;
    const bool link_branch = op == 1 && rt >= 0x10 && rt <= 0x13;
    const bool is_branch = (op == 1 && rt <= 3) || link_branch || op == 2 || op == 3 || (op >= 4 && op <= 7)
        || (op >= 0x14 && op <= 0x17) || (op == 0 && (fn == 8 || fn == 9))
        || (op == 0x11 && rs == 8 && rt <= 3);
    if (was_delay && is_branch) {
        // Branches in delay slots are not implemented; do not silently guess.
        fail(Stop::Unsupported, at);
        return false;
    }
    if (link_branch && rs == 31) {
        // The EE ISA leaves this source/link-register alias undefined.
        // Retain a visible unsupported stop before modifying architectural state.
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
            if (fn == 9 && rd) GPR.r[rd].UD[0] = u32(at + 8);
            next_pc = target; delay_slot = true; break;
        }
        case 0x0a: ops::MOVZ(*this); break;
        case 0x0b: ops::MOVN(*this); break;
        case 0x0c:
            if(!bootstrap_||!bootstrap_->call(*this,at,was_delay))raise(8,at);
            // HLE EnableIntc may activate the raw line without a memory opcode.
            // Yield the fast run loop before the following guest instruction.
            if(intc_active_){std::memset(&GPR.r[0],0,sizeof(Gpr));return false;}
            break;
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
            case 0x10:case 0x11:case 0x12:case 0x13:{
                const bool taken = (rt & 1) ? GPR.r[rs].SD[0] >= 0 : GPR.r[rs].SD[0] < 0;
                // Like PCSX2's _SetLink, write the 32-bit PC+8 into the low
                // 64-bit lane unconditionally; retain the independent upper lane.
                GPR.r[31].UD[0] = u32(at + 8);
                branch(taken, rt & 2);break;
            }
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
            if (op == 3) GPR.r[31].UD[0] = u32(at + 8);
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
        case 0x10: cop0_instruction(at); break;
        case 0x11:
            if (rs == 8) {
                if (rt > 3) unsupported();
                else branch(bool(fcr31 & fpu_condition) == bool(rt & 1), rt & 2);
            } else cop1_instruction(at);
            break;
        case 0x18: checked_arithmetic(rt, GPR.r[rs].UD[0], u64(s64(s16(code))), true, false, at); break;
        case 0x19: ops::DADDIU(*this); break;
        case 0x1c: mmi_instruction(at); break;
        case 0x2f:
            // Coherent lab memory has no dirty/resident cache lines. Only the
            // EE data-cache hit maintenance family is selected here. Do not
            // route the effective address through RAM/MMIO load/store paths.
            // Tag/data/index operations remain visibly unsupported.
            if (rt != 0x18 && rt != 0x1a && rt != 0x1c) unsupported();
            break;
        case 0x33: ops::PREF(*this); break;
        default:
            if (!memory_instruction(op, at)) {
                std::memset(&GPR.r[0], 0, sizeof(Gpr));
                return false;
            }
            break;
        }
    }
    std::memset(&GPR.r[0], 0, sizeof(Gpr));
    return stop == Stop::Running;
}

bool Cpu::execute_native_instruction(){
    // Native-only instruction clock. Both step() and the native fast loop
    // use this boundary; flat/HLE execution keeps its existing inner loop.
    const auto bank=tlb_;const u64 before=instructions;
    const u64 generation=bank?bank->wired_generation():0;
    const bool again=execute_instruction();
    if(bank&&instructions!=before&&bank->wired_generation()==generation)bank->tick_native();
    return again; // No tick for an unfetched fault; Wired reset has priority.
}

Stop Cpu::run(u64 budget) {
    if (stop == Stop::Budget) stop = Stop::Running;
    if(budget&&stop==Stop::Blocked){if(!step())return stop;--budget;}
    while (budget && stop == Stop::Running) {
        if (timers_ || intc_active_ || bootstrap_ || dmac_poll_) {
            step();
            --budget;
        } else {
            bool again;
            if(native_mmu_){
                do {
                    again=execute_native_instruction();
                    --budget;
                } while(budget&&again);
                continue;
            }
            do {
                again = execute_instruction();
                --budget;
            } while (budget && again);
        }
    }
    if (stop == Stop::Running) fail(Stop::Budget, pc);
    return stop;
}
} // namespace vitasx2

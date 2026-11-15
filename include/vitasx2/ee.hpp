// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace vitasx2 {
class SifRegisters;
class Sif0Dma;
class Sif1Dma;
class BootstrapKernel;
class EeTimers;
class EeTlb;
class GifGs;
class GifDma;
class GsControl;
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
    s16 SS[8];
    u8 UC[16];
    s8 SC[16];
};
static_assert(sizeof(Gpr) == 16, "EE registers must preserve all 128 bits");

enum class Stop { Running, Break, Unsupported, AddressError, Exception, Budget, Cancelled, Blocked, Exited };
const char* stop_name(Stop reason);

enum class ExceptionMode { Stop, Vector };

// Immutable record of the most recent exception event, separate from CP0 edits.
struct ExceptionState {
    bool valid = false;
    u32 cause = 0;
    u32 epc = 0;
    u32 bad_vaddr = 0;
    u32 vector = 0;
    bool dispatched = false;
};

struct Cp0State {
    u32 status = 0; // Lab ELF reset, not the PS2 power-on/reset state.
    u32 cause = 0;
    u32 epc = 0;
    u32 bad_vaddr = 0;
    u32 error_epc = 0;
};

// EE CPU lab with explicit optional devices/MMU. No full PS2 system or timing.
class Cpu {
public:
    static constexpr u32 ram_size = 32u * 1024u * 1024u;
    // Selected flat lab mappings, not TLB/cache/accelerated-bus emulation.
    // Normalize only the two 32-MiB SDK RAM windows and existing KSEG aliases.
    static constexpr u32 canonical_address(u32 address) {
        const u32 window=address&0xfe000000u;
        if(window==0x20000000u||window==0x30000000u)return address&0x01ffffffu;
        return address>=0x80000000u&&address<0xc0000000u?address&0x1fffffffu:address;
    }
    static constexpr u32 scratch_base = 0x70000000;
    static constexpr u32 scratch_size = 16u * 1024u;
    static constexpr u32 rom_base = 0x1fc00000;
    static constexpr u32 rom_size = 4u * 1024u * 1024u;
    static constexpr u32 boot_entry = 0xbfc00000;
    static constexpr u32 intc_stat_address = 0x1000f000;
    static constexpr u32 intc_mask_address = 0x1000f010;
    static constexpr u32 status_exl = 1u << 1;
    static constexpr u32 status_erl = 1u << 2;
    static constexpr u32 status_bev = 1u << 22;
    static constexpr u32 fpu_condition = 1u << 23;
    Cpu();
    bool ready() const { return static_cast<bool>(ram_); }
    void reset(u32 entry = 0x00100000);
    // Selected reset-vector profile; requires an installed ROM. Not a full PS2 reset.
    bool reset_boot();
    // Host/DMA/HLE flat-bus access; native guest instructions translate separately.
    bool read(u32 address, unsigned bytes, u64& value) const;
    // Side-effect-free observer of the same RAM/ROM/HLE instruction sources.
    bool instruction_word(u32 address,u32& value) const;
    bool write(u32 address, unsigned bytes, u64 value);
    bool copy_to_ram(u32 address, const u8* bytes, std::size_t count);
    bool zero_ram(u32 address, std::size_t count);
    bool mapped(u32 address, std::size_t count) const;
    bool writable_mapped(u32 address, std::size_t count) const;
    bool main_ram_mapped(u32 address, std::size_t count) const;
    // Copies exactly 4 MiB, without resetting CPU/RAM. Failure is transactional.
    bool load_rom(const u8* bytes, std::size_t count);
    void clear_rom() { rom_.reset(); }
    bool has_rom() const { return static_cast<bool>(rom_); }
    u32 cp0_config() const { return cp0_config_; }
    u32 intc_status() const { return intc_status_; }
    u32 intc_mask() const { return intc_mask_; }
    bool intc_pending() const { return (intc_status_ & intc_mask_) != 0; }
    u32 dmac_pending() const;
    // Synthetic raw latch input; no live peripheral source routing is modeled.
    bool request_intc(unsigned bit);
    // Shared mailbox attachment survives CPU resets; bus reset is explicit.
    void attach_sif(const std::shared_ptr<SifRegisters>& bridge){sif_=bridge;}
    std::shared_ptr<SifRegisters> sif() const {return sif_;}
    void attach_sif0_dma(const std::shared_ptr<Sif0Dma>& device){sif0_dma_=device;}
    std::shared_ptr<Sif0Dma> sif0_dma() const {return sif0_dma_;}
    void attach_sif1_dma(const std::shared_ptr<Sif1Dma>& device){sif1_dma_=device;}
    std::shared_ptr<Sif1Dma> sif1_dma() const {return sif1_dma_;}
    void attach_gif(const std::shared_ptr<GifGs>& device){gif_=device;}
    std::shared_ptr<GifGs> gif() const {return gif_;}
    void attach_gif_dma(const std::shared_ptr<GifDma>& device);
    std::shared_ptr<GifDma> gif_dma() const {return gif_dma_;}
    void attach_bootstrap(const std::shared_ptr<BootstrapKernel>& kernel){bootstrap_=kernel;}
    std::shared_ptr<BootstrapKernel> bootstrap() const {return bootstrap_;}
    // Opt-in instruction-clock lab device; reset detaches the process clock.
    void attach_timers(const std::shared_ptr<EeTimers>& timers){timers_=timers;}
    std::shared_ptr<EeTimers> timers() const {return timers_;}
    // Opt-in global descriptor bank; reset detaches it. Bus mapping stays flat.
    void attach_tlb(const std::shared_ptr<EeTlb>& bank){tlb_=bank;}
    std::shared_ptr<EeTlb> tlb() const {return tlb_;}
    // Explicit guest-instruction MMU profile. Host/DMA/HLE read/write APIs
    // retain the flat lab bus; HLE bootstrap execution cannot enable MMU.
    bool set_native_mmu(bool enabled);
    bool native_mmu() const {return native_mmu_;}
    u32 cp0_context() const {return cp0_context_;}
    // Opt-in untimed GS control bank; CPU reset detaches it.
    void attach_gs_control(const std::shared_ptr<GsControl>& device){gs_control_=device;}
    std::shared_ptr<GsControl> gs_control() const {return gs_control_;}
    bool step();
    Stop run(u64 budget);

    struct { Gpr r[32]; } GPR{};
    Gpr HI{}, LO{};
    u32 fpr[32]{}; // Raw binary32 bits, including transfers and lab arithmetic.
    u32 fpu_acc = 0; // Separate COP1 accumulator; no fused arithmetic yet.
    u32 fcr31 = 0; // Lab reset; control flags and one COP1 condition bit.
    ExceptionState exception{};
    Cp0State cp0{};
    ExceptionMode exception_mode = ExceptionMode::Stop;
    u64 exception_count = 0;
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
    friend class BootstrapKernel;
    static bool physical(u32 address, std::size_t count, u32& offset);
    static bool rom_physical(u32 address, std::size_t count, u32& offset);
    static int intc_register(u32 address);
    static bool intc_access(u32 address, std::size_t count, int& reg, unsigned& shift);
    const u8* rom_instruction(u32 address) const;
    const u8* memory(u32 address, std::size_t count, bool writing = false) const;
    u8* memory(u32 address, std::size_t count);
    bool cop0_instruction(u32 instruction_pc);
    bool cop1_instruction(u32 instruction_pc);
    bool memory_instruction(unsigned opcode, u32 instruction_pc);
    bool mmi_instruction(u32 instruction_pc);
    void checked_arithmetic(unsigned destination, u64 left, u64 right, bool wide, bool subtract, u32 at);
    void raise(unsigned exception_code, u32 at, u32 address = 0, Stop reason = Stop::Exception,bool refill=false);
    struct MemoryFault {unsigned code=0;bool refill=false;};
    bool resolve_guest(u32 address,unsigned bytes,bool store,bool fetch,u32& bus,MemoryFault& fault) const;
    void memory_fault(const MemoryFault& fault,u32 at,u32 address);
    void fail(Stop reason, u32 instruction_pc, u32 address = 0);
    bool take_interrupt();
    // Decode one instruction; false also asks run() to recheck the raw line.
    bool execute_instruction();
    bool execute_native_instruction();
    bool instruction_in_delay_ = false;
    // Cached raw line uses existing padding before ram_; Status is checked live.
    bool intc_active_ = false;
    bool dmac_poll_ = false;
    std::unique_ptr<u8[]> ram_;
    std::unique_ptr<u8[]> rom_; // Optional read-only image; CPU reset preserves it.
    u8 scratch_[scratch_size]{};
    // Rare CP0 state follows scratchpad so hot CPU/RAM offsets stay unchanged.
    u32 cp0_config_ = 0x440;
    u32 intc_status_ = 0, intc_mask_ = 0;
    // Optional bus ownership follows rare state, preserving hot CPU offsets.
    std::shared_ptr<SifRegisters> sif_;
    std::shared_ptr<Sif0Dma> sif0_dma_;
    std::shared_ptr<GifGs> gif_;
    std::shared_ptr<GifDma> gif_dma_;
    std::shared_ptr<BootstrapKernel> bootstrap_; // Opt-in process state; reset detaches.
    std::shared_ptr<EeTimers> timers_;
    std::shared_ptr<EeTlb> tlb_;
    std::shared_ptr<Sif1Dma> sif1_dma_;
    std::shared_ptr<GsControl> gs_control_;
    u32 cp0_context_=0;
    bool native_mmu_=false;
};
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
struct IopCp0State {
    u32 status=0, cause=0, epc=0, bad_vaddr=0;
};

// Independent IOP lab with RAM, read-only ROM and selected CP0/exception operations.
// Selected INTC/IRQ support; no BIOS, peripheral timing, caches or EE scheduling.
class IopCpu {
public:
    static constexpr u32 ram_size=2u*1024u*1024u,window_size=8u*1024u*1024u;
    // Selected page-0 backing from the pinned PCSX2 IOP hardware window.
    static constexpr u32 local_base=0x1f800000,local_size=0x1000;
    static constexpr u32 lab_entry=0x00010000;
    static constexpr u32 rom_base=0x1fc00000,rom_size=4u*1024u*1024u,boot_entry=0xbfc00000;
    static constexpr u32 status_bev=1u<<22, prid=0x1f;
    static constexpr u32 intc_stat_address=0x1f801070,intc_mask_address=0x1f801074,intc_control_address=0x1f801078;
    static constexpr u32 cause_ip2=1u<<10;
    IopCpu();
    bool ready() const {return bool(ram_);}
    void reset(u32 entry=lab_entry);
    // Selected CPU reset profile; requires ROM. No devices/cache/EE scheduling.
    bool reset_boot();
    // Exact-size copy; rejection preserves the previous ROM and all CPU/RAM state.
    bool load_rom(const u8* bytes,std::size_t count);
    void clear_rom(){rom_.reset();}
    bool has_rom() const {return bool(rom_);}
    bool mapped(u32 address,std::size_t count) const;
    bool writable_mapped(u32 address,std::size_t count) const;
    bool main_ram_mapped(u32 address,std::size_t count) const;
    bool copy_to_ram(u32 address,const u8* bytes,std::size_t count);
    // Non-consuming host inspection. bus_read applies device read side effects.
    bool read(u32 address,unsigned bytes,u32& value) const;
    bool bus_read(u32 address,unsigned bytes,u32& value);
    bool write(u32 address,unsigned bytes,u32 value);
    bool request_intc(unsigned bit);
    void attach_sif(const std::shared_ptr<SifRegisters>& bridge){sif_=bridge;}
    std::shared_ptr<SifRegisters> sif() const {return sif_;}
    void attach_sif1_dma(const std::shared_ptr<Sif1Dma>& device){sif1_dma_=device;}
    std::shared_ptr<Sif1Dma> sif1_dma() const {return sif1_dma_;}
    u32 intc_status() const {return intc_status_;}
    u32 intc_mask() const {return intc_mask_;}
    u32 intc_control() const {return intc_control_;}
    bool intc_pending() const {return intc_control_!=0 && (intc_status_&intc_mask_)!=0;}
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
    static bool rom_physical(u32 address,std::size_t count,u32& offset);
    static bool local_physical(u32 address,std::size_t count,u32& offset);
    static int intc_register(u32 address);
    bool read_memory(u32 address,unsigned bytes,u32& value) const;
    void refresh_interrupt_line();
    void fail(Stop reason,u32 at,u32 address=0);
    void raise(unsigned exception_code,u32 at,u32 address=0,Stop reason=Stop::Exception);
    bool instruction_in_delay_=false;
    std::unique_ptr<u8[]> ram_;
    std::unique_ptr<u8[]> rom_;
    u32 intc_status_=0,intc_mask_=0,intc_control_=0;
    std::shared_ptr<SifRegisters> sif_;
    u8 local_[local_size]{};
    std::shared_ptr<Sif1Dma> sif1_dma_;
};
} // namespace vitasx2

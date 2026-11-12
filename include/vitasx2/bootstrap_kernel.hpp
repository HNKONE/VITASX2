// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/elf.hpp"
#include <array>
#include <utility>
namespace vitasx2 {
// Explicit HLE process bootstrap, not a BIOS, scheduler or generic syscall stub.
class BootstrapKernel {
public:
    static constexpr u32 context_bytes=0x2a0,argument_bytes=324;
    static constexpr u32 return_pc=0x1fff0000,return_opcode=(0x67c0du<<6)|0x0cu;
    static constexpr unsigned syscall_slots=256,max_depth=4;
    struct Root {
        bool active=false;
        u32 id=0,gp=0,stack_base=0,stack_size=0,stack_top=0,initial_sp=0,args=0,exit=0,priority=0;
    };
    struct Heap {bool active=false;u32 begin=0,end=0;};
    bool set_arguments(const std::vector<std::string>& args,std::string& error);
    bool call(Cpu& cpu,u32 instruction_pc,bool delay);
    const Root& root() const {return root_;}
    const Heap& heap() const {return heap_;}
    const ElfImage& image() const {return image_;}
    u64 handled_calls() const {return handled_;}
    u64 cache_syncs() const {return cache_syncs_;}
    u32 last_service() const {return last_service_;}
    u32 last_pc() const {return last_pc_;}
    unsigned argc() const {return argc_;}
    // One immutable instruction in the explicit HLE address space, not a BIOS.
    const u8* gate(u32 address,std::size_t bytes) const;
    u32 handler(unsigned id) const {return id<syscall_slots?handlers_[id]:0;}
    u64 table_updates() const {return table_updates_;}
    u64 dispatches() const {return dispatches_;}
    u64 returns() const {return returns_;}
    unsigned depth() const {return depth_;}
    unsigned peak_depth() const {return peak_depth_;}
private:
    friend class GraphicsElfSession;
    void set_image(ElfImage image){image_=std::move(image);}
    bool executable(u32 address) const;
    bool argument_storage(u32 address) const;
    bool callback_address(u32 address) const;
    bool enter(Cpu& cpu,u32 service,u32 at);
    bool leave(Cpu& cpu,bool delay);
    struct Frame {
        std::array<Gpr,32> gpr{};
        Gpr hi{},lo{};
        std::array<u32,32> fpr{};
        Cp0State cp0{};
        ExceptionState exception{};
        u64 exceptions=0;
        u32 pc=0,next_pc=0,sa=0,fcr31=0,fpu_acc=0,config=0,service=0,at=0;
    };
    ElfImage image_{};
    Root root_{};
    Heap heap_{};
    std::array<u8,argument_bytes> arguments_{};
    unsigned argc_=0;
    u64 handled_=0,cache_syncs_=0;
    u32 last_service_=0,last_pc_=0;
    std::array<u32,syscall_slots> handlers_{};
    std::array<Frame,max_depth> frames_{};
    unsigned depth_=0,peak_depth_=0;
    u64 table_updates_=0,dispatches_=0,returns_=0;
};
} // namespace vitasx2

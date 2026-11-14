// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/elf.hpp"
#include <array>
#include <utility>
namespace vitasx2 {
class SifRegisters;
// Explicit HLE process bootstrap, not a BIOS, scheduler or generic syscall stub.
class BootstrapKernel {
public:
    // Selected HLE kernel-entry state, installed once before guest execution.
    // IE, IM2/IM3, EIE and EDI; the guest may subsequently change all these bits.
    static constexpr u32 entry_status=0x00030c01;
    bool kernel_entry() const {return kernel_entry_;}
    static constexpr u32 context_bytes=0x2a0,argument_bytes=324;
    static constexpr u32 return_pc=0x1fff0000,return_opcode=(0x67c0du<<6)|0x0cu;
    static constexpr u32 interrupt_return_pc=0x1fff0010,interrupt_return_opcode=(0x68c0du<<6)|0x0cu;
    static constexpr u32 thread_exit_pc=0x1fff0020,thread_exit_opcode=(0x71c0du<<6)|0x0cu;
    static constexpr unsigned syscall_slots=256,max_depth=4;
    static constexpr unsigned intc_slots=32;
    struct IntcHandler {u32 id=0,cause=0,address=0,arg=0,gp=0;};
    static constexpr unsigned dmac_slots=32;
    using DmacHandler=IntcHandler;
    static constexpr unsigned semaphore_slots=32;
    struct Semaphore {u32 id=0,count=0,maximum=0,initial=0,option=0;};
    static constexpr unsigned thread_slots=8;
    enum class ThreadState:u32 {Running=1,Ready=2,Waiting=4,Dormant=16};
    struct Thread {
        u32 id=0,entry=0,stack_base=0,stack_size=0,gp=0,initial_priority=0,priority=0,argument=0,wait_semaphore=0;
        ThreadState state=ThreadState::Dormant;
        u64 order=0,wait_order=0,runs=0,blocks=0;
    };
    struct Root {
        bool active=false;
        u32 id=0,gp=0,stack_base=0,stack_size=0,stack_top=0,initial_sp=0,args=0,exit=0,priority=0;
    };
    struct Heap {bool active=false;u32 begin=0,end=0;};
    struct ProcessExit {
        bool enabled=false,complete=false;
        u32 code=0,pc=0,threads=0,semaphores=0,handlers=0;
        u64 instructions=0;
    };
    // Freeze the process policy before SetupThread; default remains unhandled.
    bool set_process_exit(bool enabled){if(root_.active||process_exit_.complete)return false;process_exit_.enabled=enabled;return true;}
    const ProcessExit& process_exit() const {return process_exit_;}
    bool set_arguments(const std::vector<std::string>& args,std::string& error);
    bool call(Cpu& cpu,u32 instruction_pc,bool delay);
    bool interrupt(Cpu& cpu,u32 lines);
    // A real owned DMAC completion may enter a callback while all threads wait.
    // The parked thread frames remain untouched until a guest signal wakes one.
    bool resume_blocked_interrupt(Cpu& cpu);
    void set_idle_timers(bool enabled){idle_timers_=enabled;}
    bool idle_timers() const {return idle_timers_;}
    // Explicit virtual time only while all threads wait; no CPU/PC execution.
    bool advance_idle(Cpu& cpu,u64 max_cycles,u64& advanced);
    u64 idle_cycles() const {return idle_cycles_;}
    u64 idle_advances() const {return idle_advances_;}
    void schedule(Cpu& cpu);
    const Root& root() const {return root_;}
    const Heap& heap() const {return heap_;}
    // Explicit process-local OSD2 word: English, component, 4:3, UTC.
    static constexpr u32 default_osd_config=0x00012018;
    u32 osd_config() const {return osd_config_;}
    u64 osd_reads() const {return osd_reads_;}
    u64 osd_writes() const {return osd_writes_;}
    static constexpr unsigned osd_extended_bytes=128;
    const std::array<u8,osd_extended_bytes>& osd_extended() const {return osd_extended_;}
    u64 osd_extended_reads() const {return osd_extended_reads_;}
    u64 osd_extended_writes() const {return osd_extended_writes_;}
    const std::array<u32,3>& sif_system() const {return sif_system_;}
    u64 sif_reads() const {return sif_reads_;}
    u64 sif_writes() const {return sif_writes_;}
    u32 sif_last_register() const {return sif_last_register_;}
    bool sif_attached(const Cpu& cpu) const {return sif_bridge_&&cpu.sif()==sif_bridge_;}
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
    u32 intc12_handler() const {return intc12_handler_;}
    u64 interrupt_updates() const {return interrupt_updates_;}
    u64 interrupts() const {return interrupts_;}
    u64 interrupt_returns() const {return interrupt_returns_;}
    bool interrupt_active() const {return interrupt_active_;}
    const IntcHandler* intc_handler(u32 id) const;
    const std::array<u32,intc_slots>& intc_order() const {return intc_order_;}
    unsigned intc_size() const {return intc_size_;}
    u64 intc_updates() const {return intc_updates_;}
    u64 intc_mask_changes() const {return intc_mask_changes_;}
    u64 list_interrupts() const {return list_interrupts_;}
    u64 list_returns() const {return list_returns_;}
    u64 list_callbacks() const {return list_callbacks_;}
    u64 list_callback_returns() const {return list_callback_returns_;}
    bool list_active() const {return interrupt_active_&&interrupt_general_;}
    bool timer3_active() const {return interrupt_active_&&!interrupt_general_&&!interrupt_dmac_;}
    bool dmac_active() const {return interrupt_active_&&interrupt_dmac_;}
    const DmacHandler* dmac_handler(u32 id) const;
    const std::array<u32,dmac_slots>& dmac_order() const {return dmac_order_;}
    unsigned dmac_size() const {return dmac_size_;}
    u64 dmac_updates() const {return dmac_updates_;}
    u64 dmac_mask_changes() const {return dmac_mask_changes_;}
    u64 dmac_interrupts() const {return dmac_interrupts_;}
    u64 dmac_returns() const {return dmac_returns_;}
    u64 dmac_callbacks() const {return dmac_callbacks_;}
    u64 dmac_callback_returns() const {return dmac_callback_returns_;}
    u32 interrupt_cause() const {return interrupt_active_?interrupt_cause_:0xffffffffu;}
    const std::array<Semaphore,semaphore_slots>& semaphores() const {return semaphores_;}
    const Semaphore* semaphore(u32 id) const;
    u64 semaphore_updates() const {return semaphore_updates_;}
    u64 semaphore_queries() const {return semaphore_queries_;}
    const std::array<Thread,thread_slots>& threads() const {return threads_;}
    const Thread* thread(u32 id) const;
    u32 current_thread() const {return current_thread_;}
    u64 context_switches() const {return context_switches_;}
    u64 thread_blocks() const {return thread_blocks_;}
    u64 thread_wakes() const {return thread_wakes_;}
    u64 blocked_stops() const {return blocked_stops_;}
    u32 thread_saved_pc(u32 id) const;
    u32 thread_saved_sp(u32 id) const;
    unsigned semaphore_waiters(u32 id) const;
private:
    friend class GraphicsElfSession;
    void set_image(ElfImage image){image_=std::move(image);}
    bool executable(u32 address) const;
    bool argument_storage(u32 address) const;
    bool callback_address(u32 address) const;
    bool enter(Cpu& cpu,u32 service,u32 at);
    bool leave(Cpu& cpu,bool delay);
    bool leave_interrupt(Cpu& cpu,bool delay);
    bool intc_call(Cpu& cpu,u32 service,u64& result);
    bool interrupt_list(Cpu& cpu,u32 pending);
    bool next_intc_callback(Cpu& cpu);
    bool dmac_call(Cpu& cpu,u32 service,u64& result);
    bool interrupt_dmac(Cpu& cpu,u32 pending);
    bool next_dmac_callback(Cpu& cpu);
    bool sif_call(Cpu& cpu,u32 service,u64& result);
    bool semaphore_call(Cpu& cpu,u32 service,u64& result);
    bool thread_call(Cpu& cpu,u32 service,u64& result);
    bool exit_process(Cpu& cpu,u32 instruction_pc);
    bool wait_semaphore(Cpu& cpu,u32 id);
    bool wake_semaphore(u32 id,u64 result);
    void initialize_root_thread(const Cpu& cpu);
    bool thread_stack(const Cpu& cpu,u32 base,u32 size) const;
    struct Frame {
        std::array<Gpr,32> gpr{};
        Gpr hi{},lo{};
        std::array<u32,32> fpr{};
        Cp0State cp0{};
        ExceptionState exception{};
        u64 exceptions=0;
        u32 pc=0,next_pc=0,sa=0,fcr31=0,fpu_acc=0,config=0,service=0,at=0;
        bool delay=false;
    };
    static void capture(Frame& frame,const Cpu& cpu);
    static void restore(const Frame& frame,Cpu& cpu);
    ElfImage image_{};
    bool kernel_entry_=false;
    Root root_{};
    Heap heap_{};
    ProcessExit process_exit_{};
    u32 osd_config_=default_osd_config;
    u64 osd_reads_=0,osd_writes_=0;
    std::array<u8,osd_extended_bytes> osd_extended_{};
    u64 osd_extended_reads_=0,osd_extended_writes_=0;
    std::shared_ptr<SifRegisters> sif_bridge_;
    std::array<u32,3> sif_system_{};
    u64 sif_reads_=0,sif_writes_=0;
    u32 sif_last_register_=0;
    std::array<u8,argument_bytes> arguments_{};
    unsigned argc_=0;
    u64 handled_=0,cache_syncs_=0;
    u32 last_service_=0,last_pc_=0;
    std::array<u32,syscall_slots> handlers_{};
    std::array<Frame,max_depth> frames_{};
    unsigned depth_=0,peak_depth_=0;
    u64 table_updates_=0,dispatches_=0,returns_=0;
    Frame interrupt_frame_{};
    u32 intc12_handler_=0;
    unsigned interrupt_depth_=0;
    bool interrupt_active_=false;
    u64 interrupt_updates_=0,interrupts_=0,interrupt_returns_=0;
    std::array<IntcHandler,intc_slots> intc_handlers_{};
    std::array<u32,intc_slots> intc_order_{},pending_handlers_{};
    unsigned intc_size_=0,pending_size_=0,pending_next_=0;
    u32 next_intc_id_=1,interrupt_cause_=12;
    bool interrupt_general_=false;
    u64 intc_updates_=0,intc_mask_changes_=0,list_interrupts_=0,list_returns_=0,list_callbacks_=0,list_callback_returns_=0;
    std::array<DmacHandler,dmac_slots> dmac_handlers_{};
    std::array<u32,dmac_slots> dmac_order_{},pending_dmac_{};
    unsigned dmac_size_=0,pending_dmac_size_=0,pending_dmac_next_=0;
    u32 next_dmac_id_=1;
    bool interrupt_dmac_=false,interrupt_idle_=false;
    bool idle_timers_=false;
    u64 idle_cycles_=0,idle_advances_=0;
    u64 dmac_updates_=0,dmac_mask_changes_=0,dmac_interrupts_=0,dmac_returns_=0,dmac_callbacks_=0,dmac_callback_returns_=0;
    std::array<Semaphore,semaphore_slots> semaphores_{};
    u32 next_semaphore_id_=1;
    u64 semaphore_updates_=0,semaphore_queries_=0;
    std::array<Thread,thread_slots> threads_{};
    std::array<Frame,thread_slots> thread_frames_{};
    u32 current_thread_=0,next_thread_id_=2;
    u64 thread_order_=0,thread_epoch_=0,context_switches_=0,thread_blocks_=0,thread_wakes_=0,blocked_stops_=0;
    bool schedule_pending_=false;
};
} // namespace vitasx2

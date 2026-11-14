// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
namespace vitasx2 {
bool BootstrapKernel::exit_process(Cpu& c,u32 at){
    if(!process_exit_.enabled||process_exit_.complete||c.bootstrap().get()!=this||c.stop!=Stop::Running
        ||!root_.active||current_thread_!=root_.id||!thread(current_thread_)
        ||thread(current_thread_)->state!=ThreadState::Running||depth_||interrupt_active_
        ||schedule_pending_||c.exception_count!=thread_epoch_||c.code!=12||!executable(at))return false;
    auto result=process_exit_;result.complete=true;result.code=c.GPR.r[4].UL[0];result.pc=at;result.instructions=c.instructions;
    for(auto& t:threads_)if(t.id){++result.threads;t.state=ThreadState::Dormant;t.wait_semaphore=0;}
    for(const auto& s:semaphores_)if(s.id)++result.semaphores;
    for(auto address:handlers_)if(address)++result.handlers;
    for(const auto& h:intc_handlers_)if(h.id)++result.handlers;
    for(const auto& h:dmac_handlers_)if(h.id)++result.handlers;
    if(intc12_handler_)++result.handlers;
    // Retire owned HLE resources. Keep device/RAM/framebuffer evidence intact;
    // this is a process-local terminal state, not BIOS/OSDSYS shutdown.
    thread_frames_={};frames_={};current_thread_=0;schedule_pending_=false;
    root_.active=false;heap_.active=false;semaphores_={};handlers_={};
    intc_handlers_={};intc_order_={};pending_handlers_={};intc_size_=pending_size_=pending_next_=0;intc12_handler_=0;
    dmac_handlers_={};dmac_order_={};pending_dmac_={};dmac_size_=pending_dmac_size_=pending_dmac_next_=0;
    process_exit_=result;c.fail(Stop::Exited,at);return true;
}
} // namespace vitasx2

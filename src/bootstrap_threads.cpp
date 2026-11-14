// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/ee_timers.hpp"
namespace vitasx2 {
namespace {
u32 canonical(u32 a){return Cpu::canonical_address(a);}
bool overlap(u32 a,u32 size,u32 b,u32 length){return u64(a)<u64(b)+length&&u64(b)<u64(a)+size;}
}
const BootstrapKernel::Thread* BootstrapKernel::thread(u32 id) const {
    if(id)for(const auto& t:threads_)if(t.id==id)return &t;
    return nullptr;
}
u32 BootstrapKernel::thread_saved_pc(u32 id) const {for(unsigned n=0;n<thread_slots;++n)if(id&&threads_[n].id==id)return thread_frames_[n].pc;return 0;}
u32 BootstrapKernel::thread_saved_sp(u32 id) const {for(unsigned n=0;n<thread_slots;++n)if(id&&threads_[n].id==id)return thread_frames_[n].gpr[29].UL[0];return 0;}
void BootstrapKernel::initialize_root_thread(const Cpu& c){
    threads_[0]={};auto& t=threads_[0];t.id=1;t.entry=image_.entry;t.stack_base=root_.stack_base;t.stack_size=root_.stack_size;t.gp=root_.gp;
    t.state=ThreadState::Running;t.runs=1;current_thread_=1;thread_epoch_=c.exception_count;
}
bool BootstrapKernel::thread_stack(const Cpu& c,u32 base,u32 size) const {
    if((base&15)||(size&15)||size<context_bytes+32||size>0x7fffffffu||u64(base)+size>0xffffffffu||!c.main_ram_mapped(base,size))return false;
    const u32 physical=canonical(base);const u64 end=u64(physical)+size;bool usable=physical>=image_.end;
    for(const auto& r:image_.ranges)if((r.flags&2)&&physical>=r.files_end&&end<=r.end)usable=true;
    if(!usable)return false;
    if(overlap(physical,size,canonical(root_.args),argument_bytes))return false;
    for(const auto& t:threads_)if(t.id&&overlap(physical,size,canonical(t.stack_base),t.stack_size))return false;
    return true;
}
bool BootstrapKernel::thread_call(Cpu& c,u32 service,u64& result){
    if(!root_.active||!current_thread_||depth_||interrupt_active_||c.exception_count!=thread_epoch_)return false;
    result=~u64(0);const u32 id=c.GPR.r[4].UL[0];
    if(service==32){
        if(!id||(id&3)||!c.main_ram_mapped(id,36)||next_thread_id_>0x7fffffffu)return true;
        u32 data[5]{};for(unsigned n=0;n<5;++n){u64 value=0;if(!c.read(id+4+n*4,4,value))return true;data[n]=u32(value);}
        if(!data[0]||!callback_address(data[0])||data[4]>127||!thread_stack(c,data[1],data[2]))return true;
        if(overlap(canonical(id),36,canonical(data[1]),data[2]))return true;
        for(unsigned n=1;n<thread_slots;++n)if(!threads_[n].id){
            auto& t=threads_[n];t={};t.id=next_thread_id_++;t.entry=data[0];t.stack_base=data[1];t.stack_size=data[2];t.gp=data[3];t.initial_priority=t.priority=data[4];
            result=t.id;return true;
        }
        return true;
    }
    if(service==43){
        if(id>127)return true;
        Thread* first=nullptr;
        for(auto& t:threads_)if(t.id&&t.priority==id&&(t.state==ThreadState::Ready||t.state==ThreadState::Running)){
            if(t.id==current_thread_){first=&t;break;}
            if(!first||t.order<first->order)first=&t;
        }
        if(first){first->state=ThreadState::Ready;first->order=++thread_order_;}
        result=id;schedule_pending_=true;return true;
    }
    for(unsigned n=0;n<thread_slots;++n){auto& t=threads_[n];
        if(!t.id||t.id!=(service==35?current_thread_:id))continue;
        if(service==33){
            if(t.id==1||t.id==current_thread_||t.state!=ThreadState::Dormant)return true;
            result=t.id;t={};thread_frames_[n]={};return true;
        }
        if(service==34){
            if(t.id==1||t.state!=ThreadState::Dormant||!c.main_ram_mapped(t.stack_base,t.stack_size))return true;
            auto& f=thread_frames_[n];f={};f.cp0=c.cp0;f.cp0.status&=~(Cpu::status_exl|Cpu::status_erl);f.exception=c.exception;f.exceptions=c.exception_count;f.config=c.cp0_config_;
            f.pc=t.entry;f.next_pc=f.pc+4;const u32 sp=t.stack_base+t.stack_size-32;
            f.gpr[29].UD[0]=f.gpr[30].UD[0]=u64(s64(s32(sp)));f.gpr[28].UD[0]=u64(s64(s32(t.gp)));f.gpr[31].UD[0]=thread_exit_pc;
            t.argument=c.GPR.r[5].UL[0];f.gpr[4].UD[0]=u64(s64(s32(t.argument)));
            t.priority=t.initial_priority;t.wait_semaphore=0;t.state=ThreadState::Ready;t.order=++thread_order_;
            result=t.id;schedule_pending_=true;return true;
        }
        if(service==35){t.state=ThreadState::Dormant;t.wait_semaphore=0;result=0;schedule_pending_=true;return true;}
        if(service==41){
            const u32 priority=c.GPR.r[5].UL[0];if(priority>127)return true;
            result=t.priority;t.priority=priority;if(t.id==1)root_.priority=priority;
            if(t.state==ThreadState::Ready)t.order=++thread_order_;
            schedule_pending_=true;return true;
        }
    }
    return true;
}
void BootstrapKernel::schedule(Cpu& c){
    if(!schedule_pending_||c.stop!=Stop::Running||depth_||interrupt_active_||c.delay_slot||c.exception_mode!=ExceptionMode::Stop
        ||(c.cp0.status&(Cpu::status_exl|Cpu::status_erl))||c.exception_count!=thread_epoch_)return;
    int current=-1,best=-1;
    for(unsigned n=0;n<thread_slots;++n){const auto& t=threads_[n];if(t.id&&t.id==current_thread_)current=int(n);
        if(t.id&&t.state==ThreadState::Ready&&(best<0||t.priority<threads_[best].priority||(t.priority==threads_[best].priority&&t.order<threads_[best].order)))best=int(n);
    }
    if(current>=0&&threads_[current].state==ThreadState::Running&&(best<0||threads_[current].priority<=threads_[best].priority)){schedule_pending_=false;return;}
    schedule_pending_=false;
    if(current>=0)capture(thread_frames_[current],c);
    if(best<0){current_thread_=0;++blocked_stops_;c.fail(Stop::Blocked,c.pc);return;}
    if(current>=0&&threads_[current].state==ThreadState::Running){threads_[current].state=ThreadState::Ready;threads_[current].order=++thread_order_;}
    const auto event=c.exception;restore(thread_frames_[best],c);c.exception=event;
    threads_[best].state=ThreadState::Running;++threads_[best].runs;
    if(current_thread_!=threads_[best].id)++context_switches_;
    current_thread_=threads_[best].id;
}
bool BootstrapKernel::resume_blocked_interrupt(Cpu& c){
    if(c.bootstrap().get()!=this||c.stop!=Stop::Blocked||!root_.active||current_thread_||depth_||interrupt_active_
        ||c.exception_mode!=ExceptionMode::Stop||c.exception_count!=thread_epoch_||c.delay_slot)return false;
    bool waiting=false;
    for(const auto& t:threads_)if(t.id){
        if(t.state==ThreadState::Ready||t.state==ThreadState::Running)return false;
        waiting |= t.state==ThreadState::Waiting;
    }
    if(!waiting)return false;
    if(c.intc_pending()){
        const u32 pending=c.intc_status_&c.intc_mask_;
        if(!idle_timers_||c.dmac_pending()||(pending&~0x1e00u)||(c.cp0.status&0x10407u)!=0x10401u)return false;
        // interrupt() validates the single-source owned callback before ack.
        c.stop=Stop::Running;if(!interrupt(c,0x400)){c.stop=Stop::Blocked;return false;}
    }else if((c.cp0.status&0x10807u)!=0x10801u||!interrupt_dmac(c,c.dmac_pending()))return false;
    interrupt_idle_=true;c.stop=Stop::Running;return true;
}
bool BootstrapKernel::advance_idle(Cpu& c,u64 maximum,u64& advanced){
    if(!maximum||!idle_timers_||c.bootstrap().get()!=this||c.stop!=Stop::Blocked||!root_.active||current_thread_||depth_||interrupt_active_
        ||c.exception_mode!=ExceptionMode::Stop||c.exception_count!=thread_epoch_||c.delay_slot||!c.timers()
        ||(c.cp0.status&0x10407u)!=0x10401u||c.intc_pending()||c.dmac_pending())return false;
    bool waiting=false;for(const auto& t:threads_)if(t.id){
        if(t.state==ThreadState::Ready||t.state==ThreadState::Running)return false;
        waiting |= t.state==ThreadState::Waiting;
    }
    if(!waiting)return false;
    u64 distance=0;const u32 next=c.timers()->next_irq(c.intc_mask_,distance);
    if(!next||(next&(next-1)))return false;
    bool owned=false;
    if(next==(1u<<12))owned=intc12_handler_&&callback_address(intc12_handler_);
    else for(const auto& h:intc_handlers_)if(h.id&&next==(1u<<h.cause)){
        if(!callback_address(h.address))return false;
        owned=true;
    }
    if(!owned)return false;
    const u64 delta=distance<maximum?distance:maximum;
    c.intc_status_|=c.timers()->advance(delta);c.intc_active_=c.intc_pending();
    idle_cycles_+=delta;++idle_advances_;advanced=delta;return true;
}
unsigned BootstrapKernel::semaphore_waiters(u32 id) const {
    unsigned count=0;for(const auto& t:threads_)if(t.id&&t.state==ThreadState::Waiting&&t.wait_semaphore==id)++count;return count;
}
bool BootstrapKernel::wait_semaphore(Cpu& c,u32 id){
    if(depth_||interrupt_active_||!current_thread_||c.exception_count!=thread_epoch_)return false;
    for(auto& t:threads_)if(t.id==current_thread_&&t.state==ThreadState::Running){
        t.state=ThreadState::Waiting;t.wait_semaphore=id;t.wait_order=++thread_order_;++t.blocks;++thread_blocks_;
        schedule_pending_=true;return true;
    }
    return false;
}
bool BootstrapKernel::wake_semaphore(u32 id,u64 result){
    int best=-1;for(unsigned n=0;n<thread_slots;++n){const auto& t=threads_[n];
        if(t.id&&t.state==ThreadState::Waiting&&t.wait_semaphore==id&&(best<0||t.wait_order<threads_[best].wait_order))best=int(n);
    }
    if(best<0)return false;
    auto& t=threads_[best];t.state=ThreadState::Ready;t.wait_semaphore=0;t.order=++thread_order_;
    thread_frames_[best].gpr[2].UD[0]=result;++thread_wakes_;schedule_pending_=true;return true;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
namespace vitasx2 {
const BootstrapKernel::IntcHandler* BootstrapKernel::intc_handler(u32 id) const {
    if(id)for(const auto& h:intc_handlers_)if(h.id==id)return &h;
    return nullptr;
}
bool BootstrapKernel::intc_call(Cpu& c,u32 service,u64& result){
    if(!root_.active)return false;
    const u32 cause=c.GPR.r[4].UL[0];result=~u64(0);
    if(cause>=15)return true;
    if(service==20||service==21||service==u32(-26)||service==u32(-27)){
        const u32 bit=1u<<cause;
        const bool enable=service==20||service==u32(-26);
        const bool changed=bool(c.intc_mask_&bit)!=enable;
        if(changed){c.write(Cpu::intc_mask_address,4,bit);++intc_mask_changes_;}
        result=changed?1:0;return true;
    }
    // Timer3's special kernel handler remains owned by SetSyscall(300).
    if(cause==12)return true;
    if(service==16){
        const u32 address=c.GPR.r[5].UL[0],next=c.GPR.r[6].UL[0],arg=c.GPR.r[7].UL[0];
        if(!address||!callback_address(address)||intc_size_==intc_slots||next_intc_id_>0x7fffffffu)return true;
        unsigned position=0;
        if(next==0xffffffffu)position=intc_size_;
        else if(next){
            while(position<intc_size_&&intc_order_[position]!=next)++position;
            if(position==intc_size_)return true;
        }
        // Every condition is checked before allocating a handle or linking it.
        for(auto& h:intc_handlers_)if(!h.id){
            h={next_intc_id_++,cause,address,arg,c.GPR.r[28].UL[0]};
            for(unsigned n=intc_size_;n>position;--n)intc_order_[n]=intc_order_[n-1];
            intc_order_[position]=h.id;++intc_size_;++intc_updates_;result=h.id;return true;
        }
        return true;
    }
    const u32 id=c.GPR.r[5].UL[0];
    for(auto& h:intc_handlers_)if(h.id&&h.id==id&&h.cause==cause){
        unsigned position=0;while(position<intc_size_&&intc_order_[position]!=id)++position;
        if(position==intc_size_)return true;
        for(unsigned n=position+1;n<intc_size_;++n)intc_order_[n-1]=intc_order_[n];
        intc_order_[--intc_size_]=0;h={};++intc_updates_;result=0;
        for(const auto& other:intc_handlers_)if(other.id&&other.cause==cause)++result;
        return true;
    }
    return true;
}
bool BootstrapKernel::interrupt_list(Cpu& c,u32 pending){
    if(!pending||(pending&(pending-1)))return false;
    u32 cause=0;while(!(pending&(1u<<cause)))++cause;
    if(cause>=15||cause==12)return false;
    unsigned count=0;std::array<u32,intc_slots> selected{};
    for(unsigned n=0;n<intc_size_;++n){
        const auto h=intc_handler(intc_order_[n]);
        if(h&&h->cause==cause){
            if(!callback_address(h->address))return false;
            selected[count++]=h->id;
        }
    }
    if(!count)return false;
    capture(interrupt_frame_,c);interrupt_depth_=depth_;interrupt_active_=interrupt_general_=true;interrupt_cause_=cause;
    pending_handlers_=selected;pending_size_=count;pending_next_=0;
    c.intc_status_&=~pending;c.intc_active_=c.intc_pending();
    ++list_interrupts_;next_intc_callback(c);c.code=0;return true;
}
bool BootstrapKernel::next_intc_callback(Cpu& c){
    while(pending_next_<pending_size_){
        const auto h=intc_handler(pending_handlers_[pending_next_++]);
        // New registrations wait for the next IRQ; removed handles cannot be
        // resurrected by slot reuse because process handles never repeat.
        if(!h)continue;
        restore(interrupt_frame_,c);c.cp0.status&=~0x1bu;
        c.GPR.r[4].UD[0]=interrupt_cause_;c.GPR.r[5].UD[0]=u64(s64(s32(h->arg)));
        // No native BIOS exception-frame address exists in this selected HLE ABI.
        c.GPR.r[6].UD[0]=0;c.GPR.r[28].UD[0]=u64(s64(s32(h->gp)));
        c.GPR.r[31].UD[0]=interrupt_return_pc;c.pc=h->address;c.next_pc=c.pc+4;c.delay_slot=false;
        ++list_callbacks_;return true;
    }
    return false;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/gif_dma.hpp"
namespace vitasx2 {
const BootstrapKernel::DmacHandler* BootstrapKernel::dmac_handler(u32 id) const {
    if(id)for(const auto& h:dmac_handlers_)if(h.id==id)return &h;
    return nullptr;
}
bool BootstrapKernel::dmac_call(Cpu& c,u32 service,u64& result){
    if(!root_.active||!c.gif_dma()||!c.gif_dma()->dmac()->has_sif0())return false;
    const u32 channel=c.GPR.r[4].UL[0];result=~u64(0);
    if(channel!=2&&channel!=5)return true;
    if(service==22||service==23||service==u32(-28)||service==u32(-29)){
        const u32 bit=1u<<(channel+16);const bool enable=service==22||service==u32(-28);
        const bool changed=bool(c.gif_dma()->status()&bit)!=enable;
        if(changed){c.write(GifDma::stat_address,4,bit);++dmac_mask_changes_;}
        result=changed?1:0;return true;
    }
    if(service==18){
        const u32 address=c.GPR.r[5].UL[0],next=c.GPR.r[6].UL[0],arg=c.GPR.r[7].UL[0];
        if(!address||!callback_address(address)||dmac_size_==dmac_slots||next_dmac_id_>0x7fffffffu)return true;
        unsigned position=0;
        if(next==0xffffffffu)position=dmac_size_;
        else if(next){
            while(position<dmac_size_&&dmac_order_[position]!=next)++position;
            if(position==dmac_size_)return true;
        }
        for(auto& h:dmac_handlers_)if(!h.id){
            h={next_dmac_id_++,channel,address,arg,c.GPR.r[28].UL[0]};
            for(unsigned n=dmac_size_;n>position;--n)dmac_order_[n]=dmac_order_[n-1];
            dmac_order_[position]=h.id;++dmac_size_;++dmac_updates_;result=h.id;return true;
        }
        return true;
    }
    const u32 id=c.GPR.r[5].UL[0];
    for(auto& h:dmac_handlers_)if(h.id&&h.id==id&&h.cause==channel){
        unsigned position=0;while(position<dmac_size_&&dmac_order_[position]!=id)++position;
        if(position==dmac_size_)return true;
        for(unsigned n=position+1;n<dmac_size_;++n)dmac_order_[n-1]=dmac_order_[n];
        dmac_order_[--dmac_size_]=0;h={};++dmac_updates_;result=0;
        for(const auto& other:dmac_handlers_)if(other.id&&other.cause==channel)++result;
        return true;
    }
    return true;
}
bool BootstrapKernel::interrupt_dmac(Cpu& c,u32 pending){
    if((pending!=4&&pending!=0x20)||!c.gif_dma())return false;
    const u32 channel=pending==4?2:5;unsigned count=0;std::array<u32,dmac_slots> selected{};
    for(unsigned n=0;n<dmac_size_;++n){
        const auto h=dmac_handler(dmac_order_[n]);
        if(h&&h->cause==channel){
            if(!callback_address(h->address))return false;
            selected[count++]=h->id;
        }
    }
    if(!count)return false;
    capture(interrupt_frame_,c);interrupt_depth_=depth_;interrupt_active_=interrupt_dmac_=true;interrupt_general_=false;interrupt_cause_=channel;
    pending_dmac_=selected;pending_dmac_size_=count;pending_dmac_next_=0;
    c.write(GifDma::stat_address,4,pending);++dmac_interrupts_;next_dmac_callback(c);c.code=0;return true;
}
bool BootstrapKernel::next_dmac_callback(Cpu& c){
    while(pending_dmac_next_<pending_dmac_size_){
        const auto h=dmac_handler(pending_dmac_[pending_dmac_next_++]);if(!h)continue;
        restore(interrupt_frame_,c);c.cp0.status&=~0x1bu;
        c.GPR.r[4].UD[0]=interrupt_cause_;c.GPR.r[5].UD[0]=u64(s64(s32(h->arg)));
        c.GPR.r[6].UD[0]=0;c.GPR.r[28].UD[0]=u64(s64(s32(h->gp)));
        c.GPR.r[31].UD[0]=interrupt_return_pc;c.pc=h->address;c.next_pc=c.pc+4;c.delay_slot=false;
        ++dmac_callbacks_;return true;
    }
    return false;
}
} // namespace vitasx2

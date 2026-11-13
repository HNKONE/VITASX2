// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sif0_dma.hpp"
#include "vitasx2/gif_dma.hpp"
#include <new>
namespace vitasx2 {
bool Sif0Dma::mapped(u32 address,std::size_t bytes){
    if(bytes!=4)return false;
    address=physical(address);
    return address==chcr_address||address==madr_address||address==qwc_address;
}
bool Sif0Dma::read(u32 address,unsigned bytes,u32& value) const {
    if(!mapped(address,bytes))return false;
    switch(physical(address)){case chcr_address:value=chcr_;break;case madr_address:value=madr_;break;case qwc_address:value=qwc_;break;default:return false;}
    ++reads_;return true;
}
bool Sif0Dma::write(u32 address,unsigned bytes,u32 value,const Cpu& c){
    if(!mapped(address,bytes)||!dmac_||!dmac_->has_sif0())return false;
    switch(physical(address)){
    case madr_address:if(armed()||(value&15)||value>Cpu::ram_size)return false;madr_=value;break;
    case qwc_address:if(armed()||value>max_qwc)return false;qwc_=value;break;
    case chcr_address:{
        // Selected normal/destination-chain, optional TIE, no DIR/ASP/TTE.
        if(value&0x0000fe7bu)return false;
        if(armed()&&(value&0x100))return false;
        if(value&0x100){
            if(c.sif0_dma().get()!=this||!c.gif_dma()||c.gif_dma()->dmac()!=dmac_)return false;
            if((value&4)?qwc_!=0:(!qwc_||!c.main_ram_mapped(madr_,std::size_t(qwc_)*16)))return false;
            ++starts_;
        }else if(armed())++stops_;
        chcr_=value;break;
    }
    default:return false;
    }
    ++writes_;return true;
}
bool Sif0Dma::receive(Cpu& c,const std::vector<Qword>& stream){
    if(!armed()||c.sif0_dma().get()!=this||!dmac_||dmac_->control()!=1||!c.gif_dma()||c.gif_dma()->dmac()!=dmac_
        ||stream.empty()||stream.size()>max_qwc+max_tags)return false;
    struct Write {u32 address;Qword data;};
    std::unique_ptr<Write[]> staged(new(std::nothrow) Write[max_qwc]);if(!staged)return false;
    unsigned count=0,consumed=0,tag_count=0;u32 final_madr=madr_,tag_bits=chcr_&0xffff0000u;
    auto payload=[&](u32 destination,unsigned qwc){
        if((destination&15)||destination>Cpu::ram_size||qwc>max_qwc-count||qwc>stream.size()-consumed
            ||(qwc&&!c.main_ram_mapped(destination,std::size_t(qwc)*16)))return false;
        for(unsigned n=0;n<qwc;++n)staged[count++]={destination+n*16,stream[consumed++]};
        final_madr=destination+qwc*16;return true;
    };
    if(!(chcr_&4)){
        if(!payload(madr_,qwc_)||consumed!=stream.size())return false;
    }else{
        bool ended=false;
        while(consumed<stream.size()&&tag_count<max_tags){
            const u64 tag=stream[consumed++].low;const u32 low=u32(tag),destination=u32(tag>>32);
            const unsigned id=(low>>28)&7,qwc=low&0xffff;
            // CNT and END only. CNTS needs D_STADR/stall control; SPR, PCE
            // and all reserved tag bits are outside this selected seam.
            if((low&0x0fff0000u)||(id!=1&&id!=7)||!payload(destination,qwc))return false;
            ++tag_count;tag_bits=low&0xffff0000u;
            if(id==7||((chcr_&0x80)&&(low&0x80000000u))){ended=true;break;}
        }
        if(!ended||consumed!=stream.size())return false;
    }
    // Every destination was preflighted as direct RAM. No source read,
    // allocation or fallible device operation remains after this boundary.
    for(unsigned n=0;n<count;++n){
        u8 bytes[16];for(unsigned b=0;b<8;++b){bytes[b]=u8(staged[n].data.low>>(8*b));bytes[b+8]=u8(staged[n].data.high>>(8*b));}
        c.copy_to_ram(staged[n].address,bytes,16);
    }
    madr_=final_madr;qwc_=0;chcr_=(chcr_&0x84u)|tag_bits;dmac_->complete_sif0();
    ++packets_;tags_+=tag_count;qwords_+=count;return true;
}
} // namespace vitasx2

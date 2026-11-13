// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/gif.hpp"
#include <new>
#include <utility>

namespace vitasx2 {
u32 GifDma::physical(u32 a){return a>=0x80000000u && a<0xc0000000u ? a&0x1fffffffu:a;}
bool GifDma::mapped(u32 a,std::size_t count) {
    if(count!=4)return false;
    a=physical(a);return a==chcr_address || a==madr_address || a==qwc_address || a==tadr_address || a==asr0_address || a==asr1_address || a==ctrl_address || a==stat_address;
}
bool GifDma::read(u32 a,unsigned bytes,u32& value) const {
    if(dmac_->initialization_mapped(a,bytes))return dmac_->read_initialization(a,bytes,value);
    if(!mapped(a,bytes))return false;
    switch(physical(a)) {
    case chcr_address:value=chcr_;break;case madr_address:value=madr_;break;case qwc_address:value=qwc_;break;
    case tadr_address:value=tadr_;break;
    case asr0_address:value=asr0_;break;case asr1_address:value=asr1_;break;
    case ctrl_address:value=control();break;case stat_address:value=status();break;default:return false;
    }return true;
}
bool GifDma::write(u32 a,unsigned bytes,u32 value,Cpu& cpu) {
    if(dmac_->initialization_mapped(a,bytes))return dmac_->write_initialization(a,bytes,value);
    if(!mapped(a,bytes))return false;
    switch(physical(a)) {
    case ctrl_address:return dmac_->write_control(value);
    case stat_address:return dmac_->write_status(value);
    case madr_address:if((value&15) || value>Cpu::ram_size)return false;madr_=value;return true;
    case tadr_address:if((value&15) || value>Cpu::ram_size)return false;tadr_=value;return true;
    case asr0_address:if((value&15) || value>Cpu::ram_size)return false;asr0_=value;return true;
    case asr1_address:if((value&15) || value>Cpu::ram_size)return false;asr1_=value;return true;
    case qwc_address:if(value>max_qwc)return false;qwc_=value;return true;
    case chcr_address:break;
    default:return false;
    }
    if(value==0 || value==1 || value==5){chcr_=value;return true;}
    const bool chain=value==0x105;
    // Chain resumes with preloaded QWC, deferred starts and normal zero-QWC
    // wrap remain outside the selected synchronous profile.
    if((value!=0x101 && !chain) || control()!=1 || !cpu.gif() || (chain ? qwc_!=0:qwc_==0))return false;
    // Stage the whole bounded request once. A late malformed GIF value must
    // not turn a failed CPU SW into a partially committed graphics transfer.
    const auto target=cpu.gif();std::unique_ptr<GifGs> staged;
    try{staged=std::make_unique<GifGs>(*target);}catch(const std::bad_alloc&){return false;}
    u32 delivered=0,final_madr=madr_,final_tadr=tadr_,final_chcr=1;unsigned read_tags=0;
    u32 stack[2]={asr0_,asr1_};unsigned depth=0,peak=0;
    auto send=[&](u32 source,u32 count){
        if((source&15) || source>Cpu::ram_size || count>max_qwc-delivered
            || (count && !cpu.main_ram_mapped(source,std::size_t(count)*16)))return false;
        for(u32 n=0;n<count;++n){u64 low,high;
            if(!cpu.read(source+n*16,8,low) || !cpu.read(source+n*16+8,8,high) || !staged->push(low,high))return false;
        }
        final_madr=source+count*16;delivered+=count;return true;
    };
    if(!chain){if(!send(madr_,qwc_))return false;}
    else {
        bool ended=false;
        while(read_tags<max_tags){
            if(!cpu.main_ram_mapped(final_tadr,16))return false;
            u64 tag;if(!cpu.read(final_tadr,8,tag))return false;
            const unsigned id=unsigned((tag>>28)&7);const u32 count=u32(tag&0xffff),addr=u32(tag>>32);
            // No PCE, IRQ, SPR or REFS stall handling. The selected CALL
            // stack has two entries; overflow rejects the whole request.
            // TTE is off: the high 64 tag bits never enter the GIF stream.
            if((tag&0x800000008fff0000ULL) || id==4 || (id==5 && depth==2)
                || (addr&15) || addr>Cpu::ram_size || ((id==1 || id==6 || id==7) && addr))return false;
            const u32 inline_data=final_tadr+16;
            if(!send(id==0 || id==3 ? addr:inline_data,count))return false;
            ++read_tags;
            switch(id){
            case 0:final_tadr+=16;ended=true;break;
            case 1:final_tadr=final_madr;break;
            case 2:final_tadr=addr;break;
            case 3:final_tadr=inline_data;break;
            case 5:stack[depth++]=final_madr;if(depth>peak)peak=depth;final_tadr=addr;break;
            case 6:
                if(!depth)ended=true; // Empty RET terminates, retaining TADR.
                else {--depth;final_tadr=stack[depth];stack[depth]=0;}
                break;
            case 7:ended=true;break; // END retains its tag address/stack.
            default:return false;
            }
            final_chcr=5 | (u32(tag)&0xffff0000u) | (depth<<4);
            if(ended)break;
        }
        if(!ended)return false; // Includes cycles and missing terminators.
    }
    *target=std::move(*staged);madr_=final_madr;tadr_=final_tadr;qwords_+=delivered;qwc_=0;chcr_=final_chcr;dmac_->complete_gif();++transfers_;
    if(chain){asr0_=stack[0];asr1_=stack[1];if(peak>peak_depth_)peak_depth_=peak;++chains_;tags_+=read_tags;}
    return true;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/gif.hpp"
#include <new>

namespace vitasx2 {
u32 GifDma::physical(u32 a){return a>=0x80000000u && a<0xc0000000u ? a&0x1fffffffu:a;}
bool GifDma::mapped(u32 a,std::size_t count) {
    if(count!=4)return false;
    a=physical(a);return a==chcr_address || a==madr_address || a==qwc_address || a==ctrl_address || a==stat_address;
}
bool GifDma::read(u32 a,unsigned bytes,u32& value) const {
    if(!mapped(a,bytes))return false;
    switch(physical(a)) {
    case chcr_address:value=chcr_;break;case madr_address:value=madr_;break;case qwc_address:value=qwc_;break;
    case ctrl_address:value=ctrl_;break;case stat_address:value=stat_;break;default:return false;
    }return true;
}
bool GifDma::write(u32 a,unsigned bytes,u32 value,Cpu& cpu) {
    if(!mapped(a,bytes))return false;
    switch(physical(a)) {
    case ctrl_address:if(value>1)return false;ctrl_=value;return true;
    case stat_address:if(value&~u32(4))return false;stat_ &= ~value;return true;
    case madr_address:if((value&15) || value>Cpu::ram_size)return false;madr_=value;return true;
    case qwc_address:if(value>max_qwc)return false;qwc_=value;return true;
    case chcr_address:break;
    default:return false;
    }
    if(value==0 || value==1){chcr_=value;return true;}
    // Selected normal RAM -> GIF start only. A disabled or zero-QWC start
    // rejects rather than approximating deferred DMA or the hardware wrap.
    if(value!=0x101 || ctrl_!=1 || !qwc_ || !cpu.gif() || !cpu.main_ram_mapped(madr_,std::size_t(qwc_)*16))return false;
    // Stage the whole bounded request once. A late malformed GIF value must
    // not turn a failed CPU SW into a partially committed graphics transfer.
    const auto target=cpu.gif();std::unique_ptr<GifGs> staged(new(std::nothrow) GifGs(*target));
    if(!staged)return false;
    for(u32 n=0;n<qwc_;++n){u64 low,high;
        if(!cpu.read(madr_+n*16,8,low) || !cpu.read(madr_+n*16+8,8,high) || !staged->push(low,high))return false;
    }
    *target=*staged;madr_+=qwc_*16;qwords_+=qwc_;qwc_=0;chcr_=1;stat_|=4;++transfers_;
    return true;
}
} // namespace vitasx2

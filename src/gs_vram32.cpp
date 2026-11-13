// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gs_vram32.hpp"
#include <algorithm>
namespace vitasx2 {
u32 GsVram32::address(u32 bp,u32 bw,u32 x,u32 y,bool depth){
    bp &= 0x3fff;bw &= 63;x &= 2047;y &= 2047;
    // Original bit packing, checked against PCSX2 GSTables' independent
    // blockTable32 and columnTable32. Page 64x32, block 8x8, column 8x2.
    const u32 page=((y>>5)*bw+(x>>6))*2048;
    const u32 block=((x>>3)&1)|((y>>2)&2)|((x>>2)&4)|((y>>1)&8)|((x>>1)&16);
    const u32 column=(x&1)|((y&1)<<1)|((x&6)<<1)|((y&6)<<3);
    // Z XOR applies AFTER adding BP, including non-page-aligned bases.
    return ((bp*64+page+block*64+column)^(depth?0x600u:0u))&(word_count-1);
}
void GsVram32::clear(){std::fill(words_.begin(),words_.end(),0);}
u32 GsVram32::checksum() const {
    u32 h=2166136261u;for(u32 p:words_)for(unsigned shift=0;shift<32;shift+=8){h^=(p>>shift)&255;h*=16777619u;}return h;
}
} // namespace vitasx2

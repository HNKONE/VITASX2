// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <vector>
namespace vitasx2 {
// Shared 4 MiB GS local memory. PSMCT32/24 and PSMZ32 word addressing.
// BP is in 256-byte blocks; BW in 64-pixel units. Fields are bus-sized.
class GsVram32 {
public:
    static constexpr u32 byte_size=4*1024*1024,word_count=byte_size/4;
    GsVram32():words_(word_count,0){}
    static u32 address(u32 bp,u32 bw,u32 x,u32 y,bool depth=false);
    u32 read(u32 bp,u32 bw,u32 x,u32 y,bool depth=false) const {return words_[address(bp,bw,x,y,depth)];}
    void write(u32 bp,u32 bw,u32 x,u32 y,u32 value,bool depth=false){words_[address(bp,bw,x,y,depth)]=value;}
    void write24(u32 bp,u32 bw,u32 x,u32 y,u32 value){auto& p=words_[address(bp,bw,x,y)];p=(p&0xff000000)|(value&0xffffff);}
    u32& word(u32 index){return words_[index&(word_count-1)];}
    const std::vector<u32>& words() const {return words_;}
    void clear();
    u32 checksum() const;
private:
    std::vector<u32> words_;
};
} // namespace vitasx2

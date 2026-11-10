// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif.hpp"
#include <algorithm>

namespace vitasx2 {
bool GifGs::port(u32 address) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    return address==fifo;
}
void GifGs::reset() {
    pixels_.fill(0xff000000);regs_.fill(0);regs_[1]=0xff000000;regs_[0x4c]=0x10000;
    regs_[0x40]=(u64(63)<<16)|(u64(63)<<48);
    remaining_=0;eop_=open_=vertex_=false;first_x_=first_y_=0;
    qwords_=tags_=packets_=writes_=vertices_=primitives_=pixel_writes_=0;
}
bool GifGs::push(u64 low,u64 high) {
    if(!remaining_) {
        const unsigned loops=unsigned(low&0x7fff),encoded=unsigned(low>>60),nreg=encoded ? encoded:16;
        // Only PACKED A+D, no PRE/PRIM or reserved tag command fields.
        if((low&0x0fffffffffff0000ULL) || loops>max_loops)return false;
        for(unsigned n=0;n<nreg;++n)if(((high>>(4*n))&15)!=0xe)return false;
        if(nreg<16 && (high>>(4*nreg)))return false;
        remaining_=loops*nreg;eop_=(low&0x8000)!=0;open_=true;++qwords_;++tags_;
        if(!remaining_ && eop_){++packets_;open_=false;}
        return true;
    }
    if((high&~u64(0xff)) || !write_register(u8(high),low))return false;
    ++qwords_;++writes_;--remaining_;
    if(!remaining_ && eop_){++packets_;open_=false;}
    return true;
}
void GifGs::pixel(int x,int y) {
    const u64 scissor=regs_[0x40];
    if(x<0 || y<0 || x>=int(width) || y>=int(height) || x<int(scissor&0x7ff) || x>int((scissor>>16)&0x7ff)
        || y<int((scissor>>32)&0x7ff) || y>int((scissor>>48)&0x7ff))return;
    const u32 mask=u32(regs_[0x4c]>>32);auto& target=pixels_[unsigned(y)*width+unsigned(x)];
    target=(target&mask)|(u32(regs_[1])&~mask);++pixel_writes_;
}
bool GifGs::write_register(u8 address,u64 value) {
    switch(address) {
    case 0:if(value!=0 && value!=6)return false;vertex_=false;break;
    case 1:break; // Raw RGBA; Q retained, unused without texturing.
    case 0x0f:return true; // Selected NOP.
    case 0x18:if((value&~0x0000ffff0000ffffULL) || (value&0x0000000f0000000fULL))return false;break;
    case 0x40:if(value&~0x07ff07ff07ff07ffULL)return false;break;
    case 0x47:if(value)return false;break; // All tests disabled.
    case 0x4c:if(u32(value)!=0x10000)return false;break; // FBP=0, FBW=1, PSMCT32.
    case 5: {
        if((value>>32) || (value&0x000f000fULL))return false; // Integer XY, zero Z only.
        const int x=(int(value&0xffff)-int(regs_[0x18]&0xffff))/16;
        const int y=(int((value>>16)&0xffff)-int((regs_[0x18]>>32)&0xffff))/16;
        ++vertices_;
        if(regs_[0]==0){pixel(x,y);++primitives_;}
        else if(!vertex_){first_x_=x;first_y_=y;vertex_=true;}
        else {
            // Integer, flat untextured sprite; upper edge excluded. Clamp
            // before loops so even extreme input performs at most 4096 writes.
            const int x0=std::max(0,std::min(first_x_,x)),x1=std::min(int(width),std::max(first_x_,x));
            const int y0=std::max(0,std::min(first_y_,y)),y1=std::min(int(height),std::max(first_y_,y));
            for(int yy=y0;yy<y1;++yy)for(int xx=x0;xx<x1;++xx)pixel(xx,yy);
            vertex_=false;++primitives_;
        }
        break;
    }
    default:return false;
    }
    regs_[address]=value;return true;
}
u32 GifGs::checksum() const {
    u32 hash=2166136261u;
    for(u32 p:pixels_)for(unsigned shift=0;shift<32;shift+=8){hash^=(p>>shift)&255;hash*=16777619u;}
    return hash;
}
} // namespace vitasx2

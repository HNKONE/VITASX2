// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif.hpp"
#include <algorithm>

namespace vitasx2 {
bool GifGs::port(u32 address) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    return address==fifo;
}
void GifGs::reset() {
    pixels_.fill(0xff000000);depth_.fill(0);regs_.fill(0);regs_[1]=0xff000000;regs_[0x4c]=0x10000;
    regs_[0x4e]=(u64(1)<<32)|2; // Fixed lab ZBP=2, PSMZ32, writes masked.
    regs_[0x40]=(u64(63)<<16)|(u64(63)<<48);
    regs_[0x42]=0x44;regs_[0x46]=1; // Lab reset: source-alpha over, clamp RGB.
    remaining_=pending_=0;eop_=open_=false;first_x_=first_y_=second_x_=second_y_=0;
    first_color_=second_color_=first_z_=second_z_=0;depth_writes_=0;
    nreg_=reg_index_=format_=0;descriptors_=0;ad_writes_=pre_updates_=reglist_writes_=0;
    qwords_=tags_=packets_=writes_=vertices_=primitives_=pixel_writes_=skipped_primitives_=blended_pixels_=0;
}
bool GifGs::push(u64 low,u64 high) {
    if(!remaining_) {
        const unsigned loops=unsigned(low&0x7fff),encoded=unsigned(low>>60),nreg=encoded ? encoded:16;
        const bool pre=(low&(u64(1)<<46))!=0;const unsigned prim=unsigned((low>>47)&0x7ff);
        const unsigned format=unsigned((low>>58)&3);
        // Keep reserved fields/other modes strict. PRE is applied only after
        // the entire header validates, and never for a zero-loop tag.
        if((low&0x00003fffffff0000ULL) || format>1 || loops>max_loops
            || (!format && ((!pre && prim) || (pre && !valid_register(0,prim)))))return false;
        for(unsigned n=0;n<nreg;++n){const unsigned reg=unsigned((high>>(4*n))&15);
            if(reg!=0 && reg!=1 && reg!=5 && reg!=0xd && reg!=0xf && !(format==0 && reg==0xe))return false;}
        if(nreg<16 && (high>>(4*nreg)))return false;
        if(!format && pre && loops){write_register(0,prim);++pre_updates_;}
        nreg_=nreg;reg_index_=0;descriptors_=high;format_=format;
        remaining_=loops*nreg;eop_=(low&0x8000)!=0;open_=true;++qwords_;++tags_;
        if(!remaining_ && eop_){++packets_;open_=false;}
        return true;
    }
    if(format_==1) {
        const unsigned values=remaining_>=2 ? 2:1;
        const unsigned first=unsigned((descriptors_>>(4*reg_index_))&15);
        const unsigned next=(reg_index_+1)%nreg_,second=unsigned((descriptors_>>(4*next))&15);
        // Preflight both independent raw values before either can draw or
        // alter state. An odd final high half is padding, never another tag.
        if(!valid_register(u8(first),low) || (values==2 && !valid_register(u8(second),high)))return false;
        write_register(u8(first),low);reg_index_=next;
        if(values==2){write_register(u8(second),high);reg_index_=(reg_index_+1)%nreg_;}
        remaining_-=values;writes_+=values;reglist_writes_+=values;++qwords_;
        if(!remaining_ && eop_){++packets_;open_=false;}
        return true;
    }
    const unsigned descriptor=unsigned((descriptors_>>(4*reg_index_))&15);
    if(!write_packed(descriptor,low,high))return false;
    if(descriptor==0xe)++ad_writes_;
    reg_index_=(reg_index_+1)%nreg_;
    ++qwords_;++writes_;--remaining_;
    if(!remaining_ && eop_){++packets_;open_=false;}
    return true;
}
bool GifGs::write_packed(unsigned descriptor,u64 low,u64 high) {
    switch(descriptor) {
    case 0: return !high && !(low&~u64(0x7ff)) && write_register(0,low);
    case 1: {
        constexpr u64 mask=0x000000ff000000ffULL;
        if((low&~mask) || (high&~mask))return false;
        const u32 rgba=u32(low&255)|(u32((low>>32)&255)<<8)|(u32(high&255)<<16)|(u32((high>>32)&255)<<24);
        // No STQ in this subset: packed Q is 1.0, independent of A+D RGBAQ.
        return write_register(1,(u64(0x3f800000)<<32)|rgba);
    }
    case 5:case 0xd:
        // Packed Z is bits 64..95, ADC is bit 111. XYZ3 always suppresses
        // this kick; remaining high padding stays strict.
        if((low&~0x0000ffff0000ffffULL) || (high&~(0xffffffffULL|(u64(1)<<47))))return false;
        return write_register(descriptor==0xd || (high&(u64(1)<<47)) ? 0xd:5,
            (low&0xffff)|(((low>>32)&0xffff)<<16)|(u64(u32(high))<<32));
    case 0xe:return !(high&~u64(0xff)) && write_register(u8(high),low);
    case 0xf:return true;
    default:return false;
    }
}
void GifGs::pixel(int x,int y,u32 rgba,u32 z) {
    const u64 scissor=regs_[0x40];
    if(x<0 || y<0 || x>=int(width) || y>=int(height) || x<int(scissor&0x7ff) || x>int((scissor>>16)&0x7ff)
        || y<int((scissor>>32)&0x7ff) || y>int((scissor>>48)&0x7ff))return;
    u32 mask=u32(regs_[0x4c]>>32);auto& target=pixels_[unsigned(y)*width+unsigned(x)];
    const u64 test=regs_[0x47];
    bool color_write=true,depth_write=(test&0x10000) && !(regs_[0x4e]&(u64(1)<<32));
    // PSMCT32 DATE compares the previous framebuffer alpha MSB. AFAIL
    // cannot rescue a destination-alpha rejection; FBA applies only later.
    if((test&0x4000) && (target>>31)!=unsigned((test>>15)&1))return;
    if(test&1){
        const unsigned a=rgba>>24,ref=unsigned((test>>4)&255);
        bool pass=false;
        switch((test>>1)&7){
        case 0:break; // NEVER
        case 1:pass=true;break; // ALWAYS
        case 2:pass=a<ref;break;
        case 3:pass=a<=ref;break;
        case 4:pass=a==ref;break;
        case 5:pass=a>=ref;break;
        case 6:pass=a>ref;break;
        case 7:pass=a!=ref;break;
        }
        // AFAIL independently selects color and depth writes. The Z test
        // still gates both outputs, even when ZMSK prevents depth updates.
        if(!pass){
            const unsigned fail=unsigned((test>>12)&3);
            if(fail==0)return;
            if(fail==2)color_write=false;
            else depth_write=false;
            if(fail==3)mask|=0xff000000u; // RGB_ONLY preserves destination alpha.
        }
    }
    if(test&0x10000){
        const u32 old=depth_[unsigned(y)*width+unsigned(x)];
        switch((test>>17)&3){
        case 0:return; // NEVER
        case 1:break; // ALWAYS
        case 2:if(z<old)return;break; // Unsigned GEQUAL, reverse Z.
        case 3:if(z<=old)return;break; // GREATER
        }
    }
    if(depth_write){depth_[unsigned(y)*width+unsigned(x)]=z;++depth_writes_;}
    if(!color_write)return;
    if((regs_[0]&0x40) && (!regs_[0x49] || (rgba&0x80000000u))){
        const u64 alpha=regs_[0x42];
        const unsigned a=unsigned(alpha&3),b=unsigned((alpha>>2)&3),c=unsigned((alpha>>4)&3),d=unsigned((alpha>>6)&3);
        const int factor=c==0 ? int(rgba>>24):c==1 ? int(target>>24):int((alpha>>32)&255);
        u32 result=rgba&0xff000000u; // GS color blending does not blend alpha.
        for(unsigned shift=0;shift<24;shift+=8){
            const int input[]={int((rgba>>shift)&255),int((target>>shift)&255),0};
            const int product=(input[a]-input[b])*factor;
            // Defined floor division: C++ signed division alone chops toward
            // zero, whereas the selected GS equation uses an arithmetic shift.
            const int scaled=product>=0 ? product/128:-((-product+127)/128);
            const int value=scaled+input[d];
            const u32 channel=regs_[0x46] ? u32(std::clamp(value,0,255)):(u32(value)&255);
            result|=channel<<shift;
        }
        rgba=result;++blended_pixels_;
    }
    if(regs_[0x4a])rgba|=0x80000000u; // FBA never changes TEST/PABE inputs.
    target=(target&mask)|(rgba&~mask);++pixel_writes_;
}
void GifGs::triangle(int x,int y,u32 z) {
    int ax=first_x_,ay=first_y_,bx=second_x_,by=second_y_,cx=x,cy=y;
    u32 ac=first_color_,bc_color=second_color_,cc=u32(regs_[1]);
    u32 az=first_z_,bz=second_z_,cz=z;
    auto edge=[](int x0,int y0,int x1,int y1,int px,int py)->s64{
        return s64(x1-x0)*(py-y0)-s64(y1-y0)*(px-x0);
    };
    const s64 area=edge(ax,ay,bx,by,cx,cy);
    if(!area)return;
    if(area<0){std::swap(bx,cx);std::swap(by,cy);std::swap(bc_color,cc);std::swap(bz,cz);}
    const bool interpolate=(regs_[0]&8)!=0;
    const u64 denominator=u64(area<0 ? -area:area)*4;
    const int x0=std::max(0,std::min({ax,bx,cx})),x1=std::min(int(width),std::max({ax,bx,cx}));
    const int y0=std::max(0,std::min({ay,by,cy})),y1=std::min(int(height),std::max({ay,by,cy}));
    // Integer lab raster policy: pixel centers and a top/left-inclusive
    // edge rule in screen Y-down coordinates. No GS subpixel accuracy claim.
    auto top_left=[](int x0,int y0,int x1,int y1){return y1<y0 || (y1==y0 && x1>x0);};
    const bool ab=top_left(ax,ay,bx,by),bc=top_left(bx,by,cx,cy),ca=top_left(cx,cy,ax,ay);
    for(int yy=y0;yy<y1;++yy)for(int xx=x0;xx<x1;++xx){
        const int px=xx*2+1,py=yy*2+1;
        const s64 e0=edge(ax*2,ay*2,bx*2,by*2,px,py),e1=edge(bx*2,by*2,cx*2,cy*2,px,py),e2=edge(cx*2,cy*2,ax*2,ay*2,px,py);
        if((e0>0 || (!e0 && ab)) && (e1>0 || (!e1 && bc)) && (e2>0 || (!e2 && ca))){
            // Depth interpolation is independent of IIP color shading.
            // Nonnegative weights sum to denominator, keeping u64 exact.
            const u32 zz=u32((u64(e1)*az+u64(e2)*bz+u64(e0)*cz)/denominator);
            if(!interpolate){pixel(xx,yy,u32(regs_[1]),zz);continue;}
            // Nonnegative pixel-center barycentrics. Each raw RGBA channel
            // uses exact unsigned integer division toward zero (floor here).
            // Q and GS registers are not modified by the pixel shader.
            u32 rgba=0;
            for(unsigned shift=0;shift<32;shift+=8){
                const u64 sum=u64(e1)*((ac>>shift)&255)+u64(e2)*((bc_color>>shift)&255)+u64(e0)*((cc>>shift)&255);
                rgba|=u32(sum/denominator)<<shift;
            }
            pixel(xx,yy,rgba,zz);
        }
    }
}
void GifGs::line(int x,int y,u32 z) {
    const int dx=x-first_x_,dy=y-first_y_;
    const unsigned ax=unsigned(dx<0 ? -dx:dx),ay=unsigned(dy<0 ? -dy:dy);
    const unsigned steps=std::max(ax,ay);
    if(!steps)return;
    // Integer lab policy: include the start and exclude the terminal endpoint.
    // Round the nonnegative minor displacement to nearest, ties away from the
    // start. Signed direction is applied afterwards; no host float is used.
    // Integer XY/offset bounds imply at most 8190 iterations and 64 writes.
    for(unsigned n=0;n<steps;++n){
        const int xx=first_x_+(dx<0 ? -1:1)*int((u64(ax)*n+steps/2)/steps);
        const int yy=first_y_+(dy<0 ? -1:1)*int((u64(ay)*n+steps/2)/steps);
        const u32 zz=u32((u64(steps-n)*first_z_+u64(n)*z)/steps);
        if(!(regs_[0]&8)){pixel(xx,yy,u32(regs_[1]),zz);continue;}
        u32 rgba=0;const u32 last=u32(regs_[1]);
        for(unsigned shift=0;shift<32;shift+=8){
            const u64 sum=u64(steps-n)*((first_color_>>shift)&255)+u64(n)*((last>>shift)&255);
            rgba|=u32(sum/steps)<<shift;
        }
        pixel(xx,yy,rgba,zz);
    }
}
bool GifGs::valid_register(u8 address,u64 value) {
    switch(address) {
    case 0:{const u64 base=value&~u64(0x40);return base<=6 || (base>=9 && base<=13);}
    case 1:case 0x0f:return true;
    case 0x18:return !(value&~0x0000ffff0000ffffULL) && !(value&0x0000000f0000000fULL);
    case 0x40:return !(value&~0x07ff07ff07ff07ffULL);
    case 0x42:return !(value&~0x000000ff000000ffULL) && (value&3)!=3 && ((value>>2)&3)!=3 && ((value>>4)&3)!=3 && ((value>>6)&3)!=3;
    case 0x46:case 0x49:case 0x4a:return value<=1;
    case 0x47:return !(value&~u64(0x7ffff)); // Alpha and selected Z tests.
    case 0x4c:return u32(value)==0x10000;
    case 0x4e:return u32(value)==2 && !(value&~((u64(1)<<32)|u64(2)));
    case 5:case 0xd:return !(value&0x000f000fULL);
    default:return false;
    }
}
bool GifGs::write_register(u8 address,u64 value) {
    if(!valid_register(address,value))return false;
    switch(address) {
    case 0:pending_=0;break;
    case 1:break; // Raw RGBA; Q retained, unused without texturing.
    case 0x0f:return true; // Selected NOP.
    case 0x18:case 0x40:case 0x42:case 0x46:case 0x47:case 0x49:case 0x4a:case 0x4c:case 0x4e:break;
    case 5:case 0xd:
        vertex(value,address==0xd);
        // XYZ2/XYZ3 feed the same current coordinate latch. Suppression is
        // per kick, never a persistent flag in that latch or cached vertices.
        regs_[5]=value;return true;
    default:return false;
    }
    regs_[address]=value;return true;
}
void GifGs::vertex(u64 value,bool skip) {
    const int x=(int(value&0xffff)-int(regs_[0x18]&0xffff))/16;
    const int y=(int((value>>16)&0xffff)-int((regs_[0x18]>>32)&0xffff))/16;
    const u32 z=u32(value>>32);
    ++vertices_;
    if((regs_[0]&7)==0){if(skip)++skipped_primitives_;else pixel(x,y,u32(regs_[1]),z);++primitives_;}
    else if(!pending_){first_x_=x;first_y_=y;first_color_=u32(regs_[1]);first_z_=z;pending_=1;}
    else if((regs_[0]&7)==1 || (regs_[0]&7)==2){
        if(skip)++skipped_primitives_;else line(x,y,z);
        ++primitives_;
        if((regs_[0]&7)==1)pending_=0;
        else {first_x_=x;first_y_=y;first_color_=u32(regs_[1]);first_z_=z;}
    }
    else if((regs_[0]&7)>=3 && (regs_[0]&7)<=5){
        if(pending_==1){second_x_=x;second_y_=y;second_color_=u32(regs_[1]);second_z_=z;pending_=2;}
        else {
            if(skip)++skipped_primitives_;else triangle(x,y,z);
            ++primitives_;
            const unsigned kind=unsigned(regs_[0]&7);
            if(kind==3)pending_=0;
            else {
                // Strip: retain the latest edge. Fan: retain the hub and
                // latest rim vertex. Advance even after zero-area/clipped
                // triangles, with colors paired to their positions.
                if(kind==4){first_x_=second_x_;first_y_=second_y_;first_color_=second_color_;first_z_=second_z_;}
                second_x_=x;second_y_=y;second_color_=u32(regs_[1]);second_z_=z;
            }
        }
    }
    else {
        // Integer, flat untextured sprite; upper edge excluded. Clamp
        // before loops so even extreme input performs at most 4096 writes.
        const int x0=std::max(0,std::min(first_x_,x)),x1=std::min(int(width),std::max(first_x_,x));
        const int y0=std::max(0,std::min(first_y_,y)),y1=std::min(int(height),std::max(first_y_,y));
        if(skip)++skipped_primitives_;
        else for(int yy=y0;yy<y1;++yy)for(int xx=x0;xx<x1;++xx)pixel(xx,yy,u32(regs_[1]),z);
        pending_=0;++primitives_;
    }
}
u32 GifGs::checksum() const {
    u32 hash=2166136261u;
    for(u32 p:pixels_)for(unsigned shift=0;shift<32;shift+=8){hash^=(p>>shift)&255;hash*=16777619u;}
    return hash;
}
u32 GifGs::depth_checksum() const {
    u32 hash=2166136261u;
    for(u32 z:depth_)for(unsigned shift=0;shift<32;shift+=8){hash^=(z>>shift)&255;hash*=16777619u;}
    return hash;
}
} // namespace vitasx2

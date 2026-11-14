// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gif.hpp"
#include <algorithm>

namespace vitasx2 {
namespace {
constexpr u64 texture_config=u64(128)|(u64(1)<<14)|(u64(6)<<26)|(u64(6)<<30)|(u64(1)<<35);
constexpr u64 upload_config=(u64(128)<<32)|(u64(1)<<48);
constexpr u64 upload24_config=upload_config|(u64(1)<<56);
constexpr u64 copy_config=upload_config|u64(128)|(u64(1)<<16);
constexpr u64 copy24_config=copy_config|(u64(1)<<24)|(u64(1)<<56);
unsigned texture_axis(int coordinate,unsigned mode,unsigned minimum,unsigned maximum,unsigned size){
    // Bilinear half-texel adjustment can produce a -1 neighbor.
    const unsigned c=unsigned(coordinate);
    switch(mode){
    case 0:return c&(size-1); // REPEAT: TEX0 logical power-of-two size.
    case 1:return unsigned(std::clamp(coordinate,0,int(size)-1)); // CLAMP.
    case 2:return unsigned(std::clamp(coordinate,int(minimum),int(maximum))); // REGION_CLAMP.
    default:return (c&minimum)|maximum; // REGION_REPEAT: AND mask / OR fix.
    }
}
int floor16(int value){return value>=0 ? value/16:-((-value+15)/16);}
}
bool GifGs::port(u32 address) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    return address==fifo;
}
void GifGs::reset() {
    if(vram_)vram_->clear();
    vram_uploads_=0;
    pixels_.fill(0xff000000);depth_.fill(0);texture_.fill(0);
    image_qwords_=uploaded_pixels_=texture_uploads_=texture_samples_=0;
    texture_copies_=copied_texels_=depth_writes_=0;
    ad_writes_=pre_updates_=reglist_writes_=0;
    qwords_=tags_=packets_=writes_=vertices_=primitives_=pixel_writes_=skipped_primitives_=blended_pixels_=0;
    soft_reset();
}
void GifGs::soft_reset() {
    regs_.fill(0);regs_[1]=0xff000000;regs_[0x4c]=0x10000;
    regs_[6]=texture_config|(u64(1)<<34);regs_[8]=5; // Fixed 64x64 nearest/clamped DECAL slot.
    upload_x_=upload_y_=upload_width_=upload_total_=upload_done_=0;upload_active_=false;
    upload_bp_=upload_bw_=upload_psm_=0;
    upload_partial_bytes_=upload_partial_rgb_=0;first_u_=first_v_=second_u_=second_v_=0;
    regs_[0x4e]=(u64(1)<<32)|2; // Fixed lab ZBP=2, PSMZ32, writes masked.
    regs_[0x40]=(u64(63)<<16)|(u64(63)<<48);
    regs_[0x42]=0x44;regs_[0x46]=1; // Lab reset: source-alpha over, clamp RGB.
    remaining_=pending_=0;eop_=open_=false;first_x_=first_y_=second_x_=second_y_=0;
    first_color_=second_color_=first_z_=second_z_=0;
    first_fog_=second_fog_=0;
    regs_[0x1a]=1; // PRIM supplies attributes until PRMODECONT.AC is cleared.
    nreg_=reg_index_=format_=0;descriptors_=0;
}
bool GifGs::push(u64 low,u64 high) {
    if(!remaining_) {
        const unsigned loops=unsigned(low&0x7fff),encoded=unsigned(low>>60),nreg=encoded ? encoded:16;
        const bool pre=(low&(u64(1)<<46))!=0;const unsigned prim=unsigned((low>>47)&0x7ff);
        const unsigned format=unsigned((low>>58)&3);
        if(format==2){
            // Selected IMAGE headers have only NLOOP/EOP/FLG. NREG/PRE,
            // PRIM and descriptors are not interpreted as register data.
            const unsigned bytes=(upload_total_-upload_done_)*(upload_24bit() ? 3u:4u)-upload_partial_bytes_;
            if(loops>max_loops || (low&~((u64(2)<<58)|u64(0xffff))) || high
                || (loops && (!upload_active_ || loops>(bytes+15)/16)))return false;
            remaining_=loops;nreg_=reg_index_=0;descriptors_=0;format_=2;
            eop_=(low&0x8000)!=0;open_=true;++qwords_;++tags_;
            if(!remaining_ && eop_){++packets_;open_=false;}return true;
        }
        // Keep reserved fields/other modes strict. PRE is applied only after
        // the entire header validates, and never for a zero-loop tag.
        if((low&0x00003fffffff0000ULL) || format>1 || loops>max_loops
            || (!format && ((!pre && prim) || (pre && !valid_register(0,prim)))))return false;
        for(unsigned n=0;n<nreg;++n){const unsigned reg=unsigned((high>>(4*n))&15);
            if(reg!=0 && reg!=1 && reg!=3 && reg!=4 && reg!=5 && reg!=0xa && reg!=0xc && reg!=0xd && reg!=0xf && !(format==0 && reg==0xe))return false;}
        if(nreg<16 && (high>>(4*nreg)))return false;
        if(!format && pre && loops){write_register(0,prim);++pre_updates_;}
        nreg_=nreg;reg_index_=0;descriptors_=high;format_=format;
        remaining_=loops*nreg;eop_=(low&0x8000)!=0;open_=true;++qwords_;++tags_;
        if(!remaining_ && eop_){++packets_;open_=false;}
        return true;
    }
    if(format_==2){
        if(!upload_active_)return false;
        if(upload_24bit()){
            const unsigned bytes=std::min(16u,(upload_total_-upload_done_)*3-upload_partial_bytes_);
            for(unsigned n=0;n<bytes;++n){
                const u32 byte=u32((n<8 ? low:high)>>(8*(n&7)))&255;
                upload_partial_rgb_|=byte<<(8*upload_partial_bytes_++);
                if(upload_partial_bytes_==3){
                    upload_pixel(upload_done_,upload_partial_rgb_);
                    ++upload_done_;++uploaded_pixels_;upload_partial_bytes_=upload_partial_rgb_=0;
                }
            }
        }else{
            const unsigned count=std::min(4u,upload_total_-upload_done_);
            for(unsigned n=0;n<count;++n){
                const unsigned p=upload_done_+n;
                const u32 rgba=u32((n<2 ? low:high)>>(32*(n&1)));
                upload_pixel(p,rgba);
            }
            upload_done_+=count;uploaded_pixels_+=count;
        }
        ++image_qwords_;++qwords_;--remaining_;
        if(upload_done_==upload_total_){upload_active_=false;if(shared_uploads())++vram_uploads_;else ++texture_uploads_;}
        if(!remaining_ && eop_){++packets_;open_=false;}return true;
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
    case 3:
        if(high || (low&~0x00003fff00003fffULL))return false;
        return write_register(3,(low&0x3fff)|(((low>>32)&0x3fff)<<16));
    case 4:case 0xc:
        // PACKED XYZF: Z is bits 68..91, F 100..107, ADC 111.
        if((low&~0x0000ffff0000ffffULL)
            || (high&~((u64(0xffffff)<<4)|(u64(255)<<36)|(u64(1)<<47))))return false;
        return write_register(descriptor==0xc || (high&(u64(1)<<47)) ? 0xc:4,
            (low&0xffff)|(((low>>32)&0xffff)<<16)|(((high>>4)&0xffffff)<<32)|(((high>>36)&255)<<56));
    case 5:case 0xd:
        // Packed Z is bits 64..95, ADC is bit 111. XYZ3 always suppresses
        // this kick; remaining high padding stays strict.
        if((low&~0x0000ffff0000ffffULL) || (high&~(0xffffffffULL|(u64(1)<<47))))return false;
        return write_register(descriptor==0xd || (high&(u64(1)<<47)) ? 0xd:5,
            (low&0xffff)|(((low>>32)&0xffff)<<16)|(u64(u32(high))<<32));
    case 0xa:
        if(low || (high&~(u64(255)<<36)))return false;
        return write_register(0xa,((high>>36)&255)<<56);
    case 0xe:return !(high&~u64(0xff)) && write_register(u8(high),low);
    case 0xf:return true;
    default:return false;
    }
}
bool GifGs::upload_24bit() const {return shared_uploads()?upload_psm_==1:regs_[0x50]==upload24_config;}
void GifGs::upload_pixel(unsigned index,u32 value){
    const unsigned x=upload_x_+index%upload_width_,y=upload_y_+index/upload_width_;
    if(shared_uploads()){
        if(upload_24bit())vram_->write24(upload_bp_,upload_bw_,x,y,value);
        else vram_->write(upload_bp_,upload_bw_,x,y,value);
    }else{
        auto& target=texture_[y*width+x];
        target=upload_24bit()?(target&0xff000000u)|(value&0xffffffu):value;
    }
}
u32 GifGs::sample_texture(int u,int v) const {
    const u64 clamp=regs_[8];
    const unsigned tw=1u<<unsigned((regs_[6]>>26)&15),th=1u<<unsigned((regs_[6]>>30)&15);
    const auto fetch=[&](int x,int y){
        const unsigned tu=texture_axis(x,unsigned(clamp&3),unsigned((clamp>>4)&1023),unsigned((clamp>>14)&1023),tw);
        const unsigned tv=texture_axis(y,unsigned((clamp>>2)&3),unsigned((clamp>>24)&1023),unsigned((clamp>>34)&1023),th);
        const u32 raw=texture_[tv*width+tu];
        if(!(regs_[6]&(u64(1)<<20)))return raw;
        // PSMCT24 shares word addressing with PSMCT32. Expand each
        // fetched texel before filtering; the stored high byte is ignored.
        const u32 rgb=raw&0xffffffu;
        const unsigned alpha=(regs_[0x3b]&0x8000) && !rgb ? 0:unsigned(regs_[0x3b]&255);
        return rgb|(alpha<<24);
    };
    if(!regs_[0x14])return fetch(u/16,v/16);
    // Equal base-level min/mag linear profile. Shift half a texel, select
    // four independently addressed neighbors, then floor U before V.
    const int x=floor16(u-8),y=floor16(v-8);
    const unsigned fu=unsigned(u-8-x*16),fv=unsigned(v-8-y*16);
    const u32 a=fetch(x,y),b=fetch(x+1,y),c=fetch(x,y+1),d=fetch(x+1,y+1);
    u32 out=0;
    for(unsigned shift=0;shift<32;shift+=8){
        const unsigned top=((16-fu)*((a>>shift)&255)+fu*((b>>shift)&255))/16;
        const unsigned bottom=((16-fu)*((c>>shift)&255)+fu*((d>>shift)&255))/16;
        out|=(((16-fv)*top+fv*bottom)/16)<<shift;
    }
    return out;
}
void GifGs::pixel(int x,int y,u32 rgba,u32 z,int u,int v,unsigned fog) {
    const u64 scissor=regs_[0x40];
    if(x<0 || y<0 || x>=int(raster_width()) || y>=int(raster_height()) || x<int(scissor&0x7ff) || x>int((scissor>>16)&0x7ff)
        || y<int((scissor>>32)&0x7ff) || y>int((scissor>>48)&0x7ff))return;
    // SCANMSK tests target-space Y after XYOFFSET, before any fragment work.
    const unsigned scan=unsigned(regs_[0x22]);
    if((scan&2) && (unsigned(y)&1)==(scan&1))return;
    const bool frame24=(regs_[0x4c]&(u64(1)<<24))!=0;
    // PCSX2's PS2-tested profile: DATE on a 24-bit target rejects the
    // draw for either DATM, including Z writes. The retained byte is not alpha.
    if(frame24 && (regs_[0x47]&0x4000))return;
    if(regs_[0]&0x10){
        const u32 texel=sample_texture(u,v);
        const unsigned tfx=unsigned((regs_[6]>>35)&3),va=rgba>>24,ta=texel>>24;
        const bool tcc=(regs_[6]&(u64(1)<<34))!=0;
        unsigned alpha=va;
        if(tcc){
            if(tfx==0)alpha=std::min(255u,ta*va/128);
            else if(tfx==2)alpha=std::min(255u,ta+va);
            else alpha=ta;
        }
        u32 shaded=alpha<<24;
        for(unsigned shift=0;shift<24;shift+=8){
            const unsigned t=(texel>>shift)&255,f=(rgba>>shift)&255;
            // Texture arithmetic always saturates, independently of COLCLAMP
            // in the later framebuffer blend. HIGHLIGHT adds vertex alpha.
            const unsigned channel=tfx==1 ? t:std::min(255u,t*f/128+(tfx>=2 ? va:0));
            shaded|=channel<<shift;
        }
        rgba=shaded;
        ++texture_samples_;
    }
    if(regs_[0]&0x20){
        // F is 0..255 with a denominator of 256: 255 is deliberately
        // one step short of the source. Fog affects RGB after TFX only.
        u32 shaded=rgba&0xff000000u;
        for(unsigned shift=0;shift<24;shift+=8){
            const unsigned source=(rgba>>shift)&255,fc=unsigned((regs_[0x3d]>>shift)&255);
            shaded|=((source*fog+fc*(256-fog))/256)<<shift;
        }
        rgba=shaded;
    }
    u32 mask=u32(regs_[0x4c]>>32);
    const u32 bw=unsigned((regs_[0x4c]>>16)&63);
    auto& color_destination=vram_?vram_->word(GsVram32::address(u32(regs_[0x4c]&511)*32,bw,u32(x),u32(y))):pixels_[unsigned(y)*width+unsigned(x)];
    const u32 target=color_destination;
    if(frame24)mask|=0xff000000u;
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
        const u32 old=depth_pixel(unsigned(x),unsigned(y));
        switch((test>>17)&3){
        case 0:return; // NEVER
        case 1:break; // ALWAYS
        case 2:if(z<old)return;break; // Unsigned GEQUAL, reverse Z.
        case 3:if(z<=old)return;break; // GREATER
        }
    }
    if(depth_write){
        auto& destination=vram_?vram_->word(GsVram32::address(u32(regs_[0x4e]&511)*32,bw,u32(x),u32(y),true)):depth_[unsigned(y)*width+unsigned(x)];
        destination=z;++depth_writes_;
    }
    if(!color_write)return;
    if((regs_[0]&0x40) && (!regs_[0x49] || (rgba&0x80000000u))){
        const u64 alpha=regs_[0x42];
        const unsigned a=unsigned(alpha&3),b=unsigned((alpha>>2)&3),c=unsigned((alpha>>4)&3),d=unsigned((alpha>>6)&3);
        const int factor=c==0 ? int(rgba>>24):c==1 ? (frame24 ? 128:int(target>>24)):int((alpha>>32)&255);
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
    color_destination=(target&mask)|(rgba&~mask);++pixel_writes_;
}
void GifGs::triangle(int x,int y,u32 z) {
    int ax=first_x_,ay=first_y_,bx=second_x_,by=second_y_,cx=x,cy=y;
    u32 ac=first_color_,bc_color=second_color_,cc=u32(regs_[1]);
    u32 az=first_z_,bz=second_z_,cz=z;
    unsigned af=first_fog_,bf=second_fog_,cf=unsigned(regs_[0xa]>>56);
    unsigned au=first_u_,av=first_v_,bu=second_u_,bv=second_v_;
    unsigned cu=unsigned(regs_[3]&0x3fff),cv=unsigned((regs_[3]>>16)&0x3fff);
    auto edge=[](int x0,int y0,int x1,int y1,int px,int py)->s64{
        return s64(x1-x0)*(py-y0)-s64(y1-y0)*(px-x0);
    };
    const s64 area=edge(ax,ay,bx,by,cx,cy);
    if(!area)return;
    if(area<0){std::swap(bx,cx);std::swap(by,cy);std::swap(bc_color,cc);std::swap(bz,cz);std::swap(bu,cu);std::swap(bv,cv);std::swap(bf,cf);}
    const bool interpolate=(regs_[0]&8)!=0;
    const bool textured=(regs_[0]&0x10)!=0;
    const u64 denominator=u64(area<0 ? -area:area)*4;
    const int x0=std::max(0,std::min({ax,bx,cx})),x1=std::min(int(raster_width()),std::max({ax,bx,cx}));
    const int y0=std::max(0,std::min({ay,by,cy})),y1=std::min(int(raster_height()),std::max({ay,by,cy}));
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
            // FST uses affine barycentrics for raw 10.4 UV, independent of
            // flat/IIP color. Quantize only after summing all three vertices.
            const int uu=textured ? int((u64(e1)*au+u64(e2)*bu+u64(e0)*cu)/denominator):0;
            const int vv=textured ? int((u64(e1)*av+u64(e2)*bv+u64(e0)*cv)/denominator):0;
            const unsigned ff=(regs_[0]&32) ? unsigned((u64(e1)*af+u64(e2)*bf+u64(e0)*cf)/denominator):0;
            if(!interpolate){pixel(xx,yy,u32(regs_[1]),zz,uu,vv,ff);continue;}
            // Nonnegative pixel-center barycentrics. Each raw RGBA channel
            // uses exact unsigned integer division toward zero (floor here).
            // Q and GS registers are not modified by the pixel shader.
            u32 rgba=0;
            for(unsigned shift=0;shift<32;shift+=8){
                const u64 sum=u64(e1)*((ac>>shift)&255)+u64(e2)*((bc_color>>shift)&255)+u64(e0)*((cc>>shift)&255);
                rgba|=u32(sum/denominator)<<shift;
            }
            pixel(xx,yy,rgba,zz,uu,vv,ff);
        }
    }
}
void GifGs::line(int x,int y,u32 z) {
    const int dx=x-first_x_,dy=y-first_y_;
    const unsigned ax=unsigned(dx<0 ? -dx:dx),ay=unsigned(dy<0 ? -dy:dy);
    const unsigned steps=std::max(ax,ay);
    if(!steps)return;
    const bool textured=(regs_[0]&0x10)!=0;
    const unsigned u=unsigned(regs_[3]&0x3fff),v=unsigned((regs_[3]>>16)&0x3fff);
    // Integer lab policy: include the start and exclude the terminal endpoint.
    // Round the nonnegative minor displacement to nearest, ties away from the
    // start. Signed direction is applied afterwards; no host float is used.
    // Integer XY/offset bounds imply at most 8190 iterations; the
    // selected raster/scissor limits bound the stores.
    for(unsigned n=0;n<steps;++n){
        const int xx=first_x_+(dx<0 ? -1:1)*int((u64(ax)*n+steps/2)/steps);
        const int yy=first_y_+(dy<0 ? -1:1)*int((u64(ay)*n+steps/2)/steps);
        const u32 zz=u32((u64(steps-n)*first_z_+u64(n)*z)/steps);
        const int uu=textured ? int((u64(steps-n)*first_u_+u64(n)*u)/steps):0;
        const int vv=textured ? int((u64(steps-n)*first_v_+u64(n)*v)/steps):0;
        const unsigned ff=(regs_[0]&32) ? unsigned((u64(steps-n)*first_fog_+u64(n)*unsigned(regs_[0xa]>>56))/steps):0;
        if(!(regs_[0]&8)){pixel(xx,yy,u32(regs_[1]),zz,uu,vv,ff);continue;}
        u32 rgba=0;const u32 last=u32(regs_[1]);
        for(unsigned shift=0;shift<32;shift+=8){
            const u64 sum=u64(steps-n)*((first_color_>>shift)&255)+u64(n)*((last>>shift)&255);
            rgba|=u32(sum/steps)<<shift;
        }
        pixel(xx,yy,rgba,zz,uu,vv,ff);
    }
}
bool GifGs::valid_register(u8 address,u64 value) const {
    if(shared_vram()){
        // Shared profiles never dispatch texture sampling or local copies
        // into the legacy isolated array. Only SharedUpload32 additionally
        // selects the bounded forward IMAGE transfer bank below.
        if((address==0||address==0x1b)&&(value&0x10))return false;
        if(address==6)return false;
        if(address>=0x50&&address<=0x53){
            if(!shared_uploads())return false;
            if(address==0x50)return !(value&~((u64(0x3fff)<<32)|(u64(63)<<48)|(u64(63)<<56)))
                && ((value>>48)&63)!=0 && ((value>>56)&63)<=1;
            if(address==0x51)return !(value&~((u64(2047)<<32)|(u64(2047)<<48)));
            if(address==0x52)return !(value&~0x00000fff00000fffULL)&&u32(value)>=1&&u32(value)<=2048&&(value>>32)>=1&&(value>>32)<=2048;
            return value==0||value==3;
        }
        if(address==0x45)return value==0; // Dither off for selected 32/24-bit targets.
        if(address==0x4c)return !(value&0x00000000c0c0fe00ULL)&&((value>>16)&63)!=0&&((value>>24)&63)<=1;
        if(address==0x4e)return !(value&~(u64(511)|(u64(1)<<32))); // PSMZ32 only.
    }
    switch(address) {
    case 0:{const u64 base=value&~u64(0x60),flat=base&~u64(8);return base==0x110 || base==0x116 || (flat>=0x111 && flat<=0x115) || base<=6 || (base>=9 && base<=13);}
    case 1:case 0x0f:return true;
    case 3:return !(value&~u64(0x3fff3fff));
    case 0xa:return !(value&0x00ffffffffffffffULL);
    case 0x3d:return value<=0xffffff;
    case 0x22:return value==0 || value==2 || value==3;
    case 0x1a:return value<=1;
    case 0x1b:return !(value&~u64(0x178)) && ((value&0x110)==0 || (value&0x110)==0x110);
    case 0x3b:return !(value&~(u64(255)|u64(0x8000)|(u64(255)<<32)));
    case 6:return (value&~((u64(1)<<20)|(u64(255)<<26)|(u64(7)<<34)))==(u64(128)|(u64(1)<<14))
        && ((value>>26)&15)<=6 && ((value>>30)&15)<=6;
    case 8:{
        if(value>>44)return false;
        for(unsigned axis=0;axis<2;++axis){
            const unsigned mode=unsigned((value>>(2*axis))&3),shift=axis ? 24:4;
            const unsigned minimum=unsigned((value>>shift)&1023),maximum=unsigned((value>>(shift+10))&1023);
            // Region addressing must stay inside the isolated 64x64 slot.
            // REPEAT/CLAMP retain ignored 10-bit region fields unchanged.
            if(mode>=2 && (minimum>63 || maximum>63 || (mode==2 && minimum>maximum)))return false;
        }
        return true;
    }
    case 0x14:return value==0 || value==0x60; // Equal min/mag nearest or linear; base level only.
    case 0x3f:return value==0; // No texture cache.
    case 0x18:return !(value&~0x0000ffff0000ffffULL) && !(value&0x0000000f0000000fULL);
    case 0x40:return !(value&~0x07ff07ff07ff07ffULL);
    case 0x42:return !(value&~0x000000ff000000ffULL) && (value&3)!=3 && ((value>>2)&3)!=3 && ((value>>4)&3)!=3 && ((value>>6)&3)!=3;
    case 0x46:case 0x49:case 0x4a:return value<=1;
    case 0x47:return !(value&~u64(0x7ffff)); // Alpha and selected Z tests.
    case 0x4c:return (u32(value)&~(1u<<24))==0x10000; // FBP0/BW1, PSMCT32 or PSMCT24.
    case 0x4e:return u32(value)==2 && !(value&~((u64(1)<<32)|u64(2)));
    case 0x50:return value==upload_config || value==upload24_config || value==copy_config || value==copy24_config;
    case 0x51:return !(value&~(u64(63)|(u64(63)<<16)|(u64(63)<<32)|(u64(63)<<48)|(u64(3)<<59)));
    case 0x52:return !(value&~0x00000fff00000fffULL) && u32(value)>=1 && u32(value)<=64 && (value>>32)>=1 && (value>>32)<=64;
    case 0x53:return value==0 || value==2 || value==3;
    case 4:case 5:case 0xc:case 0xd:return !(value&0x000f000fULL);
    default:return false;
    }
}
bool GifGs::write_register(u8 address,u64 value) {
    if(!valid_register(address,value))return false;
    // Transfer dimensions/destination are latched at TRXDIR=0. Reject busy
    // reconfiguration without changing either the committed prefix or cursor.
    if(upload_active_ && (address==0x50 || address==0x51 || address==0x52 || (address==0x53 && value!=3)))return false;
    if(address==0x53 && value==0){
        const unsigned mask=shared_uploads()?2047:63;
        const unsigned x=unsigned((regs_[0x51]>>32)&mask),y=unsigned((regs_[0x51]>>48)&mask);
        const unsigned w=u32(regs_[0x52]),h=unsigned(regs_[0x52]>>32);
        if(shared_uploads()){
            if(!valid_register(0x50,regs_[0x50])||!valid_register(0x51,regs_[0x51])||!valid_register(0x52,regs_[0x52])||w>2048-x||h>2048-y)return false;
            upload_bp_=unsigned((regs_[0x50]>>32)&0x3fff);upload_bw_=unsigned((regs_[0x50]>>48)&63);upload_psm_=unsigned((regs_[0x50]>>56)&63);
        }else if((regs_[0x50]!=upload_config && regs_[0x50]!=upload24_config) || u32(regs_[0x51]) || (regs_[0x51]&(u64(3)<<59)) || !w || !h || w>64-x || h>64-y)return false;
        upload_x_=x;upload_y_=y;upload_width_=w;upload_total_=w*h;upload_done_=0;upload_partial_bytes_=upload_partial_rgb_=0;upload_active_=true;
    }
    if(address==0x53 && value==2){
        const u64 pos=regs_[0x51];
        const unsigned sx=unsigned(pos&63),sy=unsigned((pos>>16)&63),dx=unsigned((pos>>32)&63),dy=unsigned((pos>>48)&63);
        const unsigned w=u32(regs_[0x52]),h=unsigned(regs_[0x52]>>32);
        if((regs_[0x50]!=copy_config && regs_[0x50]!=copy24_config) || !w || !h || w>64-sx || w>64-dx || h>64-sy || h>64-dy)return false;
        const bool overlap=sx<dx+w && dx<sx+w && sy<dy+h && dy<sy+h;
        // Match the selected PCSX2 direction normalization: overlapping
        // moves reverse an axis only toward a larger destination coordinate.
        const bool reverse_x=(pos&(u64(1)<<60)) && (!overlap || sx<dx);
        const bool reverse_y=(pos&(u64(1)<<59)) && (!overlap || sy<dy);
        // Require an overlap-safe traversal; buffered GS hazard behavior
        // for other direction choices remains outside this isolated slot.
        if(overlap && ((dy>sy && !reverse_y) || (dy==sy && dx>sx && !reverse_x)))return false;
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            const unsigned yy=reverse_y ? h-1-y:y,xx=reverse_x ? w-1-x:x;
            auto& destination=texture_[(dy+yy)*width+dx+xx];
            const u32 source=texture_[(sy+yy)*width+sx+xx];
            destination=regs_[0x50]==copy24_config ? (destination&0xff000000u)|(source&0xffffffu):source;
        }
        ++texture_copies_;copied_texels_+=u64(w)*h;
    }
    if(address==0x53 && value==3){upload_active_=false;upload_partial_bytes_=upload_partial_rgb_=0;}
    switch(address) {
    case 0:
        pending_=0;
        // AC=0: PRIM still selects geometry but cannot replace attributes.
        if(!regs_[0x1a])value=(regs_[0]&~u64(7))|(value&7);
        break;
    case 0x1b:
        // Source selection controls writes, not a mux of two latent banks.
        // Inactive PRMODE writes have no state effect; AC changes alone do
        // not restore earlier PRIM attributes or clear pending vertices.
        if(regs_[0x1a])return true;
        regs_[0]=(regs_[0]&7)|value;
        break;
    case 1:break; // Q retained; selected fixed-UV sprites do not use it.
    case 0x0f:return true; // Selected NOP.
    case 3:case 6:case 8:case 0xa:case 0x14:case 0x18:case 0x1a:case 0x22:case 0x3b:case 0x3d:case 0x3f:case 0x40:case 0x42:case 0x45:case 0x46:case 0x47:case 0x49:case 0x4a:case 0x4c:case 0x4e:
    case 0x50:case 0x51:case 0x52:case 0x53:break;
    case 4:case 0xc:
        // Both forms replace current F before the vertex kick, even when
        // XYZF3/ADC suppresses drawing. XYZ2/3 keep that F unchanged.
        regs_[0xa]=value&0xff00000000000000ULL;
        value &= 0x00ffffffffffffffULL;
        vertex(value,address==0xc);regs_[5]=value;return true;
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
    if((regs_[0]&7)==0){if(skip)++skipped_primitives_;else pixel(x,y,u32(regs_[1]),z,int(regs_[3]&0x3fff),int((regs_[3]>>16)&0x3fff),unsigned(regs_[0xa]>>56));++primitives_;}
    else if(!pending_){first_x_=x;first_y_=y;first_color_=u32(regs_[1]);first_z_=z;first_u_=unsigned(regs_[3]&0x3fff);first_v_=unsigned((regs_[3]>>16)&0x3fff);first_fog_=unsigned(regs_[0xa]>>56);pending_=1;}
    else if((regs_[0]&7)==1 || (regs_[0]&7)==2){
        if(skip)++skipped_primitives_;else line(x,y,z);
        ++primitives_;
        if((regs_[0]&7)==1)pending_=0;
        else {first_x_=x;first_y_=y;first_color_=u32(regs_[1]);first_z_=z;first_u_=unsigned(regs_[3]&0x3fff);first_v_=unsigned((regs_[3]>>16)&0x3fff);first_fog_=unsigned(regs_[0xa]>>56);}
    }
    else if((regs_[0]&7)>=3 && (regs_[0]&7)<=5){
        if(pending_==1){second_x_=x;second_y_=y;second_color_=u32(regs_[1]);second_z_=z;second_u_=unsigned(regs_[3]&0x3fff);second_v_=unsigned((regs_[3]>>16)&0x3fff);second_fog_=unsigned(regs_[0xa]>>56);pending_=2;}
        else {
            if(skip)++skipped_primitives_;else triangle(x,y,z);
            ++primitives_;
            const unsigned kind=unsigned(regs_[0]&7);
            if(kind==3)pending_=0;
            else {
                // Strip: retain the latest edge. Fan: retain the hub and
                // latest rim vertex. Advance even after zero-area/clipped
                // triangles, with colors paired to their positions.
                if(kind==4){first_x_=second_x_;first_y_=second_y_;first_color_=second_color_;first_z_=second_z_;first_u_=second_u_;first_v_=second_v_;first_fog_=second_fog_;}
                second_x_=x;second_y_=y;second_color_=u32(regs_[1]);second_z_=z;second_u_=unsigned(regs_[3]&0x3fff);second_v_=unsigned((regs_[3]>>16)&0x3fff);second_fog_=unsigned(regs_[0xa]>>56);
            }
        }
    }
    else {
        // Integer XY, flat sprites; upper edge excluded. Clamp
        // before loops to bound work to the selected raster domain.
        const int x0=std::max(0,std::min(first_x_,x)),x1=std::min(int(raster_width()),std::max(first_x_,x));
        const int y0=std::max(0,std::min(first_y_,y)),y1=std::min(int(raster_height()),std::max(first_y_,y));
        if(skip)++skipped_primitives_;
        else for(int yy=y0;yy<y1;++yy)for(int xx=x0;xx<x1;++xx){
            if(!(regs_[0]&0x10)){pixel(xx,yy,u32(regs_[1]),z,0,0,unsigned(regs_[0xa]>>56));continue;}
            const int u=int(regs_[3]&0x3fff),v=int((regs_[3]>>16)&0x3fff);
            // Keep all 10.4 endpoint bits until pixel-center interpolation.
            // Quantize to 10.4 after interpolation; the sampler then selects
            // nearest or four-bit bilinear weights. Nearest floors are exact.
            // Inside a nonempty sprite, numerator/denominator have equal
            // signs, so integer division floors the nonnegative coordinate.
            const int uu=int((s64(first_u_)*2*(x-first_x_)+s64(u-int(first_u_))*(2*xx+1-2*first_x_))/(s64(2)*(x-first_x_)));
            const int vv=int((s64(first_v_)*2*(y-first_y_)+s64(v-int(first_v_))*(2*yy+1-2*first_y_))/(s64(2)*(y-first_y_)));
            pixel(xx,yy,u32(regs_[1]),z,uu,vv,unsigned(regs_[0xa]>>56));
        }
        pending_=0;++primitives_;
    }
}
u32 GifGs::frame_pixel(u32 x,u32 y) const {
    if(x>=raster_width()||y>=raster_height())return 0;
    return vram_?vram_->read(u32(regs_[0x4c]&511)*32,u32((regs_[0x4c]>>16)&63),x,y):pixels_[y*width+x];
}
u32 GifGs::depth_pixel(u32 x,u32 y) const {
    if(x>=raster_width()||y>=raster_height())return 0;
    return vram_?vram_->read(u32(regs_[0x4e]&511)*32,u32((regs_[0x4c]>>16)&63),x,y,true):depth_[y*width+x];
}
u32 GifGs::checksum() const {
    u32 hash=2166136261u;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){u32 p=frame_pixel(x,y);for(unsigned shift=0;shift<32;shift+=8){hash^=(p>>shift)&255;hash*=16777619u;}}
    return hash;
}
u32 GifGs::depth_checksum() const {
    u32 hash=2166136261u;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){u32 z=depth_pixel(x,y);for(unsigned shift=0;shift<32;shift+=8){hash^=(z>>shift)&255;hash*=16777619u;}}
    return hash;
}
u32 GifGs::texture_checksum() const {
    u32 hash=2166136261u;
    for(u32 p:texture_)for(unsigned shift=0;shift<32;shift+=8){hash^=(p>>shift)&255;hash*=16777619u;}
    return hash;
}
} // namespace vitasx2

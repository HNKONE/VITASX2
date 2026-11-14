// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gs_present.hpp"
#include <cstdio>
#include <limits>
namespace vitasx2 {
bool decode_display(const GifGs& gs,const GsControl& control,GsDisplayView& out,std::string& error){
    error.clear();if(!gs.local_memory()||!control.display_enabled()||!control.crt().configured){error="Shared display not configured";return false;}
    const auto& r=control.display().registers;const u32 enabled=u32(r[0])&3;
    if((enabled!=1&&enabled!=2)||(r[0]&0x80)||(r[0]>>16)||((r[0]>>2)&7)>1){error="Select exactly one display circuit";return false;}
    const unsigned index=enabled==1?1:3;const u64 fb=r[index],display=r[index+1];GsDisplayView v{};
    v.circuit=enabled==1?1:2;v.bp=u32(fb&511)*32;v.bw=u32((fb>>9)&63);v.psm=u32((fb>>15)&31);v.x=u32((fb>>32)&2047);v.y=u32((fb>>43)&2047);
    const u32 mh=u32((display>>23)&15)+1,mv=u32((display>>27)&3)+1,w=u32((display>>32)&4095)+1,h=u32((display>>44)&2047)+1;
    if((fb&~0x003fffff000fffffULL)||(display&~0x007fffff1fffffffULL)||!v.bw||v.psm>1||w%mh||h%mv||(control.crt().registers[1]&12)){error="Unsupported display geometry or format";return false;}
    v.width=w/mh;v.height=h/mv;
    if(!v.width||!v.height||v.width>2048-v.x||v.height>2048-v.y){error="Display view exceeds selected coordinates";return false;}
    out=v;return true;
}
bool present_display(const GifGs& gs,const GsControl& control,PixelSurface s,PixelRect r,std::string& error){
    GsDisplayView v;if(!decode_display(gs,control,v,error))return false;
    if(!s.pixels||!s.width||!s.height||s.pitch<s.width||s.height>std::numeric_limits<std::size_t>::max()/s.pitch||s.capacity<std::size_t(s.pitch)*s.height
        ||!r.width||!r.height||r.width>4096||r.height>4096||r.x>s.width||r.y>s.height||r.width>s.width-r.x||r.height>s.height-r.y){error="Invalid presentation surface or viewport";return false;}
    for(u32 y=0;y<r.height;++y)for(u32 x=0;x<r.width;++x){
        const u32 sx=v.x+u32(u64(x)*v.width/r.width),sy=v.y+u32(u64(y)*v.height/r.height);
        s.pixels[std::size_t(r.y+y)*s.pitch+r.x+x]=0xff000000|(gs.local_memory()->read(v.bp,v.bw,sx,sy)&0xffffff);
    }
    return true;
}
bool write_display_ppm(const GifGs& gs,const GsControl& control,const char* path,std::string& error){
    GsDisplayView v;if(!decode_display(gs,control,v,error))return false;
    FILE* file=std::fopen(path,"wb");if(!file){error="Cannot open display capture";return false;}
    bool ok=std::fprintf(file,"P6\n%u %u\n255\n",v.width,v.height)>0;
    for(u32 y=0;y<v.height;++y)for(u32 x=0;x<v.width;++x){u32 p=gs.local_memory()->read(v.bp,v.bw,v.x+x,v.y+y);const u8 rgb[]={u8(p),u8(p>>8),u8(p>>16)};ok &= std::fwrite(rgb,1,3,file)==3;}
    ok &= std::fclose(file)==0;if(!ok)error="Incomplete display capture";return ok;
}
} // namespace vitasx2

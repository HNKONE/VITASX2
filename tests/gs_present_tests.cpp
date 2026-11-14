// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gs_present.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
bool ad(GifGs& g,u64 v,u32 a){return g.push(0x1000000000008001ULL,0xe)&&g.push(v,a);}
void pixel(GifGs& g,u32 bp,u32 bw,u32 x,u32 y,u32 value){ad(g,(u64(bp)<<32)|(u64(bw)<<48),0x50);ad(g,(u64(x)<<32)|(u64(y)<<48),0x51);ad(g,1|(u64(1)<<32),0x52);ad(g,0,0x53);g.push((u64(2)<<58)|0x8001,0);g.push(value,0);}
void configure(GsControl& control,u32 circuit=2,u32 psm=0){control.set_crt(1,2,0,true);control.write(0x12000000,8,0xff60|circuit);control.write(circuit==1?0x12000070:0x12000090,8,1|(u64(10)<<9)|(u64(psm)<<15)|(u64(7)<<32)|(u64(31)<<43));control.write(circuit==1?0x12000080:0x120000a0,8,(u64(3)<<23)|(u64(1)<<27)|(u64(15)<<32)|(u64(5)<<44));}
}
int main(){
    unsigned passed=0,total=0;auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s GS PRESENT %02u %s\n",ok?"PASS":"FAIL",total,label);};
    GifGs g(GifGs::Profile::SharedUpload32);GsControl control(GsControl::Profile::KernelDisplay);configure(control);GsDisplayView view;std::string error;
    check("Decode circuit2 base/BW/offset and divide count-minus-one magnification",decode_display(g,control,view,error)&&view.circuit==2&&view.bp==32&&view.bw==10&&view.x==7&&view.y==31&&view.width==4&&view.height==3);
    bool ok=true;for(unsigned y=0;y<3;++y)for(unsigned x=0;x<4;++x)pixel(g,32,10,7+x,31+y,0x12000000|x|(y<<8)|0x550000);
    std::vector<u32> screen(15*10+8,0xdeadbeef);PixelSurface surface{screen.data()+4,150,12,10,15};PixelRect rect{2,3,8,6};
    ok=present_display(g,control,surface,rect,error);for(unsigned y=0;y<10;++y)for(unsigned x=0;x<15;++x){const bool inside=x>=2&&x<10&&y>=3&&y<9;const u32 expected=inside?0xff550000|((x-2)/2)|(((y-3)/2)<<8):0xdeadbeef;ok &= screen[4+y*15+x]==expected;}
    for(unsigned n=0;n<4;++n)ok &= screen[n]==0xdeadbeef&&screen[screen.size()-1-n]==0xdeadbeef;
    check("Nearest scaled RGB/opaque ABGR preserves viewport edges, pitch padding and canaries",ok);
    configure(control,1,1);GsDisplayView first;check("Circuit1 CT24 reads the same physical words and ignores stored alpha",decode_display(g,control,first,error)&&first.circuit==1&&first.psm==1&&present_display(g,control,surface,rect,error)&&screen[4+3*15+2]==0xff550000);
    auto unchanged=screen;ok=true;
    for(PixelSurface bad:{PixelSurface{nullptr,150,12,10,15},PixelSurface{surface.pixels,149,12,10,15},PixelSurface{surface.pixels,150,16,10,15},PixelSurface{surface.pixels,150,0,10,15}})ok &= !present_display(g,control,bad,rect,error)&&screen==unchanged;
    for(PixelRect bad:{PixelRect{12,0,1,1},PixelRect{0,10,1,1},PixelRect{0,0,0,1},PixelRect{0,0,13,1},PixelRect{0,0,0xffffffff,1}})ok &= !present_display(g,control,surface,bad,error)&&screen==unchanged;
    check("Invalid surfaces/overflow/viewport reject before any write",ok);
    ok=true;for(u32 pmode:{0u,3u,0xffe2u,0x10002u,0x1eu}){control.write(0x12000000,8,pmode);GsDisplayView held=view;ok &= !decode_display(g,control,held,error)&&held.width==view.width&&!present_display(g,control,surface,rect,error)&&screen==unchanged;}
    check("Disabled/dual circuits, background selection, reserved or unknown modes reject",ok);
    configure(control);ok=true;for(u64 fb:{u64(1),u64(10)<<9|(u64(2)<<15),u64(10)<<9|(u64(1)<<20),u64(10)<<9|(u64(2047)<<32)}){control.write(0x12000090,8,fb);ok &= !present_display(g,control,surface,rect,error)&&screen==unchanged;}
    check("Zero stride, unselected formats, reserved bits and overflowing views reject",ok);
    configure(control);control.write(0x120000a0,8,(u64(3)<<23)|(u64(14)<<32));ok=!present_display(g,control,surface,rect,error)&&screen==unchanged;
    control.write(0x120000a0,8,u64(1)<<29);ok &= !present_display(g,control,surface,rect,error)&&screen==unchanged;
    check("Fractional source extents and reserved DISPLAY bits reject atomically",ok);
    GifGs legacy;GsControl plain;configure(control);check("Legacy GS, unselected control and reset CRT do not acquire a display view",!decode_display(legacy,control,view,error)&&!decode_display(g,plain,view,error)&&control.write(GsControl::csr_address,8,0x200)&&!decode_display(g,control,view,error));
    std::printf("GS PRESENT %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

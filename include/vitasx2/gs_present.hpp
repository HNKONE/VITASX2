// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/gs_control.hpp"
#include "vitasx2/gif.hpp"
#include <string>
namespace vitasx2 {
struct GsDisplayView {u32 circuit=0,bp=0,bw=0,psm=0,x=0,y=0,width=0,height=0;};
struct PixelSurface {u32* pixels=nullptr;std::size_t capacity=0;u32 width=0,height=0,pitch=0;};
struct PixelRect {u32 x=0,y=0,width=0,height=0;};
// Untimed single-read-circuit view. No dual-circuit blending/field clock.
bool decode_display(const GifGs& gs,const GsControl& control,GsDisplayView& out,std::string& error);
// Validate everything before writes; nearest scaling, RGB with opaque ABGR.
bool present_display(const GifGs& gs,const GsControl& control,PixelSurface surface,PixelRect rect,std::string& error);
bool write_display_ppm(const GifGs& gs,const GsControl& control,const char* path,std::string& error);
} // namespace vitasx2

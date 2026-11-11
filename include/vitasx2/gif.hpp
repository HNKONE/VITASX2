// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>

namespace vitasx2 {
// Bounded PACKED/REGLIST subset and fixed 64x64 untextured context-1 target.
// Selected alpha/depth tests and RGB blend; no shared VRAM, textures or GS IRQ.
class GifGs {
public:
    static constexpr u32 fifo=0x10006000,width=64,height=64,max_loops=64;
    GifGs(){reset();}
    static bool port(u32 address);
    void reset();
    // Each rejected quadword leaves stream, registers and pixels unchanged.
    bool push(u64 low,u64 high);
    const std::array<u32,width*height>& pixels() const {return pixels_;}
    const std::array<u32,width*height>& depth() const {return depth_;}
    const std::array<u64,128>& registers() const {return regs_;}
    u32 checksum() const;
    u32 depth_checksum() const;
    unsigned remaining() const {return remaining_;}
    bool packet_open() const {return open_;}
    bool vertex_pending() const {return pending_!=0;}
    unsigned pending_vertices() const {return pending_;}
    u64 qwords() const {return qwords_;}
    u64 tags() const {return tags_;}
    u64 packets() const {return packets_;}
    u64 writes() const {return writes_;}
    u64 ad_writes() const {return ad_writes_;}
    u64 pre_updates() const {return pre_updates_;}
    u64 reglist_writes() const {return reglist_writes_;}
    unsigned format() const {return format_;}
    unsigned register_count() const {return nreg_;}
    unsigned register_index() const {return reg_index_;}
    u64 descriptors() const {return descriptors_;}
    u64 vertices() const {return vertices_;}
    u64 primitives() const {return primitives_;}
    u64 skipped_primitives() const {return skipped_primitives_;}
    u64 pixel_writes() const {return pixel_writes_;}
    u64 blended_pixels() const {return blended_pixels_;}
    u64 depth_writes() const {return depth_writes_;}
private:
    static bool valid_register(u8 address,u64 value);
    bool write_register(u8 address,u64 value);
    bool write_packed(unsigned descriptor,u64 low,u64 high);
    void vertex(u64 value,bool skip);
    void pixel(int x,int y,u32 rgba,u32 z);
    void triangle(int x,int y,u32 z);
    void line(int x,int y,u32 z);
    std::array<u32,width*height> pixels_{};
    std::array<u32,width*height> depth_{};
    std::array<u64,128> regs_{};
    unsigned remaining_=0;
    unsigned nreg_=0,reg_index_=0;
    unsigned format_=0;
    u64 descriptors_=0;
    bool eop_=false,open_=false;
    unsigned pending_=0;
    int first_x_=0,first_y_=0,second_x_=0,second_y_=0;
    u32 first_color_=0,second_color_=0;
    u32 first_z_=0,second_z_=0;
    u64 qwords_=0,tags_=0,packets_=0,writes_=0,vertices_=0,primitives_=0,pixel_writes_=0;
    u64 ad_writes_=0,pre_updates_=0;
    u64 reglist_writes_=0;
    u64 skipped_primitives_=0;
    u64 blended_pixels_=0;
    u64 depth_writes_=0;
};
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>

namespace vitasx2 {
// Bounded PACKED A+D stream and fixed 64x64 untextured context-1 lab target.
// No VRAM layout, texture/depth/blending, path arbitration, DMA or GS IRQ.
class GifGs {
public:
    static constexpr u32 fifo=0x10006000,width=64,height=64,max_loops=64;
    GifGs(){reset();}
    static bool port(u32 address);
    void reset();
    // Each rejected quadword leaves stream, registers and pixels unchanged.
    bool push(u64 low,u64 high);
    const std::array<u32,width*height>& pixels() const {return pixels_;}
    const std::array<u64,128>& registers() const {return regs_;}
    u32 checksum() const;
    unsigned remaining() const {return remaining_;}
    bool packet_open() const {return open_;}
    bool vertex_pending() const {return vertex_;}
    u64 qwords() const {return qwords_;}
    u64 tags() const {return tags_;}
    u64 packets() const {return packets_;}
    u64 writes() const {return writes_;}
    u64 vertices() const {return vertices_;}
    u64 primitives() const {return primitives_;}
    u64 pixel_writes() const {return pixel_writes_;}
private:
    bool write_register(u8 address,u64 value);
    void pixel(int x,int y);
    std::array<u32,width*height> pixels_{};
    std::array<u64,128> regs_{};
    unsigned remaining_=0;
    bool eop_=false,open_=false,vertex_=false;
    int first_x_=0,first_y_=0;
    u64 qwords_=0,tags_=0,packets_=0,writes_=0,vertices_=0,primitives_=0,pixel_writes_=0;
};
} // namespace vitasx2

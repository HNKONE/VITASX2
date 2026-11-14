// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
#include <optional>
#include "vitasx2/gs_vram32.hpp"

namespace vitasx2 {
// Bounded context-1 renderer: default Lab64 has isolated color/Z/texture
// arrays and fixed-UV fragment stages. Explicit Shared32 uses 4 MiB color/Z
// local memory. SharedUpload32 additionally selects forward CT32/24 IMAGE
// uploads; shared-memory texture sampling remains unselected.
class GifGs {
public:
    static constexpr u32 fifo=0x10006000,width=64,height=64,max_loops=64;
    enum class Profile { Lab64, Shared32, SharedUpload32 };
    explicit GifGs(Profile profile=Profile::Lab64):profile_(profile){if(shared_vram())vram_.emplace();reset();}
    bool shared_vram() const {return profile_==Profile::Shared32||shared_uploads();}
    bool shared_uploads() const {return profile_==Profile::SharedUpload32;}
    u64 vram_uploads() const {return vram_uploads_;}
    unsigned upload_bp() const {return upload_bp_;}
    unsigned upload_bw() const {return upload_bw_;}
    unsigned upload_psm() const {return upload_psm_;}
    const GsVram32* local_memory() const {return vram_?&*vram_:nullptr;}
    // Host observers of the current FRAME/ZBUF, not display-circuit scanout.
    u32 frame_pixel(u32 x,u32 y) const;
    u32 depth_pixel(u32 x,u32 y) const;
    static bool port(u32 address);
    void reset();
    // CSR lab reset: discard parser/render state, preserve targets and counters.
    void soft_reset();
    // Each rejected quadword leaves stream, registers and pixels unchanged.
    bool push(u64 low,u64 high);
    // Lab64 snapshots. Shared32 observers use frame_pixel/depth_pixel.
    const std::array<u32,width*height>& pixels() const {return pixels_;}
    const std::array<u32,width*height>& depth() const {return depth_;}
    const std::array<u32,width*height>& texture() const {return texture_;}
    const std::array<u64,128>& registers() const {return regs_;}
    u32 checksum() const;
    u32 depth_checksum() const;
    u32 texture_checksum() const;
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
    u64 image_qwords() const {return image_qwords_;}
    u64 uploaded_pixels() const {return uploaded_pixels_;}
    u64 texture_uploads() const {return texture_uploads_;}
    u64 texture_samples() const {return texture_samples_;}
    u64 texture_copies() const {return texture_copies_;}
    u64 copied_texels() const {return copied_texels_;}
    bool upload_active() const {return upload_active_;}
    unsigned upload_pending_bytes() const {return upload_partial_bytes_;}
    u32 upload_pending_rgb() const {return upload_partial_rgb_;}
    unsigned upload_remaining() const {return upload_active_ ? upload_total_-upload_done_:0;}
private:
    bool valid_register(u8 address,u64 value) const;
    bool write_register(u8 address,u64 value);
    bool write_packed(unsigned descriptor,u64 low,u64 high);
    bool upload_24bit() const;
    void upload_pixel(unsigned index,u32 value);
    void vertex(u64 value,bool skip);
    void pixel(int x,int y,u32 rgba,u32 z,int u=0,int v=0,unsigned fog=0);
    u32 sample_texture(int u,int v) const; // Raw nonnegative 10.4 coordinates.
    void triangle(int x,int y,u32 z);
    void line(int x,int y,u32 z);
    unsigned raster_width() const {return shared_vram()?2048:width;}
    unsigned raster_height() const {return shared_vram()?2048:height;}
    Profile profile_;
    std::optional<GsVram32> vram_;
    std::array<u32,width*height> pixels_{};
    std::array<u32,width*height> depth_{};
    std::array<u32,width*height> texture_{};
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
    unsigned first_u_=0,first_v_=0; // Raw unsigned 10.4 UV, not integer texels.
    unsigned second_u_=0,second_v_=0;
    unsigned first_fog_=0,second_fog_=0;
    u64 qwords_=0,tags_=0,packets_=0,writes_=0,vertices_=0,primitives_=0,pixel_writes_=0;
    u64 ad_writes_=0,pre_updates_=0;
    u64 reglist_writes_=0;
    u64 skipped_primitives_=0;
    u64 blended_pixels_=0;
    u64 depth_writes_=0;
    unsigned upload_x_=0,upload_y_=0,upload_width_=0,upload_total_=0,upload_done_=0;
    bool upload_active_=false;
    unsigned upload_bp_=0,upload_bw_=0,upload_psm_=0;
    u64 vram_uploads_=0;
    unsigned upload_partial_bytes_=0;
    u32 upload_partial_rgb_=0;
    u64 image_qwords_=0,uploaded_pixels_=0,texture_uploads_=0,texture_samples_=0;
    u64 texture_copies_=0,copied_texels_=0;
};
} // namespace vitasx2

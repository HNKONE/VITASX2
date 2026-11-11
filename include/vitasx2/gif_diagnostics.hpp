// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/gif.hpp"
namespace vitasx2 {
bool gif_self_tests(Cpu& cpu,Emit emit,void* context);
bool prepare_gif_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device);
bool verify_gif_smoke(const Cpu& cpu,const GifGs& device);
bool gif_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_packed_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_packed_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device);
bool verify_gif_packed_smoke(const Cpu& cpu,const GifGs& device);
bool gif_packed_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_reglist_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_reglist_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device);
bool verify_gif_reglist_smoke(const Cpu& cpu,const GifGs& device);
bool verify_gif_reglist_target(const GifGs& device);
bool gif_reglist_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_triangle_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_triangle_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<class GifDma>& dma);
bool verify_gif_triangle_smoke(const Cpu& cpu,const GifGs& device,const class GifDma& dma);
bool gif_triangle_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_gouraud_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_gouraud_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_gouraud_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_gouraud_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_strip_fan_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_strip_fan_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_strip_fan_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_strip_fan_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_adc_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_adc_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_adc_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_adc_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_line_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_line_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_line_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_line_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_blend_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_blend_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_blend_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_blend_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_alpha_test_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_alpha_test_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_alpha_test_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_alpha_test_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_destination_alpha_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_destination_alpha_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_destination_alpha_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_destination_alpha_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_depth_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_depth_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_depth_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_depth_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_texture_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_texture_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_texture_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_texture_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_tfx_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_tfx_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_tfx_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_tfx_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
TestStats gif_address_tests(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context,unsigned first_index);
bool prepare_gif_address_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,const std::shared_ptr<GifDma>& dma);
bool verify_gif_address_smoke(const Cpu& cpu,const GifGs& device,const GifDma& dma);
bool gif_address_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& device,Emit emit,void* context);
} // namespace vitasx2

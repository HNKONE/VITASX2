// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/gif_diagnostics.hpp"
#include "vitasx2/gif_dma.hpp"
namespace vitasx2 {
bool gif_dma_self_tests(Cpu& cpu,Emit emit,void* context);
bool prepare_gif_dma_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& gs,const std::shared_ptr<GifDma>& dma);
bool verify_gif_dma_smoke(const Cpu& cpu,const GifGs& gs,const GifDma& dma);
bool gif_dma_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& gs,Emit emit,void* context);
TestStats gif_chain_tests(Cpu& cpu,const std::shared_ptr<GifGs>& gs,const std::shared_ptr<GifDma>& dma,Emit emit,void* context,unsigned first_index);
bool prepare_gif_chain_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& gs,const std::shared_ptr<GifDma>& dma);
bool verify_gif_chain_smoke(const Cpu& cpu,const GifGs& gs,const GifDma& dma);
bool gif_chain_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& gs,Emit emit,void* context);
TestStats gif_callret_tests(Cpu& cpu,const std::shared_ptr<GifGs>& gs,const std::shared_ptr<GifDma>& dma,Emit emit,void* context,unsigned first_index);
bool prepare_gif_callret_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& gs,const std::shared_ptr<GifDma>& dma);
bool verify_gif_callret_smoke(const Cpu& cpu,const GifGs& gs,const GifDma& dma);
bool gif_callret_smoke(Cpu& cpu,const std::shared_ptr<GifGs>& gs,Emit emit,void* context);
}

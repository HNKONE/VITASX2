// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/elf.hpp"
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/ee_timers.hpp"
#include "vitasx2/gif.hpp"
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/sif0_dma.hpp"
#include "vitasx2/sif1_dma.hpp"

namespace vitasx2 {
enum class BootstrapProfile {Diagnostic,KernelEntry};
// Reuse the caller's EE RAM allocation; restore its graphics attachments on exit.
// Rejected loads retain the current CPU, devices and displayed frame.
class GraphicsElfSession {
public:
    explicit GraphicsElfSession(Cpu& cpu);
    ~GraphicsElfSession();
    GraphicsElfSession(const GraphicsElfSession&)=delete;
    GraphicsElfSession& operator=(const GraphicsElfSession&)=delete;
    bool load_file(const char* path,ExceptionMode mode,std::string& error,bool bootstrap=false,const std::vector<std::string>& args={},BootstrapProfile profile=BootstrapProfile::Diagnostic);
    const std::shared_ptr<BootstrapKernel>& kernel() const {return kernel_;}
    const std::shared_ptr<GifGs>& gs() const { return gs_; }
    const std::shared_ptr<GifDma>& dma() const { return dma_; }
    bool loaded() const { return bool(gs_); }
private:
    Cpu& cpu_;
    std::shared_ptr<BootstrapKernel> kernel_;
    std::shared_ptr<GifGs> prior_gs_,gs_;
    std::shared_ptr<GifDma> prior_dma_,dma_;
    std::shared_ptr<Sif0Dma> prior_sif0_,sif0_;
    std::shared_ptr<SifRegisters> prior_sif_,sif_;
    std::shared_ptr<Sif1Dma> prior_sif1_,sif1_;
};
bool write_graphics_ppm(const GifGs& gs,const char* path,std::string& error);
// Independent reference for the original compiled tiles.c fixture only.
bool verify_compiled_homebrew(const Cpu& cpu,const GifGs& gs,const GifDma& dma);
} // namespace vitasx2

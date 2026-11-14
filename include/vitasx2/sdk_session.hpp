// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/gs_control.hpp"
#include "vitasx2/iop_rpc_peer.hpp"
namespace vitasx2 {
// Explicit SDK lab: kernel HLE + decoded empty-ROM IOP peer + shared GS.
// Drives actual transport queues per EE instruction; no SDK PC/count patches.
class SdkSession {
public:
    enum class Clock {InstructionOnly,IdleEvents};
    explicit SdkSession(Cpu& cpu,Clock clock=Clock::InstructionOnly):cpu_(cpu),graphics_(cpu),prior_control_(cpu.gs_control()),clock_(clock){}
    ~SdkSession();
    bool load_file(const char* path,std::string& error);
    // Budget is step attempts, including genuine blocked/callback dispatch.
    Stop run(u64 attempts,std::string& error);
    const GraphicsElfSession& graphics() const {return graphics_;}
    const std::shared_ptr<GsControl>& control() const {return control_;}
    u64 replies() const {return replies_;}
    bool loaded() const {return bool(iop_);}
private:
    bool service(std::string& error);
    bool quiet() const;
    Cpu& cpu_;
    GraphicsElfSession graphics_;
    std::shared_ptr<GsControl> prior_control_,control_;
    std::unique_ptr<IopCpu> iop_;
    std::vector<Sif0Dma::Qword> pending_;
    bool callback_pending_=false;
    u64 callback_before_=0,replies_=0;
    const Clock clock_;
};
} // namespace vitasx2

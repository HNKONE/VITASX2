// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/runner.hpp"

namespace vitasx2 {
namespace {bool runnable(Stop stop){return stop==Stop::Running || stop==Stop::Budget;}}
RunnerStop CooperativeRunner::status() const {
    // Cancellation takes priority, then EE fault, then IOP fault. Never run
    // either core while its peer has a diagnostic stop requiring inspection.
    if(ee_.stop==Stop::Cancelled || iop_.stop==Stop::Cancelled)return RunnerStop::Cancelled;
    if(!runnable(ee_.stop) && ee_.stop!=Stop::Break)return RunnerStop::EeFault;
    if(!runnable(iop_.stop) && iop_.stop!=Stop::Break)return RunnerStop::IopFault;
    if(ee_.stop==Stop::Break && iop_.stop==Stop::Break)return RunnerStop::Complete;
    return RunnerStop::Budget;
}
RunnerResult CooperativeRunner::run(u64 budget) {
    RunnerResult result;result.stop=status();
    if(result.stop!=RunnerStop::Budget || !budget)return result;
    for(u64 used=0;used<budget;++used) {
        const bool ee=ee_.stop!=Stop::Break && (next_==RunnerCpu::Ee || iop_.stop==Stop::Break);
        if(ee){ee_.run(1);++result.ee_steps;next_=RunnerCpu::Iop;}
        else {iop_.run(1);++result.iop_steps;next_=RunnerCpu::Ee;}
        result.stop=status();
        if(result.stop!=RunnerStop::Budget)return result;
    }
    return result;
}
} // namespace vitasx2

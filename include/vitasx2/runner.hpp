// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/iop.hpp"

namespace vitasx2 {
enum class RunnerStop { Budget, Complete, EeFault, IopFault, Cancelled };
enum class RunnerCpu { Ee, Iop };
struct RunnerResult {
    RunnerStop stop=RunnerStop::Budget;
    u64 ee_steps=0,iop_steps=0;
};
// Single-threaded bounded lab execution. One step attempt per runnable core
// turn, not a PS2 cycle ratio. CPU and bus lifetimes remain with the caller.
class CooperativeRunner {
public:
    CooperativeRunner(Cpu& ee,IopCpu& iop,RunnerCpu first=RunnerCpu::Ee):ee_(ee),iop_(iop),next_(first){}
    RunnerResult run(u64 budget);
    RunnerCpu next_cpu() const {return next_;}
private:
    RunnerStop status() const;
    Cpu& ee_;
    IopCpu& iop_;
    RunnerCpu next_;
};
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/iop.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/runner.hpp"

namespace vitasx2 {
bool sif_self_tests(Cpu& ee,Emit emit,void* context);
bool prepare_sif_smoke(Cpu& ee,IopCpu& iop,const std::shared_ptr<SifRegisters>& bridge);
bool run_sif_smoke(Cpu& ee,IopCpu& iop,u64 chunk=16);
bool verify_sif_smoke(const Cpu& ee,const IopCpu& iop,const SifRegisters& bridge);
bool sif_smoke(Cpu& ee,IopCpu& iop,Emit emit,void* context);
TestStats sif_control_tests(Cpu& ee,IopCpu& iop,Emit emit,void* context,unsigned first_index);
bool prepare_sif_irq_smoke(Cpu& ee,IopCpu& iop,const std::shared_ptr<SifRegisters>& bridge);
bool run_sif_irq_smoke(Cpu& ee,IopCpu& iop,u64 chunk=16);
bool verify_sif_irq_smoke(const Cpu& ee,const IopCpu& iop,const SifRegisters& bridge);
bool sif_irq_smoke(Cpu& ee,IopCpu& iop,Emit emit,void* context);
TestStats sif_runner_tests(Cpu& ee,IopCpu& iop,Emit emit,void* context,unsigned first_index);
bool prepare_sif_runner(Cpu& ee,IopCpu& iop,const std::shared_ptr<SifRegisters>& bridge,bool irq);
bool verify_sif_runner(const Cpu& ee,const IopCpu& iop,const SifRegisters& bridge,const RunnerResult& result,bool irq);
bool sif_runner_smoke(Cpu& ee,IopCpu& iop,Emit emit,void* context);
} // namespace vitasx2

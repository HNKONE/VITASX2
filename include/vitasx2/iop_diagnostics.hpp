// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/iop.hpp"
#include "vitasx2/diagnostics.hpp"
namespace vitasx2 {
bool iop_self_tests(const Cpu& ee,Emit emit,void* context);
void prepare_iop_smoke(IopCpu& cpu);
bool verify_iop_smoke(const IopCpu& cpu);
void report_iop(const IopCpu& cpu,Emit emit,void* context);
} // namespace vitasx2

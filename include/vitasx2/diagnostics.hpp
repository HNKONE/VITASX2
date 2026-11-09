// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
using Emit = void (*)(void* context, const char* line);
bool self_tests(Cpu& cpu, Emit emit, void* context);
void prepare_benchmark(Cpu& cpu);
void report_cpu(const Cpu& cpu, Emit emit, void* context);
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
using Emit = void (*)(void* context, const char* line);
struct TestStats { unsigned passed = 0, total = 0; };
TestStats extended_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
enum class BundledProgram { Smoke, Extended };
bool verify_bundled(const Cpu& cpu, BundledProgram program);
bool self_tests(Cpu& cpu, Emit emit, void* context);
void prepare_benchmark(Cpu& cpu);
void report_cpu(const Cpu& cpu, Emit emit, void* context);
} // namespace vitasx2

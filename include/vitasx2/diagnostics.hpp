// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
using Emit = void (*)(void* context, const char* line);
struct TestStats { unsigned passed = 0, total = 0; };
TestStats extended_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats system_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats mmi_arithmetic_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats mmi_accumulator_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats fpu_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats conversion_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats fpu_arithmetic_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats fpu_unit_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats fpu_accumulate_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats mmi_horizontal_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats mmi_word_mac_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats rom_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats boot_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats cp0_control_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats intc_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats intc_lane_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
TestStats interrupt_tests(Cpu& cpu, Emit emit, void* context, unsigned first_index);
bool prepare_boot_test(Cpu& cpu);
bool verify_boot_test(const Cpu& cpu);
bool install_test_rom(Cpu& cpu);
enum class BundledProgram { Smoke, Extended, System, Packed, Accumulator, Cop1, Convert, Arithmetic, DivideUnit, Composed, Horizontal, WordMac, RomVector, Control, Intc, Interrupt, IntcLanes };
bool configure_bundled(Cpu& cpu, BundledProgram program);
bool verify_bundled(const Cpu& cpu, BundledProgram program);
bool self_tests(Cpu& cpu, Emit emit, void* context);
void prepare_benchmark(Cpu& cpu);
bool verify_benchmark(const Cpu& cpu);
void report_cpu(const Cpu& cpu, Emit emit, void* context);
} // namespace vitasx2

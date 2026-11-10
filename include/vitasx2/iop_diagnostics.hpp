// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/iop.hpp"
#include "vitasx2/diagnostics.hpp"
#include <vector>
namespace vitasx2 {
bool iop_self_tests(const Cpu& ee,Emit emit,void* context);
void prepare_iop_smoke(IopCpu& cpu);
bool verify_iop_smoke(const IopCpu& cpu);
void prepare_iop_system_smoke(IopCpu& cpu);
bool verify_iop_system_smoke(const IopCpu& cpu);
TestStats iop_exception_tests(IopCpu& cpu,Emit emit,void* context,unsigned first_index);
TestStats iop_rom_tests(IopCpu& cpu,Emit emit,void* context,unsigned first_index);
bool prepare_iop_boot_smoke(IopCpu& cpu);
bool verify_iop_boot_smoke(const IopCpu& cpu);
TestStats iop_interrupt_tests(IopCpu& cpu,Emit emit,void* context,unsigned first_index);
void prepare_iop_interrupt_smoke(IopCpu& cpu);
bool verify_iop_interrupt_smoke(const IopCpu& cpu);
TestStats iop_merge_tests(IopCpu& cpu,Emit emit,void* context,unsigned first_index);
void prepare_iop_merge_smoke(IopCpu& cpu);
bool verify_iop_merge_smoke(const IopCpu& cpu);
TestStats iop_local_tests(IopCpu& cpu,Emit emit,void* context,unsigned first_index);
void prepare_iop_local_smoke(IopCpu& cpu);
bool verify_iop_local_smoke(const IopCpu& cpu);
TestStats iop_elf_tests(IopCpu& cpu,Emit emit,void* context,unsigned first_index);
std::vector<u8> make_iop_elf_smoke();
bool verify_iop_elf_smoke(const IopCpu& cpu,u32 entry=IopCpu::lab_entry);
void report_iop(const IopCpu& cpu,Emit emit,void* context);
} // namespace vitasx2

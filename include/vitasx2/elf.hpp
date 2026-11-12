// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <string>
#include <vector>

namespace vitasx2 {
class IopCpu;
struct ElfRange {u32 begin=0,files_end=0,end=0,flags=0;};
struct ElfImage {u32 entry=0,end=0;std::vector<ElfRange> ranges;};
// Transactional validation: a rejected ELF leaves CPU/RAM unchanged.
bool load_elf(Cpu& cpu, const std::vector<u8>& file, std::string& error,ElfImage* image=nullptr);
bool load_elf_file(Cpu& cpu, const char* path, std::string& error,ElfImage* image=nullptr);
// Static MIPS-I/O32 lab programs only; all segments must fit main IOP RAM.
bool load_elf(IopCpu& cpu,const std::vector<u8>& file,std::string& error);
bool load_elf_file(IopCpu& cpu,const char* path,std::string& error);
} // namespace vitasx2

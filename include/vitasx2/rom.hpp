// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <string>

namespace vitasx2 {
class IopCpu;
// Read exactly 4 MiB of raw ROM bytes. Success installs a copy without reset;
// any failure preserves the previous ROM, CPU and RAM. No BIOS identification.
bool load_rom_file(Cpu& cpu,const char* path,std::string& error);
bool load_rom_file(IopCpu& cpu,const char* path,std::string& error);
} // namespace vitasx2

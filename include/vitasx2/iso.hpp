// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <string>
#include <vector>

namespace vitasx2 {
struct IsoBoot {
    std::string volume, executable;
    u64 image_bytes = 0;
    u32 executable_bytes = 0;
};
// Raw 2048-byte-sector ISO9660 only. Bounded reads; never loads a whole disc.
// Finds SYSTEM.CNF BOOT2 and returns the real on-disc ELF, without emulating CDVD.
bool read_iso_boot(const char* path, IsoBoot& boot, std::vector<u8>& elf, std::string& error);
bool load_iso_boot(Cpu& cpu, const char* path, IsoBoot& boot, std::string& error);
} // namespace vitasx2

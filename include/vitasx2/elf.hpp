// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <string>
#include <vector>

namespace vitasx2 {
// Transactional validation: a rejected ELF leaves CPU/RAM unchanged.
bool load_elf(Cpu& cpu, const std::vector<u8>& file, std::string& error);
bool load_elf_file(Cpu& cpu, const char* path, std::string& error);
} // namespace vitasx2

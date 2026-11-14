// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
namespace vitasx2 {
// Original encoded EE diagnostic, shared by host/Vita. No HLE or BIOS.
bool prepare_mmu_lab(Cpu& cpu);
bool verify_mmu_lab(const Cpu& cpu);
}

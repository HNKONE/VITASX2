// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/graphics_elf.hpp"
#include <array>
namespace vitasx2 {
struct TraceEntry {u32 pc=0,opcode=0,service=0;bool delay=false,fetched=false,counted=false;};
struct Qualification {
    u32 entry=0;
    u64 attempts=0;
    unsigned count=0;
    std::array<TraceEntry,32> trace{}; // Chronological, most recent entries only.
};
// Diagnostic execution only; no syscall interception or instruction replacement.
Qualification qualify_elf(Cpu& cpu,u64 budget);
const char* qualification_stop(const Cpu& cpu);
bool write_qualification(const Cpu& cpu,const GifGs& gs,const GifDma& dma,
    const Qualification& run,const char* path,std::string& error);
} // namespace vitasx2

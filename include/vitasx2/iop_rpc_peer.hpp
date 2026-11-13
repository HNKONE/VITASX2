// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/iop.hpp"
#include "vitasx2/sif0_dma.hpp"
#include <vector>
namespace vitasx2::iop_rpc {
// Original bounded IOP programs, not native SIFCMD/FileIO IRX or an IOP OS.
// EmptyRomFileIo exposes an empty rom0: namespace: readonly OPEN -> -ENOENT,
// small READ on a failed descriptor -> 0 (pinned FileIO behavior), CLOSE ->
// -EBADF. No file data, host filesystem, writes or successful descriptors.
enum class Mode {Command,AbsentBind,EmptyRomFileIo};
constexpr u32 request=0x18000,state=0x19000,reply=0x1a000,
    server=0x1b000,arguments=0x1c000;
std::vector<u32> program(Mode mode);
// Install once on a fresh lab CPU. BREAK separates explicit transport phases;
// resume executes from its natural PC and never edits EE state.
bool install(IopCpu& cpu,Mode mode=Mode::Command);
// True means a diagnostic BREAK was reached; read_reply additionally checks
// successful completion (r2==0). Zero budget preserves the previous yield.
bool resume(IopCpu& cpu,u64 budget=4096);
// Observe only completed IOP-produced stream bytes, without fabricating data.
bool read_reply(const IopCpu& cpu,unsigned qwords,std::vector<Sif0Dma::Qword>& out);
} // namespace vitasx2::iop_rpc

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/iop_rpc_peer.hpp"
#include "vitasx2/sif.hpp"
// Compatibility names for the original command/absent-server regression cases.
namespace sif_cmd_lab {
using namespace vitasx2;
constexpr u32 request=iop_rpc::request,state=iop_rpc::state,reply=iop_rpc::reply;
inline std::vector<u32> program(bool absent_bind=false){return iop_rpc::program(absent_bind?iop_rpc::Mode::AbsentBind:iop_rpc::Mode::Command);}
inline bool install(IopCpu& i,bool absent_bind=false){return iop_rpc::install(i,absent_bind?iop_rpc::Mode::AbsentBind:iop_rpc::Mode::Command);}
inline bool resume(IopCpu& i){return iop_rpc::resume(i,1000);}
} // namespace sif_cmd_lab

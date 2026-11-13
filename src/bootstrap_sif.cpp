// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/sif.hpp"
namespace vitasx2 {
bool BootstrapKernel::sif_call(Cpu& c,u32 service,u64& result){
    if(!root_.active||!sif_bridge_||c.sif()!=sif_bridge_)return false;
    const u32 id=c.GPR.r[4].UL[0],input=c.GPR.r[5].UL[0];u32 value=0;
    if(id>=1&&id<=4){
        const u32 address=SifRegisters::ee_base+(id-1)*16;
        if(service==121){
            // SMCOM is IOP-owned. Unsupported writes retain a native syscall
            // exception instead of pretending to change another core's data.
            if(!SifRegisters::ee_writable_mapped(address,4)||!c.write(address,4,input))return false;
        }else{
            u64 observed=0;if(!c.read(address,4,observed))return false;value=u32(observed);
        }
    }else if(id>=0x80000000u&&id<=0x80000002u){
        const unsigned index=id-0x80000000u;
        if(service==121)sif_system_[index]=input;else value=sif_system_[index];
    }else return false;
    if(service==121){result=0;++sif_writes_;}
    else {result=u64(s64(s32(value)));++sif_reads_;}
    sif_last_register_=id;return true;
}
} // namespace vitasx2

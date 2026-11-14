// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/mmu_lab.hpp"
#include "vitasx2/ee_tlb.hpp"
#include <vector>
namespace vitasx2 {
namespace {
constexpr u32 entry=0x80100000;
u32 mt(unsigned rt,unsigned rd){return 0x40800000u|(rt<<16)|(rd<<11);}
u32 lui(unsigned rt,u32 hi){return 0x3c000000u|(rt<<16)|hi;}
u32 ori(unsigned rt,u32 lo){return 0x34000000u|(rt<<16)|lo;}
std::vector<u32> program(){
    return {lui(9,0xaa80),mt(9,4),
        lui(8,0x0040),mt(0,0),mt(0,5),mt(8,10),ori(9,0x8017),mt(9,2),ori(9,0xc017),mt(9,3),0x42000002,0x0000040f,
        lui(10,0x1234),0x354a5678,0xad0a0000,0x8d020000,
        lui(10,0x2468),0x354aace0,0xad0a1000,0x8d031000,
        ori(9,1),mt(9,0),lui(9,0x0060),mt(9,10),ori(9,0x4417),mt(9,2),ori(9,0x4817),mt(9,3),0x42000002,0x0000040f,
        lui(25,0x0060),0x0320f809,0,
        mt(0,0),mt(8,10),ori(9,0x8013),mt(9,2),ori(9,0xc017),mt(9,3),0x42000002,0x0000040f,
        0xad0a0000,0x8d040000,ori(5,0x55aa),lui(11,0x0100),0x8d650000,
        mt(8,10),ori(9,0xc011),mt(9,3),0x42000002,0x0000040f,0x8d051000,
        lui(11,0x0120),0x10000001,0xad6a0000,13};
}
bool put(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 word:words){if(!c.write(at,4,word))return false;at+=4;}return true;}
}
bool prepare_mmu_lab(Cpu& c){
    c.clear_rom();c.reset(entry);if(!c.ready())return false;
    // Refill vectors through a real guest jump to the shared exception handler.
    if(!put(c,0x80000000,{0x08000060,0})||!put(c,0x80000180,{
        0x401a6800,0x023a8825,0x401b4000,0x025b9026,0x26100001,
        0x401b7000,0x07400004,0,0x277b0004,0x10000002,0,0x277b0008,
        0x409b7000,0x42000018})||
        !put(c,0x80110000,{0x00433026,0x03e00008,0})||!put(c,entry,program()))return false;
    c.attach_tlb(std::make_shared<EeTlb>());c.exception_mode=ExceptionMode::Vector;
    return c.set_native_mmu(true);
}
bool verify_mmu_lab(const Cpu& c){
    u64 even=0,odd=0;c.read(0x200000,4,even);c.read(0x300000,4,odd);
    const auto& g=c.GPR.r;
    return c.native_mmu()&&c.stop==Stop::Break&&c.code==13&&
        c.instructions==program().size()+57&&c.pc==entry+program().size()*4&&
        !c.bootstrap()&&c.tlb()&&c.tlb()->indexed_writes()==4&&
        even==0x12345678&&odd==0x2468ace0&&g[2].UD[0]==even&&g[3].UD[0]==odd&&
        g[4].UD[0]==even&&g[5].UD[0]==0x55aa&&g[6].UD[0]==0x365cfa98&&
        g[16].UD[0]==4&&g[17].UD[0]==0xffffffff8000000cULL&&g[18].UD[0]==0x201000&&
        c.exception_count==4&&c.exception.cause==0x8000000c&&c.exception.bad_vaddr==0x01200000&&
        c.exception.vector==0x80000000&&c.exception.dispatched&&c.cp0.bad_vaddr==0x01200000&&
        c.cp0_context()==0xaa809000&&c.tlb()->registers().hi==0x01200000&&!(c.cp0.status&Cpu::status_exl);
}
} // namespace vitasx2

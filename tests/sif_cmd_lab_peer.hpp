// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/iop.hpp"
#include "vitasx2/sif.hpp"
#include <vector>

// Original decoded IOP laboratory program. This is a protocol fixture, not
// ps2sdk's IRX, an IOP OS, a native DMA9/10 implementation or an RPC server.
// Install once before execution; BREAK separates mailbox, INIT_CMD(0), and
// INIT_CMD(1), and optional absent-server BIND phases. The host only resumes
// at the natural PC after each BREAK.
namespace sif_cmd_lab {
using namespace vitasx2;
constexpr u32 request=0x18000,state=0x19000,reply=0x1a000;
inline std::vector<u32> program(bool absent_bind=false){
    std::vector<u32> p,failures;
    auto op=[&](u32 x){p.push_back(x);};
    auto imm=[&](unsigned rt,u32 v){op(0x3c000000u|(rt<<16)|(v>>16));op(0x34000000u|(rt<<21)|(rt<<16)|(v&0xffff));};
    auto lw=[&](unsigned rt,unsigned rs,u32 offset){op(0x8c000000u|(rs<<21)|(rt<<16)|offset);op(0);};
    auto sw=[&](unsigned rt,unsigned rs,u32 offset){op(0xac000000u|(rs<<21)|(rt<<16)|offset);};
    auto bad=[&](unsigned rs,unsigned rt){failures.push_back(u32(p.size()));op(0x14000000u|(rs<<21)|(rt<<16));op(0);};
    auto expect=[&](unsigned base,u32 offset,u32 value){lw(9,base,offset);imm(10,value);bad(9,10);};
    imm(8,SifRegisters::iop_base);imm(9,request);sw(9,8,16);imm(9,0x20000);sw(9,8,48);op(13);
    imm(8,request);imm(16,state);imm(17,reply);
    expect(8,0,20);expect(8,4,0);expect(8,8,0x80000002);expect(8,12,0);
    lw(11,8,16); // Learn the real EE receive address from INIT_CMD, never a host symbol.
    op(0x3169000f);bad(9,0); // ANDI t1,t3,15: quadword alignment.
    imm(10,0xfe000000);op((11u<<21)|(10u<<16)|(9u<<11)|0x24); // AND
    imm(10,0x20000000);bad(9,10); // Selected EE uncached RAM view only.
    imm(10,0x01ffffff);op((11u<<21)|(10u<<16)|(11u<<11)|0x24);
    // Require nonzero destination and room for all 32 payload bytes.
    op(0x2d690001);bad(9,0); // SLTIU t1,t3,1
    imm(10,Cpu::ram_size-32);op((10u<<21)|(11u<<16)|(9u<<11)|0x2b);bad(9,0);
    sw(11,16,0);imm(9,1);sw(9,16,4);op(13);
    expect(16,4,1);expect(8,0,16);expect(8,4,0);expect(8,8,0x80000002);expect(8,12,1);
    // Build an END destination-chain tag and SET_SREG(0,1) in IOP RAM.
    imm(9,0x70000002);sw(9,17,0);lw(11,16,0);sw(11,17,4);sw(0,17,8);sw(0,17,12);
    imm(9,24);sw(9,17,16);sw(0,17,20);imm(9,0x80000001);sw(9,17,24);sw(0,17,28);
    sw(0,17,32);imm(9,1);sw(9,17,36);sw(0,17,40);sw(0,17,44);
    imm(9,2);sw(9,16,4);op(0x24020000);op(13);
    if(absent_bind){
        // Selected missing-server RPC END. Validate the real BIND before any
        // response writes; all addresses echoed here were received from EE.
        expect(16,4,2);expect(8,0,64);expect(8,4,0);expect(8,8,0x80000009);expect(8,12,0);
        lw(11,16,0);imm(10,Cpu::ram_size-64);op((10u<<21)|(11u<<16)|(9u<<11)|0x2b);bad(9,0);
        lw(12,8,20);op(0x3189003f);bad(9,0);
        imm(10,0xfe000000);op((12u<<21)|(10u<<16)|(9u<<11)|0x24);imm(10,0x20000000);bad(9,10);
        imm(10,0x01ffffff);op((12u<<21)|(10u<<16)|(13u<<11)|0x24);
        op(0x2da90001);bad(9,0);imm(10,Cpu::ram_size-64);op((10u<<21)|(13u<<16)|(9u<<11)|0x2b);bad(9,0);
        lw(14,8,28);op(0x31c90003);bad(9,0);op(0x2dc90001);bad(9,0);
        imm(10,Cpu::ram_size-40);op((10u<<21)|(14u<<16)|(9u<<11)|0x2b);bad(9,0);
        lw(15,8,24);op(0x29e90001);bad(9,0); // Positive rpc_id.
        lw(9,8,16);op(0x31290001);imm(10,1);bad(9,10); // Busy packet.
        imm(9,0x70000004);sw(9,17,0);sw(11,17,4);sw(0,17,8);sw(0,17,12);
        imm(9,64);sw(9,17,16);sw(0,17,20);imm(9,0x80000008);sw(9,17,24);sw(0,17,28);
        sw(0,17,32);sw(12,17,36);sw(0,17,40);sw(14,17,44);
        imm(9,0x80000009);sw(9,17,48);
        for(unsigned off=52;off<80;off+=4)sw(0,17,off);
        imm(9,3);sw(9,16,4);op(0x24020000);op(13);
    }
    // Further resumes fail; malformed requests cannot commit a reply or state.
    const u32 failure=u32(p.size());op(0x2402ffff);op(13);op(0x1000fffd);op(0);
    for(u32 at:failures)p[at]|=u16(failure-at-1);
    return p;
}
inline bool install(IopCpu& i,bool absent_bind=false){
    if(!i.ready()||i.instructions||i.pc!=IopCpu::lab_entry)return false;
    const auto p=program(absent_bind);for(unsigned n=0;n<p.size();++n)if(!i.write(IopCpu::lab_entry+n*4,4,p[n]))return false;
    return true;
}
inline bool resume(IopCpu& i){
    if(i.stop==Stop::Break)i.stop=Stop::Running;
    return i.run(1000)==Stop::Break&&!i.exception_count;
}
} // namespace sif_cmd_lab

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_rpc_peer.hpp"
#include "vitasx2/sif.hpp"
#include <utility>
namespace vitasx2::iop_rpc {
std::vector<u32> program(Mode mode){
    // r8=request, r16=state, r17=output, r18=arguments; r9/r10/r13=scratch.
    // File calls retain r11=EE command buffer, r12=packet, r14=client,
    // r20=function, r21=result destination, r22=result, r23=read metadata,
    // r24=read destination/path cursor and r26=transfer size.
    if(mode!=Mode::Command&&mode!=Mode::AbsentBind&&mode!=Mode::EmptyRomFileIo)return {};
    std::vector<u32> p,failures;
    auto op=[&](u32 x){p.push_back(x);};
    auto imm=[&](unsigned rt,u32 v){op(0x3c000000u|(rt<<16)|(v>>16));op(0x34000000u|(rt<<21)|(rt<<16)|(v&0xffff));};
    auto lw=[&](unsigned rt,unsigned rs,u32 offset){op(0x8c000000u|(rs<<21)|(rt<<16)|offset);op(0);};
    auto sw=[&](unsigned rt,unsigned rs,u32 offset){op(0xac000000u|(rs<<21)|(rt<<16)|offset);};
    auto bad=[&](unsigned rs,unsigned rt){failures.push_back(u32(p.size()));op(0x14000000u|(rs<<21)|(rt<<16));op(0);};
    auto expect=[&](unsigned base,u32 offset,u32 value){lw(9,base,offset);imm(10,value);bad(9,10);};
    auto branch=[&](unsigned opcode,unsigned rs,unsigned rt){const unsigned at=p.size();op((opcode<<26)|(rs<<21)|(rt<<16));op(0);return at;};
    auto target=[&](unsigned at,unsigned to){p[at]|=u16(to-at-1);};
    auto physical=[&](unsigned reg,u32 bytes,unsigned alignment){
        op(0x30000000u|(reg<<21)|(9u<<16)|(alignment-1));bad(9,0);
        op(0x2c000001u|(reg<<21)|(9u<<16));bad(9,0);
        imm(10,Cpu::ram_size-bytes);op((10u<<21)|(reg<<16)|(9u<<11)|0x2b);bad(9,0);
    };
    auto disjoint=[&](unsigned a,u32 asize,unsigned b,u32 bsize){
        op(0x24000000u|(a<<21)|(9u<<16)|asize);
        op((b<<21)|(9u<<16)|(10u<<11)|0x2b);
        const unsigned clear=branch(4,10,0);
        op(0x24000000u|(b<<21)|(9u<<16)|bsize);
        op((a<<21)|(9u<<16)|(10u<<11)|0x2b);bad(10,0);
        target(clear,p.size());
    };
    auto disjoint_data=[&](unsigned a,u32 asize){
        op(0x24000000u|(a<<21)|(9u<<16)|asize);
        op((24u<<21)|(9u<<16)|(10u<<11)|0x2b);
        const unsigned clear=branch(4,10,0);
        op((24u<<21)|(26u<<16)|(9u<<11)|0x21);
        op((a<<21)|(9u<<16)|(10u<<11)|0x2b);bad(10,0);
        target(clear,p.size());
    };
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
    if(mode!=Mode::Command){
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
        if(mode==Mode::EmptyRomFileIo){expect(8,32,0x80000001);}
        imm(9,0x70000004);sw(9,17,0);sw(11,17,4);sw(0,17,8);sw(0,17,12);
        imm(9,64);sw(9,17,16);sw(0,17,20);imm(9,0x80000008);sw(9,17,24);sw(0,17,28);
        sw(0,17,32);sw(12,17,36);sw(0,17,40);sw(14,17,44);
        imm(9,0x80000009);sw(9,17,48);
        if(mode==Mode::EmptyRomFileIo){
            imm(19,server);imm(18,arguments);
            imm(9,0x80000001);sw(9,19,0);sw(18,19,8);
            sw(19,17,52);sw(18,17,56);sw(0,17,60);
            for(unsigned off=64;off<80;off+=4)sw(0,17,off);
            sw(14,16,12);sw(0,16,8);
        }else for(unsigned off=52;off<80;off+=4)sw(0,17,off);
        imm(9,3);sw(9,16,4);op(0x24020000);op(13);
    }
    if(mode==Mode::EmptyRomFileIo){
        const unsigned call=p.size();
        imm(17,reply);imm(18,arguments);expect(16,4,3);
        expect(8,4,arguments);expect(8,8,0x8000000a);expect(8,12,0);
        expect(8,44,4);expect(8,48,1);expect(8,52,server);
        lw(14,8,28);lw(10,16,12);bad(14,10);
        lw(12,8,20);op(0x3189003f);bad(9,0);
        imm(10,0xfe000000);op((12u<<21)|(10u<<16)|(9u<<11)|0x24);imm(10,0x20000000);bad(9,10);
        imm(10,0x01ffffff);op((12u<<21)|(10u<<16)|(13u<<11)|0x24);physical(13,64,64);
        lw(15,8,24);op(0x29e90001);bad(9,0);
        lw(9,8,16);op(0x31290001);imm(10,1);bad(9,10);
        lw(11,16,0);physical(11,64,16);
        lw(21,8,40);physical(21,16,16);disjoint(11,64,21,16);
        lw(26,8,36);op((26u<<16)|(9u<<11)|(8u<<6));op(0x35290040);lw(10,8,0);bad(9,10);
        lw(20,8,32);
        const unsigned open_case=branch(4,20,0);imm(9,2);const unsigned read_case=branch(4,20,9);imm(9,1);const unsigned close_case=branch(4,20,9);
        imm(9,1);bad(9,0); // Unselected operation, no reply/state writes.
        target(open_case,p.size());
        expect(8,36,272);expect(18,0,1);expect(18,4,0x306d6f72);
        op(0x92490008);imm(10,':');bad(9,10);op(0x92490009);op(0);op(0x2d290001);bad(9,0);
        op(0x26580009);imm(25,251);
        const unsigned scan=p.size();op(0x93090000);op(0);const unsigned nul=branch(4,9,0);
        op(0x27180001);op(0x2739ffff);const unsigned more=branch(5,25,0);target(more,scan);imm(9,1);bad(9,0);
        target(nul,p.size());imm(22,u32(-2));const unsigned opened=branch(4,0,0);
        target(close_case,p.size());expect(8,36,4);lw(13,18,0);op((13u<<21)|(9u<<11)|0x2a);imm(10,1);bad(9,10);imm(22,u32(-9));const unsigned closed=branch(4,0,0);
        target(read_case,p.size());expect(8,36,16);lw(13,18,0);op((13u<<21)|(9u<<11)|0x2a);imm(10,1);bad(9,10);
        lw(26,18,8);op(0x2f490010);imm(10,1);bad(9,10); // Small read0..15 only.
        lw(24,18,4);physical(24,1,1);imm(10,Cpu::ram_size);op((10u<<21)|(24u<<16)|(10u<<11)|0x23);op((10u<<21)|(26u<<16)|(9u<<11)|0x2b);bad(9,0);
        lw(23,18,12);physical(23,48,16);disjoint(23,48,11,64);disjoint(23,48,21,16);
        disjoint_data(23,48);disjoint_data(21,16);disjoint_data(11,64);
        // Pinned FileIO discards the negative io_read result and returns zero
        // bytes, with size1/size2 zero and the original dest1 pointer.
        imm(22,0);imm(9,0x10000003);sw(9,17,0);sw(23,17,4);sw(0,17,8);sw(0,17,12);
        sw(0,17,16);sw(0,17,20);sw(24,17,24);sw(0,17,28);
        for(unsigned off=32;off<64;off+=4)sw(0,17,off);
        op(0x26310040); // Append common result/END after the metadata chain.
        target(opened,p.size());target(closed,p.size());
        imm(9,0x10000001);sw(9,17,0);sw(21,17,4);sw(0,17,8);sw(0,17,12);
        sw(22,17,16);sw(0,17,20);sw(0,17,24);sw(0,17,28);
        imm(9,0x70000004);sw(9,17,32);sw(11,17,36);sw(0,17,40);sw(0,17,44);
        imm(9,0x440);sw(9,17,48);sw(21,17,52);imm(9,0x80000008);sw(9,17,56);sw(0,17,60);
        sw(0,17,64);sw(12,17,68);sw(0,17,72);sw(14,17,76);imm(9,0x8000000a);sw(9,17,80);
        for(unsigned off=84;off<112;off+=4)sw(0,17,off);
        lw(9,16,8);op(0x25290001);sw(9,16,8);
        op(0x26310070);imm(10,reply);op((17u<<21)|(10u<<16)|(9u<<11)|0x23);op((9u<<16)|(9u<<11)|(4u<<6)|2);sw(9,16,16);
        op(0x24020000);op(13);const unsigned again=branch(4,0,0);target(again,call);
    }
    // Further resumes fail; malformed requests cannot commit a reply or state.
    const u32 failure=u32(p.size());op(0x2402ffff);op(13);op(0x1000fffd);op(0);
    for(u32 at:failures)p[at]|=u16(failure-at-1);
    return p;
}
bool install(IopCpu& i,Mode mode){
    if(!i.ready()||i.instructions||i.pc!=IopCpu::lab_entry)return false;
    const auto p=program(mode);if(p.empty()||p.size()>0x8000/4||!i.main_ram_mapped(IopCpu::lab_entry,p.size()*4))return false;
    for(unsigned n=0;n<p.size();++n)if(!i.write(IopCpu::lab_entry+n*4,4,p[n]))return false;
    return true;
}
bool resume(IopCpu& i,u64 budget){
    if(!budget)return false;
    if(i.stop==Stop::Break)i.stop=Stop::Running;
    return i.run(budget)==Stop::Break&&!i.exception_count;
}
bool read_reply(const IopCpu& i,unsigned qwords,std::vector<Sif0Dma::Qword>& out){
    if(i.stop!=Stop::Break||i.exception_count||i.r[2]||(qwords!=3&&qwords!=5&&qwords!=7&&qwords!=11))return false;
    u32 phase=0,calls=0,length=0;
    if(!i.read(state+4,4,phase)||!i.read(state+8,4,calls)||!i.read(state+16,4,length))return false;
    const bool command=qwords==3&&phase==2,bind=qwords==5&&phase==3&&!calls;
    const bool file=(qwords==7||qwords==11)&&phase==3&&calls&&length==qwords;
    if(!command&&!bind&&!file)return false;
    std::vector<Sif0Dma::Qword> result;
    for(unsigned n=0;n<qwords;++n){u32 w[4]{};for(unsigned k=0;k<4;++k)if(!i.read(reply+n*16+k*4,4,w[k]))return false;result.push_back({u64(w[0])|(u64(w[1])<<32),u64(w[2])|(u64(w[3])<<32)});}
    out=std::move(result);return true;
}
} // namespace vitasx2::iop_rpc

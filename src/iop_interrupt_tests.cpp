// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include <cstdio>
#include <initializer_list>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,vector=0x80000080,stat=IopCpu::intc_stat_address;
constexpr u32 mask=IopCpu::intc_mask_address,ctrl=IopCpu::intc_control_address,brk=13,rfe=0x42000010;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 reg(unsigned fn,unsigned rs,unsigned rt,unsigned rd){return (rs<<21)|(rt<<16)|(rd<<11)|fn;}
u32 cop(bool write,unsigned rt,unsigned rd){return 0x40000000u|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
void program(IopCpu& c,std::initializer_list<u32> words) {
    c.reset();u32 at=base;for(u32 word:words){c.write(at,4,word);at+=4;}
}
u32 read(const IopCpu& c,u32 at){u32 v=0;c.read(at,4,v);return v;}
const u32 handler[]={cop(false,4,13),imm(9,0,27,-5),imm(0x2b,8,27,0),cop(false,26,14),reg(8,26,0,0),rfe};
void install_handler(IopCpu& c) {for(unsigned n=0;n<6;++n)c.write(vector+4*n,4,handler[n]);}
void enable(IopCpu& c) {
    c.r[8]=stat;c.write(mask,4,4);c.write(ctrl,4,1);c.request_intc(2);c.cp0.status=0x401;c.exception_mode=ExceptionMode::Vector;
}
std::vector<u64> state(const IopCpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.instructions,u64(c.stop),c.delay_slot,c.fault_delay,c.fault_pc,
        c.fault_address,c.hi,c.lo,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.exception_count,
        c.exception.valid,c.exception.cause,c.exception.epc,c.exception.bad_vaddr,c.exception.vector,c.exception.dispatched,
        u64(c.exception_mode),c.intc_status(),c.intc_mask(),c.intc_control(),c.intc_pending(),c.has_rom()};
    for(u32 x:c.r)v.push_back(x);
    for(u32 at:{0u,0x300u,base,base+4,base+36})v.push_back(read(c,at));
    return v;
}
void request_bits(IopCpu& c,u32 bits){for(unsigned n=0;n<32;++n)if((bits>>n)&1)c.request_intc(n);}
}
void prepare_iop_interrupt_smoke(IopCpu& c) {
    program(c,{imm(15,0,8,0x1f80),imm(13,8,8,0x1070),imm(9,0,9,4),imm(0x2b,8,9,4),
        imm(9,0,10,1),imm(0x2b,8,10,8),imm(9,0,11,0x401),cop(true,11,12),imm(9,0,2,0x3579),brk});
    install_handler(c);c.request_intc(2);c.exception_mode=ExceptionMode::Vector;
}
bool verify_iop_interrupt_smoke(const IopCpu& c) {
    return c.stop==Stop::Break && c.instructions==16 && c.code==brk && c.fault_pc==base+36
        && c.pc==base+40 && c.next_pc==base+44 && !c.delay_slot && !c.fault_delay && !c.fault_address
        && !c.r[0] && c.r[2]==0x3579 && c.r[4]==0x400 && c.r[8]==stat && c.r[9]==4 && c.r[10]==1
        && c.r[11]==0x401 && c.r[26]==base+32 && c.r[27]==0xfffffffb && !c.hi && !c.lo
        && c.cp0.status==0x401 && !c.cp0.cause && c.cp0.epc==base+32 && !c.cp0.bad_vaddr
        && c.exception_count==1 && c.exception.valid && c.exception.cause==0x400 && c.exception.epc==base+32
        && !c.exception.bad_vaddr && c.exception.vector==vector && c.exception.dispatched
        && c.exception_mode==ExceptionMode::Vector && !c.intc_status() && c.intc_mask()==4
        && c.intc_control()==1 && !c.intc_pending() && !read(c,0x300);
}
TestStats iop_interrupt_tests(IopCpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats result;
    auto check=[&](const char* name,bool ok){
        ++result.total;result.passed+=ok;char s[190];
        std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS" : "FAIL",first_index+result.total,name);emit(context,s);
    };
    c.clear_rom();program(c,{brk});enable(c);c.reset();
    bool reset=!c.intc_status() && !c.intc_mask() && !c.intc_control() && !c.intc_pending() && !(c.cp0.cause&0x400);
    prepare_iop_boot_smoke(c);enable(c);reset &= c.reset_boot() && !c.intc_status() && !c.intc_mask() && !c.intc_control() && !(c.cp0.cause&0x400);
    c.clear_rom();check("INTC lab/boot reset clears STAT, MASK, CTRL and raw IP2",reset);

    bool mapping=true;program(c,{brk});c.request_intc(2);
    for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        u32 value=0;mapping &= c.read(stat|alias,4,value) && value==4 && c.write(mask|alias,4,0x12345678)
            && c.read(mask|alias,4,value) && value==0x12345678 && c.write(ctrl|alias,4,1)
            && c.read(ctrl|alias,4,value) && value==1;
    }
    for(u32 bad:{stat-4,ctrl+4,stat+1,mask+2,0x3f801070u,0xdf801070u,0xff801070u}) {
        u32 value=0xabcdef;mapping &= !c.read(bad,4,value) && value==0xabcdef && !c.write(bad,4,0);
    }
    check("INTC exact 32-bit registers share physical/KSEG aliases without holes or fake views",mapping);

    program(c,{brk});bool and_ack=true;
    for(u32 command=0;command<65536;++command) {
        c.write(stat,4,0);request_bits(c,0xa5a55a5a);const u32 value=0xffff0000u|command;
        and_ack &= c.write(stat,4,value) && c.intc_status()==(0xa5a55a5au&value);
    }
    c.write(stat,4,0);c.write(stat,4,0xffffffff);and_ack &= c.intc_status()==0;
    check("I_STAT AND acknowledgement covers all low-half commands and never synthesizes IRQs",and_ack);

    program(c,{brk});bool assign=true;
    for(u32 value=0;value<65536;++value) {
        const u32 bits=0xa5a50000u|value;
        assign &= c.write(mask,4,bits) && c.write(mask,4,bits) && c.intc_mask()==bits;
    }
    for(u32 value:{0u,0x80000000u,0xffffffffu})assign &= c.write(mask,4,value) && c.intc_mask()==value;
    check("I_MASK assigns full words instead of EE-style XOR; all 65536 low values",assign);

    program(c,{brk});c.write(mask,4,4);c.request_intc(2);bool control=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(u32 bits:{0u,1u,2u,0x80000000u,0xffffffffu}) {
        c.write(ctrl|alias,4,bits);u32 value=0;
        control &= c.read(ctrl|alias,4,value) && value==bits && c.intc_control()==bits && c.intc_pending()==bool(bits);
        control &= c.bus_read(ctrl|alias,4,value) && value==bits && !c.intc_control() && !c.intc_pending()
            && !(c.cp0.cause&0x400) && c.intc_status()==4;
    }
    check("I_CTRL bus read returns and clears full control; host inspection is non-consuming",control);

    program(c,{brk});bool latch=true;
    for(unsigned n=0;n<32;++n)latch &= c.request_intc(n) && c.request_intc(n);
    const auto latched=state(c);latch &= c.intc_status()==0xffffffff && !c.request_intc(32) && !c.request_intc(255) && state(c)==latched;
    check("Synthetic requests latch bits 0..31, coalesce and reject invalid indices",latch);

    bool loads=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned rt:{0u,1u,2u})for(unsigned index=0;index<3;++index) {
        program(c,{imm(0x23,1,rt,0),brk});c.request_intc(31);c.write(mask,4,0x80000000);c.write(ctrl,4,0x12345678);
        c.r[1]=(stat+4*index)|alias;const u32 expected=index==2 ? 0x12345678u : 0x80000000u;
        loads &= c.run(4)==Stop::Break && c.r[rt]==(rt ? expected : 0) && c.intc_control()==(index==2 ? 0u : 0x12345678u);
    }
    check("LW INTC aliases and r0/base aliases retain read side effects and raw word values",loads);

    bool stores=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned index=0;index<3;++index) {
        program(c,{imm(0x2b,1,2,0),brk});c.request_intc(2);c.request_intc(9);c.r[1]=(stat+4*index)|alias;c.r[2]=0xfffffffb;
        stores &= c.run(4)==Stop::Break && (index==0 ? c.intc_status()==512 : index==1 ? c.intc_mask()==0xfffffffb : c.intc_control()==0xfffffffb);
    }
    check("SW uses selected IOP AND/assignment semantics through all aliases",stores);

    program(c,{brk});enable(c);c.cp0.status=0;bool widths=true;const auto saved=state(c);
    for(unsigned width:{0u,1u,2u,3u,8u})for(u32 at:{stat,mask,ctrl}) {
        u32 value=0x12345678;
        widths &= !c.read(at,width,value) && value==0x12345678 && !c.bus_read(at,width,value)
            && !c.write(at,width,0) && state(c)==saved;
    }
    for(unsigned op:{0x20u,0x21u,0x24u,0x25u,0x28u,0x29u,0x22u,0x26u,0x2au,0x2eu}) {
        program(c,{imm(op,1,2,0),brk});enable(c);c.cp0.status=0;c.r[1]=ctrl;c.r[2]=0xdeadbeef;
        c.run(4);widths &= c.stop==(op==0x22 || op==0x26 || op==0x2a || op==0x2e ? Stop::Unsupported : Stop::AddressError)
            && c.intc_control()==1 && c.r[2]==0xdeadbeef && !c.exception_count;
    }
    check("Unsupported widths and merge accesses reject without consuming CTRL or partial writes",widths);

    bool alignment=true;
    for(unsigned op:{0x23u,0x2bu})for(unsigned rt:{0u,2u}) {
        program(c,{imm(4,0,0,2),imm(op,1,rt,1),brk,brk});c.r[1]=ctrl;c.write(ctrl,4,1);
        alignment &= c.run(4)==Stop::AddressError && c.cp0.cause==(op==0x23 ? 0x80000010u : 0x80000014u)
            && c.cp0.epc==base && c.cp0.bad_vaddr==ctrl+1 && c.intc_control()==1;
    }
    check("Misaligned LW/SW preserve real AdEL/AdES, delay EPC/BD and controller state",alignment);

    program(c,{brk});c.write(ctrl,4,1);c.pc=ctrl;c.next_pc=ctrl+4;
    check("MMIO is never executable or RAM-mapped; fetch cannot consume I_CTRL",!c.mapped(ctrl,4) && !c.writable_mapped(ctrl,4)
        && c.run(1)==Stop::AddressError && !c.instructions && c.intc_control()==1 && !c.exception_count);

    bool gates=true;
    for(bool ie:{false,true})for(bool im:{false,true})for(bool bev:{false,true})for(bool overlap:{false,true})
        for(u32 control_bits:{0u,1u,2u})for(u32 ku:{0u,2u}) {
            program(c,{brk});c.write(mask,4,overlap ? 4 : 8);c.write(ctrl,4,control_bits);c.request_intc(2);
            const u32 status=(ie ? 1u : 0)|(im ? 0x400u : 0)|(bev ? IopCpu::status_bev : 0)|ku;
            c.cp0.status=status;c.exception_mode=ExceptionMode::Vector;c.run(1);
            const bool delivered=ie && im && overlap && control_bits;
            gates &= delivered ? c.exception_count==1 && !c.instructions && c.pc==(bev ? 0xbfc00180u : vector)
                && c.cp0.cause==0x400 && c.cp0.epc==base && c.cp0.status==((status&~0x3fu)|((status&15)*4))
                : !c.exception_count && c.stop==Stop::Break && c.instructions==1;
        }
    check("IRQ gates cover IEc, IM2, overlap, full CTRL, KU modes and BEV vectors",gates);

    program(c,{brk});enable(c);c.exception_mode=ExceptionMode::Stop;c.cp0.cause=0x8000037c;c.cp0.bad_vaddr=0x12345678;c.r[2]=99;
    check("Diagnostic IRQ counts no instruction, preserves BadVAddr and records ExcCode zero",c.run(4)==Stop::Exception
        && !c.instructions && c.exception_count==1 && c.exception.cause==0x700 && c.cp0.cause==0x700
        && c.cp0.epc==base && c.cp0.status==0x404 && c.cp0.bad_vaddr==0x12345678 && c.r[2]==99 && !c.exception.dispatched);

    prepare_iop_interrupt_smoke(c);
    check("IRQ smoke acknowledges I_STAT and JR/RFE resumes the interrupted instruction",c.run(100)==Stop::Break && verify_iop_interrupt_smoke(c));

    std::vector<u8> rom(IopCpu::rom_size,0);
    for(unsigned n=0;n<6;++n)for(unsigned b=0;b<4;++b)rom[0x180+4*n+b]=u8(handler[n]>>(8*b));
    c.load_rom(rom.data(),rom.size());program(c,{imm(9,0,2,42),brk});enable(c);c.cp0.status|=IopCpu::status_bev;
    check("BEV IRQ enters the original ROM handler, acknowledges and returns to RAM",c.run(32)==Stop::Break
        && c.instructions==8 && c.r[2]==42 && c.r[4]==0x400 && c.exception_count==1 && c.exception.vector==0xbfc00180
        && !c.intc_status() && !c.intc_pending() && c.cp0.status==(IopCpu::status_bev|0x401));

    c.clear_rom();program(c,{brk});enable(c);c.cp0.status|=IopCpu::status_bev;
    check("Missing BEV ROM faults on fetch after recording one IRQ only",c.run(4)==Stop::AddressError && !c.instructions
        && c.exception_count==1 && c.exception.vector==0xbfc00180 && c.fault_pc==0xbfc00180);

    program(c,{brk});enable(c);c.write(vector,4,cop(false,26,14));c.write(vector+4,4,reg(8,26,0,0));c.write(vector+8,4,rfe);
    c.run(8);bool retrigger=c.stop==Stop::Budget && c.instructions==6 && c.exception_count==2 && c.pc==base && c.cp0.status==0x401;
    check("Unacknowledged level retriggers after RFE within bounded step attempts",retrigger && c.run(1)==Stop::Budget && c.exception_count==3 && c.instructions==6);

    program(c,{imm(9,0,2,42),brk});enable(c);
    const u32 disable[]={cop(false,4,13),imm(0x23,8,0,8),cop(false,26,14),reg(8,26,0,0),rfe};
    for(unsigned n=0;n<5;++n)c.write(vector+4*n,4,disable[n]);
    check("LW to r0 consumes I_CTRL in a handler, leaving STAT latched without retrigger",c.run(32)==Stop::Break
        && c.instructions==7 && c.r[2]==42 && c.r[4]==0x400 && c.intc_status()==4 && !c.intc_control()
        && !c.intc_pending() && !c.cp0.cause && c.exception_count==1);

    program(c,{imm(4,0,0,3),imm(9,3,3,1),brk,brk,imm(9,0,2,42),brk});install_handler(c);
    c.r[8]=stat;c.write(mask,4,4);c.write(ctrl,4,1);c.cp0.status=0x401;c.exception_mode=ExceptionMode::Vector;c.run(1);c.request_intc(2);c.run(1);
    bool slot=c.exception.cause==0x80000400 && c.exception.epc==base && c.pc==vector && !c.delay_slot;
    check("IRQ before a delay slot records BD/EPC; return replays the branch once",slot && c.run(32)==Stop::Break
        && c.r[3]==1 && c.r[2]==42 && c.instructions==11 && c.exception_count==1);

    program(c,{imm(4,0,0,3),imm(0x2b,8,9,8),brk,brk,imm(9,0,2,42),brk});install_handler(c);
    c.r[8]=stat;c.r[9]=1;c.write(mask,4,4);c.request_intc(2);c.cp0.status=0x401;c.exception_mode=ExceptionMode::Vector;c.run(2);c.run(1);
    bool target=c.exception.cause==0x400 && c.exception.epc==base+16 && !c.delay_slot;
    check("CTRL activation in a completed slot delivers at its target without BD",target && c.run(32)==Stop::Break
        && c.r[2]==42 && c.instructions==10 && c.exception_count==1);

    program(c,{12,brk});enable(c);c.cp0.status=0x400;c.write(vector,4,brk);
    check("Pending IP2 is retained in synchronous exceptions while IEc blocks IRQ entry",c.run(4)==Stop::Break
        && c.instructions==2 && c.exception_count==1 && c.exception.cause==0x420 && c.cp0.epc==base && c.intc_pending());

    program(c,{brk});enable(c);c.run(0);bool bounded=!c.instructions && !c.exception_count && c.pc==base;
    c.stop=Stop::Cancelled;const auto stopped=state(c);
    bounded &= !c.step() && c.run(100)==Stop::Cancelled && state(c)==stopped;
    program(c,{brk});install_handler(c);enable(c);c.pc=0xd0000000;c.next_pc=c.pc+4;
    bounded &= c.run(16)==Stop::AddressError && c.fault_pc==0xd0000000 && c.instructions==6
        && c.exception_count==1 && c.exception.epc==0xd0000000 && !c.intc_pending();
    check("Zero/stopped budgets block IRQ; boundary entry precedes an unmapped fetch",bounded);

    prepare_iop_interrupt_smoke(c);c.run(100);const auto finished=state(c);bool chunks=verify_iop_interrupt_smoke(c);
    prepare_iop_interrupt_smoke(c);for(unsigned n=0;n<32 && c.stop==Stop::Running;++n)c.step();chunks &= state(c)==finished;
    for(u64 budget=1;budget<=24;++budget) {
        prepare_iop_interrupt_smoke(c);
        for(unsigned n=0;n<32 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        chunks &= state(c)==finished && verify_iop_interrupt_smoke(c);
    }
    check("IRQ smoke matches public step and every work budget 1..24",chunks);

    prepare_iop_interrupt_smoke(c);c.run(100);bool negative=verify_iop_interrupt_smoke(c);
    --c.instructions;negative &= !verify_iop_interrupt_smoke(c);++c.instructions;
    ++c.fault_pc;negative &= !verify_iop_interrupt_smoke(c);--c.fault_pc;
    c.write(mask,4,0);negative &= !verify_iop_interrupt_smoke(c);c.write(mask,4,4);
    c.write(ctrl,4,0);negative &= !verify_iop_interrupt_smoke(c);c.write(ctrl,4,1);
    c.request_intc(2);negative &= !verify_iop_interrupt_smoke(c);c.write(stat,4,0xfffffffb);
    c.exception.cause^=1;negative &= !verify_iop_interrupt_smoke(c);c.exception.cause^=1;
    c.r[2]^=1;negative &= !verify_iop_interrupt_smoke(c);c.r[2]^=1;
    check("IRQ verifier rejects wrong count, PC, controller, event and result state",negative && verify_iop_interrupt_smoke(c));
    return result;
}
} // namespace vitasx2

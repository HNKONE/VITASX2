// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sif_diagnostics.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 eb=0x00100000,ib=IopCpu::lab_entry,ep=SifRegisters::ee_base,ip=SifRegisters::iop_base;
constexpr u32 ec=ep+0x40,ic=ip+0x40,vector=0x80000080,stat=IopCpu::intc_stat_address,brk=13,rfe=0x42000010;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 reg(unsigned fn,unsigned rs,unsigned rd=0){return (rs<<21)|(rd<<11)|fn;}
u32 cop(bool write,unsigned rt,unsigned rd){return 0x40000000u|(write ? 4u<<21 : 0)|(rt<<16)|(rd<<11);}
const u32 handler[]={cop(false,4,13),imm(15,0,12,0x1d00),imm(0x23,12,13,0),imm(9,13,2,1),
    imm(0x2b,12,2,0x10),imm(0x2b,12,10,0x20),imm(0x2b,12,10,0x30),imm(9,0,27,-3),
    imm(0x2b,8,27,0),cop(false,26,14),reg(8,26),rfe};
void ee_program(Cpu& e,std::initializer_list<u32> words) {
    std::memset(&e.GPR,0,sizeof(e.GPR));e.cp0={};e.exception={};e.exception_count=e.instructions=0;
    e.pc=eb;e.next_pc=eb+4;e.code=e.fault_pc=e.fault_address=0;e.delay_slot=false;
    e.stop=Stop::Running;e.exception_mode=ExceptionMode::Stop;
    u32 at=eb;for(u32 word:words){e.write(at,4,word);at+=4;}
}
void iop_program(IopCpu& i,std::initializer_list<u32> words){i.reset();u32 at=ib;for(u32 word:words){i.write(at,4,word);at+=4;}}
void enable(IopCpu& i) {
    i.r[8]=stat;i.r[10]=1;i.write(stat+4,4,2);i.write(stat+8,4,1);i.cp0.status=0x401;i.exception_mode=ExceptionMode::Vector;
}
void install_handler(IopCpu& i){for(unsigned n=0;n<12;++n)i.write(vector+n*4,4,handler[n]);}
std::vector<u32> bus(const SifRegisters& b){return {b.mscom(),b.smcom(),b.msflg(),b.smflg(),b.control(),u32(b.iop_request_pending())};}
std::vector<u64> state(const Cpu& e,const IopCpu& i,const SifRegisters& b) {
    std::vector<u64> v={e.pc,e.next_pc,e.code,e.fault_pc,e.instructions,u64(e.stop),e.delay_slot,e.exception_count,
        i.pc,i.next_pc,i.code,i.fault_pc,i.instructions,u64(i.stop),i.delay_slot,i.cp0.status,i.cp0.cause,i.cp0.epc,
        i.cp0.bad_vaddr,i.exception_count,i.exception.cause,i.exception.epc,i.exception.vector,i.exception.dispatched,
        i.intc_status(),i.intc_mask(),i.intc_control(),e.intc_status(),e.intc_mask(),b.mscom(),b.smcom(),
        b.msflg(),b.smflg(),b.control(),b.iop_request_pending()};
    for(unsigned n=0;n<32;++n){v.push_back(e.GPR.r[n].UD[0]);v.push_back(e.GPR.r[n].UD[1]);v.push_back(i.r[n]);}
    return v;
}
template<class Processor>
bool phase(Processor& c,u64 target,u64 chunk) {
    for(unsigned n=0;n<64 && c.instructions<target;++n) {
        if(c.stop!=Stop::Running && c.stop!=Stop::Budget)return false;
        c.run(std::min(chunk,target-c.instructions));
    }
    return c.instructions==target;
}
}
bool prepare_sif_irq_smoke(Cpu& e,IopCpu& i,const std::shared_ptr<SifRegisters>& b) {
    if(!e.ready() || !i.ready() || !b)return false;
    e.reset(eb);i.reset(ib);b->reset();e.attach_sif(b);i.attach_sif(b);i.exception_mode=ExceptionMode::Vector;
    const u32 ew[]={imm(15,0,8,0x1000),imm(13,8,8,0xf200),imm(15,0,9,0x1234),imm(13,9,9,0x5678),
        imm(0x2b,8,9,0),imm(9,0,10,1),imm(0x2b,8,10,0x20),imm(15,0,11,4),imm(0x2b,8,11,0x40),
        imm(0x23,8,12,0x30),imm(4,12,0,-2),0,imm(0x23,8,2,0x10),imm(0x2b,8,10,0x30),brk};
    const u32 iw[]={imm(15,0,8,0x1f80),imm(13,8,8,0x1070),imm(9,0,9,2),imm(0x2b,8,9,4),
        imm(9,0,10,1),imm(0x2b,8,10,8),imm(9,0,11,0x401),cop(true,11,12),imm(9,0,16,0x55),brk};
    for(unsigned n=0;n<15;++n)e.write(eb+4*n,4,ew[n]);
    for(unsigned n=0;n<10;++n)i.write(ib+4*n,4,iw[n]);
    install_handler(i);return true;
}
bool verify_sif_irq_smoke(const Cpu& e,const IopCpu& i,const SifRegisters& b) {
    return e.sif().get()==&b && i.sif().get()==&b && e.stop==Stop::Break && i.stop==Stop::Break
        && e.instructions==15 && i.instructions==22 && e.code==brk && i.code==brk
        && e.fault_pc==eb+56 && i.fault_pc==ib+36 && e.pc==eb+60 && e.next_pc==eb+64 && i.pc==ib+40 && i.next_pc==ib+44
        && !e.delay_slot && !i.delay_slot && !i.fault_delay && !e.fault_address && !i.fault_address
        && e.GPR.r[2].UD[0]==0x12345679 && i.r[2]==0x12345679 && !e.GPR.r[0].UD[0] && !i.r[0]
        && e.GPR.r[8].UD[0]==ep && e.GPR.r[9].UD[0]==0x12345678 && e.GPR.r[10].UD[0]==1
        && e.GPR.r[11].UD[0]==SifRegisters::request_iop && e.GPR.r[12].UD[0]==1
        && i.r[4]==0x400 && i.r[8]==stat && i.r[9]==2 && i.r[10]==1 && i.r[11]==0x401
        && i.r[12]==ip && i.r[13]==0x12345678 && i.r[16]==0x55 && i.r[26]==ib+32 && i.r[27]==0xfffffffd
        && i.cp0.status==0x401 && !i.cp0.cause && i.cp0.epc==ib+32 && !i.cp0.bad_vaddr
        && i.exception_count==1 && i.exception.valid && i.exception.cause==0x400 && i.exception.epc==ib+32
        && !i.exception.bad_vaddr && i.exception.vector==vector && i.exception.dispatched
        && !e.exception_count && !e.exception.valid && !e.intc_status() && !e.intc_mask()
        && !i.intc_status() && i.intc_mask()==2 && i.intc_control()==1 && !i.intc_pending()
        && b.mscom()==0x12345678 && b.smcom()==0x12345679 && !b.msflg() && !b.smflg()
        && !b.control() && !b.iop_request_pending();
}
bool run_sif_irq_smoke(Cpu& e,IopCpu& i,u64 chunk) {
    const auto b=e.sif();if(!chunk || !b || i.sif()!=b || e.instructions || i.instructions)return false;
    return phase(i,8,chunk) && phase(e,9,chunk) && phase(i,22,chunk) && phase(e,15,chunk) && verify_sif_irq_smoke(e,i,*b);
}
bool sif_irq_smoke(Cpu& e,IopCpu& i,Emit emit,void* context) {
    struct Restore {Cpu& e;IopCpu& i;std::shared_ptr<SifRegisters> a,b;~Restore(){e.attach_sif(a);i.attach_sif(b);}} restore{e,i,e.sif(),i.sif()};
    const auto b=std::make_shared<SifRegisters>();const bool ok=prepare_sif_irq_smoke(e,i,b) && run_sif_irq_smoke(e,i);
    emit(context,"SIF EE control -> IOP SBUS IRQ -> reply (bounded phases)");report_cpu(e,emit,context);report_iop(i,emit,context);
    char line[180];std::snprintf(line,sizeof(line),"SIF MSCOM=%08x SMCOM=%08x MSFLG=%08x SMFLG=%08x CTRL=%08x queued=%u",
        b->mscom(),b->smcom(),b->msflg(),b->smflg(),b->control(),unsigned(b->iop_request_pending()));emit(context,line);
    emit(context,ok ? "SIF IRQ SMOKE PASS" : "SIF IRQ SMOKE FAIL");return ok;
}
TestStats sif_control_tests(Cpu& e,IopCpu& i,Emit emit,void* context,unsigned first_index) {
    const auto b=e.sif();if(!b || i.sif()!=b){emit(context,"FAIL SIF CTRL: ports are not connected");return {0,24};}
    TestStats result;auto check=[&](const char* name,bool ok){
        ++result.total;result.passed+=ok;char s[190];std::snprintf(s,sizeof(s),"%s SIF %02u %s",ok ? "PASS" : "FAIL",first_index+result.total,name);emit(context,s);
    };
    b->reset();bool mapping=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        u64 ev=0;u32 iv=0;mapping &= e.read(ec|alias,4,ev) && ev==0xf0000102 && i.read(ic|alias,4,iv) && iv==0xf0000002;
    }
    check("CTRL aliases expose distinct forced EE/IOP read bits over one raw word",mapping);

    b->write_ee(ec,4,0x100);b->write_iop(ic,4,0x50);bool bit8=b->control()==0x150;
    b->write_ee(ec,4,0);bit8 &= b->control()==0x50;b->write_ee(ec,4,0x100);bit8 &= b->control()==0x150;
    for(unsigned op:{0x23u,0x27u}) {
        ee_program(e,{imm(op,1,2,0),brk});e.GPR.r[1].UD[0]=ec;
        bit8 &= e.run(4)==Stop::Break && e.GPR.r[2].UD[0]==(op==0x23 ? 0xfffffffff0000152ULL : 0xf0000152ULL);
    }
    check("EE writes assign CTRL bit 8 only; word loads retain LW/LWU extension",bit8);

    b->reset();bool queued=b->write_ee(ec,4,SifRegisters::request_iop) && b->iop_request_pending();
    b->write_ee(ec,4,SifRegisters::request_iop);queued &= b->take_iop_request() && !b->take_iop_request() && !b->control();
    check("EE CTRL bit 18 queues a coalescing IOP notification without changing stored data",queued);

    b->write_ee(ep,4,0x1234);b->write_ee(ec,4,0x100);b->write_iop(ic,4,0x50);const auto rejected=bus(*b);
    bool reject=!b->write_ee(ec,4,SifRegisters::ps1_reset|SifRegisters::request_iop|0x100) && bus(*b)==rejected;
    ee_program(e,{imm(0x2b,1,2,0),brk});e.GPR.r[1].UD[0]=ec;e.GPR.r[2].UD[0]=SifRegisters::ps1_reset|SifRegisters::request_iop;
    check("Unsupported PS1 reset commands reject atomically before any notification",reject && e.run(4)==Stop::AddressError && !e.exception_count && bus(*b)==rejected);

    const u32 lows[]={0x50,0x40,0x70,0x40,0x10,0,0x10,0,0xd0,0x40,0xf0,0x40,0x10,0,0x10,0};bool groups=true;
    for(unsigned n=0;n<16;++n){b->reset();b->write_iop(ic,4,0x50);b->write_iop(ic,4,n<<4);groups &= (b->control()&0xf0)==lows[n];}
    check("IOP CTRL selected groups clear on any overlap instead of per-bit XOR",groups);

    b->reset();b->write_ee(ec,4,0x100);const u32 inputs[]={0x20,0x20,0x80,0x80},outputs[]={0x2120,0x2100,0x2180,0x2100};bool mode=true;
    for(unsigned n=0;n<4;++n){b->write_iop(ic,4,inputs[n]);mode &= b->control()==outputs[n];}
    check("IOP 0x20/0x80 commands select raw 0x2000 status while preserving EE bit 8",mode);

    b->reset();bool widths=true;const auto unchanged=bus(*b);
    for(unsigned width:{0u,1u,2u,3u,8u,16u}) {
        u32 value=0xabcdef;widths &= !b->read_ee(ec,width,value) && !b->read_iop(ic,width,value) && value==0xabcdef
            && !b->write_ee(ec,width,SifRegisters::request_iop) && !b->write_iop(ic,width,0xf0) && bus(*b)==unchanged;
    }
    for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x37u,0x3fu,0x1eu,0x1fu}) {
        ee_program(e,{imm(op,1,2,0),brk});e.GPR.r[1].UD[0]=ec;e.GPR.r[2].UD[0]=SifRegisters::request_iop;
        widths &= e.run(4)==Stop::AddressError && bus(*b)==unchanged;
    }
    check("CTRL partial/merge/wide accesses reject before state or IRQ effects",widths);

    b->reset();iop_program(i,{brk});b->write_iop(ic,4,SifRegisters::request_iop|SifRegisters::ps1_reset);
    check("IOP CTRL commands never synthesize reverse or local SBUS interrupts",!b->iop_request_pending() && !b->control()
        && i.run(1)==Stop::Break && !i.intc_status() && !e.intc_status());

    b->reset();iop_program(i,{brk});b->write_ee(ec,4,SifRegisters::request_iop);i.run(0);bool stopped=b->iop_request_pending() && !i.intc_status();
    i.stop=Stop::Cancelled;stopped &= !i.step() && i.run(100)==Stop::Cancelled && b->iop_request_pending() && !i.intc_status();
    check("Stopped CPUs and zero budgets leave queued SBUS notifications untouched",stopped);

    iop_program(i,{0,brk});b->reset();b->write_ee(ec,4,SifRegisters::request_iop);i.run(1);
    check("The next advancing IOP boundary latches source 1 even when IRQ is masked",i.instructions==1 && i.intc_status()==2 && !i.exception_count && !b->iop_request_pending());

    bool gates=true;for(u32 status:{0u,1u,0x400u,0x401u})for(u32 mask:{0u,2u})for(u32 ctrl:{0u,1u}) {
        b->reset();iop_program(i,{brk});i.write(stat+4,4,mask);i.write(stat+8,4,ctrl);i.cp0.status=status;i.exception_mode=ExceptionMode::Vector;
        b->write_ee(ec,4,SifRegisters::request_iop);i.run(1);const bool delivered=status==0x401 && mask && ctrl;
        gates &= i.intc_status()==2 && !b->iop_request_pending() && (delivered ? i.exception_count==1 && !i.instructions && i.pc==vector : !i.exception_count && i.stop==Stop::Break);
    }
    check("SIF requests obey existing IOP IEc/IM2, I_MASK and I_CTRL gates",gates);

    b->reset();iop_program(i,{brk});enable(i);i.exception_mode=ExceptionMode::Stop;i.cp0.bad_vaddr=0x1234;b->write_ee(ec,4,SifRegisters::request_iop);
    check("Diagnostic SBUS IRQ counts no instruction and preserves BadVAddr",i.run(4)==Stop::Exception && !i.instructions
        && i.exception_count==1 && i.cp0.cause==0x400 && i.cp0.epc==ib && i.cp0.bad_vaddr==0x1234);

    check("Guest EE signal drives an IOP RAM handler, response and acknowledgement",prepare_sif_irq_smoke(e,i,b) && run_sif_irq_smoke(e,i));

    std::vector<u8> rom(IopCpu::rom_size,0);for(unsigned n=0;n<12;++n)for(unsigned byte=0;byte<4;++byte)rom[0x180+4*n+byte]=u8(handler[n]>>(8*byte));
    i.load_rom(rom.data(),rom.size());b->reset();iop_program(i,{imm(9,0,16,0x55),brk});enable(i);i.cp0.status|=IopCpu::status_bev;
    b->write_ee(ep,4,0x12345678);b->write_ee(ec,4,SifRegisters::request_iop);
    check("SBUS IRQ selects the installed BEV ROM handler and returns to RAM",i.run(64)==Stop::Break && i.instructions==14
        && i.r[2]==0x12345679 && i.r[16]==0x55 && i.exception.vector==0xbfc00180 && i.exception_count==1 && !i.intc_pending());

    i.clear_rom();b->reset();iop_program(i,{brk});enable(i);i.cp0.status|=IopCpu::status_bev;b->write_ee(ec,4,SifRegisters::request_iop);
    check("Missing BEV ROM stops after recording the SBUS IRQ once",i.run(8)==Stop::AddressError && !i.instructions && i.exception_count==1 && !b->iop_request_pending());

    b->reset();iop_program(i,{brk});enable(i);i.write(vector,4,cop(false,26,14));i.write(vector+4,4,reg(8,26));i.write(vector+8,4,rfe);
    b->write_ee(ec,4,SifRegisters::request_iop);i.run(8);
    check("Latched source retriggers after RFE even after the bridge queue was consumed",i.exception_count==2 && i.instructions==6 && i.intc_status()==2 && !b->iop_request_pending());

    prepare_sif_irq_smoke(e,i,b);phase(i,8,16);phase(e,9,16);i.run(10);
    bool again=i.instructions==17 && !i.intc_status() && !b->iop_request_pending();b->write_ee(ec,4,SifRegisters::request_iop);
    i.run(64);e.run(64);
    check("A new EE signal after guest acknowledgement is retained for a second IRQ",again && i.exception_count==2 && i.instructions==34
        && i.r[16]==0x55 && e.GPR.r[2].UD[0]==0x12345679 && !i.intc_pending() && !b->iop_request_pending());

    b->reset();iop_program(i,{imm(4,0,0,3),imm(9,3,3,1),brk,brk,imm(9,0,16,0x55),brk});enable(i);install_handler(i);
    b->write_ee(ep,4,0x12345678);i.run(1);b->write_ee(ec,4,SifRegisters::request_iop);i.run(1);
    bool delay=i.exception.cause==0x80000400 && i.exception.epc==ib;i.run(64);
    check("Queued SBUS entry before an IOP delay slot records BD and replays the branch",delay && i.stop==Stop::Break && i.r[3]==1 && i.r[16]==0x55 && i.exception_count==1);

    b->reset();iop_program(i,{0,brk});enable(i);ee_program(e,{imm(4,0,0,1),imm(0x2b,1,2,0),brk});e.GPR.r[1].UD[0]=ec;e.GPR.r[2].UD[0]=SifRegisters::request_iop;
    e.run(1);bool committed=!b->iop_request_pending();i.run(1);committed &= !i.intc_status();e.run(1);committed &= b->iop_request_pending();i.run(1);
    check("EE delay-slot stores queue only when committed; IOP records its own PC/BD",committed && i.exception.epc==ib+4 && i.exception.cause==0x400);

    b->reset();iop_program(i,{brk});enable(i);b->write_ee(ep+32,4,0xffffffff);b->write_iop(ip+48,4,0xffffffff);u32 word=0;b->read_ee(ec,4,word);
    check("Mailbox flags and CTRL reads do not create an SBUS request",i.run(1)==Stop::Break && !i.exception_count && !i.intc_status() && !b->iop_request_pending());

    b->reset();iop_program(i,{0,brk});i.attach_sif({});b->write_ee(ec,4,SifRegisters::request_iop);i.run(1);
    bool reconnect=b->iop_request_pending() && !i.intc_status();i.attach_sif(b);i.run(1);
    check("Detaching a port preserves the shared queued request until reconnect",reconnect && i.intc_status()==2 && !b->iop_request_pending());

    b->reset();iop_program(i,{0,0,brk});b->write_ee(ec,4,SifRegisters::request_iop);b->reset();i.run(1);bool reset=!i.intc_status();
    b->write_ee(ec,4,SifRegisters::request_iop);i.run(1);b->reset();
    check("Bus reset drops queued signals but does not erase already latched IOP STAT",reset && i.intc_status()==2 && !b->iop_request_pending() && !b->control());

    prepare_sif_irq_smoke(e,i,b);run_sif_irq_smoke(e,i);const auto finished=state(e,i,*b);bool budgets=true;
    prepare_sif_irq_smoke(e,i,b);const auto zero=state(e,i,*b);budgets &= !run_sif_irq_smoke(e,i,0) && state(e,i,*b)==zero;
    for(u64 chunk=1;chunk<=32;++chunk){prepare_sif_irq_smoke(e,i,b);budgets &= run_sif_irq_smoke(e,i,chunk) && state(e,i,*b)==finished;}
    prepare_sif_irq_smoke(e,i,b);for(unsigned n=0;n<8;++n)i.step();for(unsigned n=0;n<9;++n)e.step();for(unsigned n=0;n<15;++n)i.step();for(unsigned n=0;n<6;++n)e.step();
    check("IRQ exchange matches public step, zero work and chunks 1..32",budgets && state(e,i,*b)==finished);

    prepare_sif_irq_smoke(e,i,b);run_sif_irq_smoke(e,i);bool negative=verify_sif_irq_smoke(e,i,*b);
    --i.instructions;negative &= !verify_sif_irq_smoke(e,i,*b);++i.instructions;
    i.exception.epc^=4;negative &= !verify_sif_irq_smoke(e,i,*b);i.exception.epc^=4;
    b->write_ee(ec,4,0x100);negative &= !verify_sif_irq_smoke(e,i,*b);b->write_ee(ec,4,0);
    b->write_ee(ec,4,SifRegisters::request_iop);negative &= !verify_sif_irq_smoke(e,i,*b);b->take_iop_request();
    i.write(stat+4,4,0);negative &= !verify_sif_irq_smoke(e,i,*b);i.write(stat+4,4,2);
    check("IRQ exchange verifier rejects wrong count, event, CTRL, queue and controller state",negative && verify_sif_irq_smoke(e,i,*b));
    return result;
}
} // namespace vitasx2

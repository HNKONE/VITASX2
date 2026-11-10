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
constexpr u32 eb=0x00100000,ib=IopCpu::lab_entry,eport=SifRegisters::ee_base,iport=SifRegisters::iop_base,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
struct Restore {
    Cpu& ee;IopCpu& iop;
    std::shared_ptr<SifRegisters> old_ee,old_iop;
    Restore(Cpu& e,IopCpu& i):ee(e),iop(i),old_ee(e.sif()),old_iop(i.sif()){}
    ~Restore(){ee.attach_sif(old_ee);iop.attach_sif(old_iop);}
};
void start(Cpu& c,std::initializer_list<u32> words) {
    std::memset(&c.GPR,0,sizeof(c.GPR));c.HI={};c.LO={};std::memset(c.fpr,0,sizeof(c.fpr));
    c.fpu_acc=c.fcr31=c.sa=c.code=c.fault_pc=c.fault_address=0;c.cp0={};c.exception={};
    c.exception_count=c.instructions=0;c.pc=eb;c.next_pc=eb+4;c.delay_slot=false;c.stop=Stop::Running;
    c.exception_mode=ExceptionMode::Stop;u32 at=eb;for(u32 word:words){c.write(at,4,word);at+=4;}
}
void start(IopCpu& c,std::initializer_list<u32> words){c.reset();u32 at=ib;for(u32 word:words){c.write(at,4,word);at+=4;}}
std::vector<u32> bus_state(const SifRegisters& b){return {b.mscom(),b.smcom(),b.msflg(),b.smflg()};}
template<class Processor>
bool phase(Processor& cpu,u64 target,u64 chunk) {
    for(unsigned n=0;n<64 && cpu.instructions<target;++n) {
        if(cpu.stop!=Stop::Running && cpu.stop!=Stop::Budget)return false;
        cpu.run(std::min(chunk,target-cpu.instructions));
    }
    return cpu.instructions==target;
}
std::vector<u64> state(const Cpu& e,const IopCpu& i,const SifRegisters& b) {
    std::vector<u64> v={e.pc,e.next_pc,e.code,e.fault_pc,e.fault_address,e.instructions,u64(e.stop),e.delay_slot,
        e.cp0.status,e.cp0.cause,e.cp0.epc,e.exception_count,i.pc,i.next_pc,i.code,i.fault_pc,i.fault_address,
        i.instructions,u64(i.stop),i.delay_slot,i.cp0.status,i.cp0.cause,i.cp0.epc,i.exception_count,
        b.mscom(),b.smcom(),b.msflg(),b.smflg(),e.intc_status(),e.intc_mask(),i.intc_status(),i.intc_mask(),i.intc_control()};
    for(unsigned n=0;n<32;++n){v.push_back(e.GPR.r[n].UD[0]);v.push_back(e.GPR.r[n].UD[1]);v.push_back(e.fpr[n]);v.push_back(i.r[n]);}
    return v;
}
}
bool prepare_sif_smoke(Cpu& e,IopCpu& i,const std::shared_ptr<SifRegisters>& b) {
    if(!e.ready() || !i.ready() || !b)return false;
    e.reset(eb);i.reset(ib);b->reset();e.attach_sif(b);i.attach_sif(b);
    const u32 ew[]={imm(15,0,8,0x1000),imm(13,8,8,0xf200),imm(15,0,9,0x1234),imm(13,9,9,0x5678),
        imm(0x2b,8,9,0),imm(9,0,10,1),imm(0x2b,8,10,0x20),imm(0x23,8,11,0x30),imm(4,11,0,-2),0,
        imm(0x23,8,2,0x10),imm(0x2b,8,10,0x30),brk};
    const u32 iw[]={imm(15,0,8,0x1d00),imm(0x23,8,9,0x20),imm(4,9,0,-2),0,imm(0x23,8,10,0),
        imm(9,10,2,1),imm(0x2b,8,2,0x10),imm(9,0,11,1),imm(0x2b,8,11,0x20),imm(0x2b,8,11,0x30),brk};
    for(unsigned n=0;n<13;++n)e.write(eb+4*n,4,ew[n]);
    for(unsigned n=0;n<11;++n)i.write(ib+4*n,4,iw[n]);
    return true;
}
bool verify_sif_smoke(const Cpu& e,const IopCpu& i,const SifRegisters& b) {
    return e.sif().get()==&b && i.sif().get()==&b && e.stop==Stop::Break && i.stop==Stop::Break
        && e.instructions==13 && i.instructions==11 && e.fault_pc==eb+48 && i.fault_pc==ib+40
        && e.pc==eb+52 && e.next_pc==eb+56 && i.pc==ib+44 && i.next_pc==ib+48 && e.code==brk && i.code==brk
        && !e.delay_slot && !i.delay_slot && !i.fault_delay && !e.fault_address && !i.fault_address
        && e.GPR.r[2].UD[0]==0x12345679 && i.r[2]==0x12345679 && e.GPR.r[8].UD[0]==eport && i.r[8]==iport
        && e.GPR.r[9].UD[0]==0x12345678 && e.GPR.r[10].UD[0]==1 && e.GPR.r[11].UD[0]==1
        && i.r[9]==1 && i.r[10]==0x12345678 && i.r[11]==1 && !e.GPR.r[0].UD[0] && !i.r[0]
        && b.mscom()==0x12345678 && b.smcom()==0x12345679 && !b.msflg() && !b.smflg()
        && !e.exception_count && !i.exception_count && !e.exception.valid && !i.exception.valid
        && !e.intc_status() && !e.intc_mask() && !i.intc_status() && !i.intc_mask() && !i.intc_control();
}
bool run_sif_smoke(Cpu& e,IopCpu& i,u64 chunk) {
    const auto b=e.sif();if(!chunk || !b || i.sif()!=b || e.instructions || i.instructions)return false;
    return phase(e,7,chunk) && phase(i,11,chunk) && phase(e,13,chunk) && verify_sif_smoke(e,i,*b);
}
bool sif_smoke(Cpu& e,IopCpu& i,Emit emit,void* context) {
    Restore restore(e,i);const auto b=std::make_shared<SifRegisters>();
    const bool ok=prepare_sif_smoke(e,i,b) && run_sif_smoke(e,i);
    emit(context,"SIF phased mailbox exchange (no DMA or cycle scheduler)");
    report_cpu(e,emit,context);report_iop(i,emit,context);
    char line[160];std::snprintf(line,sizeof(line),"SIF MSCOM=%08x SMCOM=%08x MSFLG=%08x SMFLG=%08x",
        b->mscom(),b->smcom(),b->msflg(),b->smflg());emit(context,line);
    emit(context,ok ? "SIF SMOKE PASS" : "SIF SMOKE FAIL");return ok;
}
bool sif_self_tests(Cpu& e,Emit emit,void* context) {
    IopCpu i;Restore restore(e,i);
    if(!e.ready() || !i.ready()){emit(context,"SIF SELFTEST 0/64 FAIL: RAM allocation");return false;}
    e.reset();i.reset();auto b=std::make_shared<SifRegisters>();e.attach_sif(b);i.attach_sif(b);
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){
        ++total;passed+=ok;char line[180];std::snprintf(line,sizeof(line),"%s SIF %02u %s",ok ? "PASS" : "FAIL",total,name);emit(context,line);
    };
    b->write_ee(eport,4,1);b->write_iop(iport+16,4,2);b->write_ee(eport+32,4,3);b->write_iop(iport+48,4,4);b->reset();
    check("Explicit bus reset clears both command words and both flag words",bus_state(*b)==std::vector<u32>({0,0,0,0}));

    bool mapping=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned reg=0;reg<4;++reg) {
        u32 v=9;mapping &= b->read_ee((eport+16*reg)|alias,4,v) && !v && SifRegisters::ee_mapped((eport+16*reg)|alias,4);
    }
    check("EE exposes four exact word registers through physical/KSEG aliases",mapping);
    mapping=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned reg=0;reg<4;++reg) {
        u32 v=9;mapping &= b->read_iop((iport+16*reg)|alias,4,v) && !v;
    }
    for(u32 bad:{iport-4,iport+4,iport+0x50,0x3d000000u,0xdd000000u,eport}) {
        u32 v=9;mapping &= !b->read_iop(bad,4,v) && v==9 && !b->write_iop(bad,4,1);
    }
    for(u32 bad:{eport-4,eport+4,eport+0x50,0x3000f200u,0xd000f200u,iport}){u32 v=9;mapping &= !b->read_ee(bad,4,v) && v==9;}
    check("IOP aliases share words; holes and wrong-side/fake mappings reject",mapping);

    bool widths=true;const auto empty=bus_state(*b);
    for(unsigned width:{0u,1u,2u,3u,8u,16u})for(unsigned offset:{0u,16u,32u,48u}) {
        u32 v=0xabcdef; widths &= !b->read_ee(eport+offset,width,v) && !b->read_iop(iport+offset,width,v)
            && v==0xabcdef && !b->write_ee(eport+offset,width,1) && !b->write_iop(iport+offset,width,1) && bus_state(*b)==empty;
    }
    check("Unsupported widths preserve outputs and all shared register state",widths);

    bool commands=true;for(u32 value:{0u,1u,0x80000001u,0xffffffffu,0x12345678u}) {
        u32 out=0;commands &= e.write(eport,4,value) && i.read(iport,4,out) && out==value;
    }
    check("EE MSCOM assignment is immediately visible to IOP with all 32 bits",commands);
    commands=true;for(u32 value:{0u,0x80000001u,0xffffffffu}) {
        u64 out=0;commands &= i.write(iport+16,4,value) && e.read(eport+16,4,out) && out==value;
    }
    const u32 previous=b->mscom();commands &= i.write(iport,4,0) && b->mscom()==previous
        && !e.write(eport+16,4,0) && b->smcom()==0xffffffff;
    check("IOP SMCOM reaches EE; IOP MSCOM writes ignore and unsupported EE SMCOM writes reject",commands);

    bool flags=true;for(u32 bits=0;bits<65536;++bits) {
        b->reset();b->write_ee(eport+32,4,0xa5a55a5a);b->write_ee(eport+32,4,0x80000000);
        b->write_iop(iport+32,4,bits);flags &= b->msflg()==(0xa5a55a5au&~bits);
    }
    check("MSFLG uses EE set / IOP clear across all 65536 low commands",flags);
    flags=true;for(u32 bits=0;bits<65536;++bits) {
        b->reset();b->write_iop(iport+48,4,0xa5a55a5a);b->write_ee(eport+48,4,bits);
        flags &= b->smflg()==(0xa5a55a5au&~bits);
    }
    check("SMFLG uses IOP set / EE clear across all 65536 low commands",flags);
    b->reset();b->write_ee(eport,4,0x1234);b->write_iop(iport+16,4,0x5678);
    b->write_ee(eport+32,4,0xffffffff);b->write_iop(iport+48,4,0x80000001);
    b->write_iop(iport+32,4,0x80000001);b->write_ee(eport+48,4,0xffffffff);
    check("Mixed flag commands affect only their selected word, never command payloads",b->mscom()==0x1234 && b->smcom()==0x5678 && b->msflg()==0x7ffffffe && !b->smflg());

    std::weak_ptr<SifRegisters> weak=b;b.reset();bool owned=!weak.expired();e.attach_sif({});owned &= !weak.expired();i.attach_sif({});owned &= weak.expired();
    b=std::make_shared<SifRegisters>();e.attach_sif(b);i.attach_sif(b);
    check("Both CPU attachments own the shared bus and release it without dangling pointers",owned);
    b->write_ee(eport,4,7);b->write_iop(iport+16,4,9);e.reset();i.reset();
    bool resets=e.sif()==b && i.sif()==b && b->mscom()==7 && b->smcom()==9;
    b->reset();check("CPU resets retain the attachment and peer data; explicit bus reset is separate",resets && bus_state(*b)==empty);
    const auto other=std::make_shared<SifRegisters>();i.attach_sif(other);e.write(eport,4,77);u32 value=9;
    bool isolated=i.read(iport,4,value) && !value;i.attach_sif(b);isolated &= i.read(iport,4,value) && value==77;
    check("Separate bus instances isolate mailboxes until the CPUs share one attachment",isolated);

    e.attach_sif({});i.attach_sif({});u64 ev=0xabcdef;u32 iv=0xabcdef;
    check("Unattached CPUs reject SIF access without inventing RAM or output data",!e.read(eport,4,ev) && !e.write(eport,4,1)
        && !i.read(iport,4,iv) && !i.write(iport,4,1) && ev==0xabcdef && iv==0xabcdef);
    e.attach_sif(b);i.attach_sif(b);

    bool loads=true;b->write_iop(iport+16,4,0x80000001);
    for(unsigned op:{0x23u,0x27u})for(unsigned rt:{0u,1u,2u})for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        start(e,{imm(op,1,rt,0),brk});e.GPR.r[1].UD[0]=(eport+16)|alias;e.GPR.r[rt].UD[1]=rt ? 0x123456789abcdef0ULL : 0;
        loads &= e.run(4)==Stop::Break && e.GPR.r[rt].UD[0]==(rt ? op==0x23 ? 0xffffffff80000001ULL : 0x80000001ULL : 0)
            && e.GPR.r[rt].UD[1]==(rt ? 0x123456789abcdef0ULL : 0) && !e.exception_count;
    }
    check("EE LW/LWU retain signs, r0 validation, base aliases and high 64-bit GPR lanes",loads);
    bool stores=true;for(unsigned op:{0x2bu,0x39u})for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        start(e,{imm(op,1,2,0),brk});e.GPR.r[1].UD[0]=eport|alias;e.GPR.r[2].UD[0]=0xabcdef017fc12345ULL;e.fpr[2]=0x7fc12345;
        stores &= e.run(4)==Stop::Break && b->mscom()==0x7fc12345 && !e.exception_count;
    }
    check("EE SW/SWC1 publish low-word/raw FPR bits through all selected aliases",stores);
    bool iop_access=true;for(unsigned rt:{0u,1u,2u}) {
        start(i,{imm(0x23,1,rt,0),brk});i.r[1]=iport;b->write_ee(eport,4,0x80000001);
        iop_access &= i.run(4)==Stop::Break && i.r[rt]==(rt ? 0x80000001u : 0);
    }
    start(i,{imm(0x2b,1,1,0),brk});i.r[1]=iport+16;iop_access &= i.run(4)==Stop::Break && b->smcom()==iport+16;
    check("IOP LW/SW preserve word values and pre-write repeated base/source addressing",iop_access);

    bool unsupported=true;const auto unchanged=bus_state(*b);
    for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du,0x37u,0x3fu,0x1eu,0x1fu}) {
        start(e,{imm(op,1,2,0),brk});e.GPR.r[1].UD[0]=eport+32;e.GPR.r[2].UD[0]=0xdeadbeef;
        unsupported &= e.run(4)==Stop::AddressError && !e.exception_count && bus_state(*b)==unchanged;
    }
    for(unsigned op:{0x20u,0x21u,0x24u,0x25u,0x28u,0x29u,0x22u,0x2au}) {
        start(i,{imm(op,1,2,0),brk});i.r[1]=iport+32;i.run(4);
        unsupported &= (i.stop==Stop::AddressError || i.stop==Stop::Unsupported) && !i.exception_count && bus_state(*b)==unchanged;
    }
    check("Merge, subword and wide unsupported accesses reject before shared effects",unsupported);

    bool alignment=true;for(unsigned op:{0x23u,0x2bu}) {
        start(e,{imm(4,0,0,2),imm(op,1,0,1),brk,brk});e.GPR.r[1].UD[0]=eport;
        start(i,{imm(4,0,0,2),imm(op,1,0,1),brk,brk});i.r[1]=iport;
        const u32 cause=op==0x23 ? 0x80000010u : 0x80000014u;
        alignment &= e.run(4)==Stop::AddressError && e.cp0.cause==cause && e.cp0.epc==eb && e.cp0.bad_vaddr==eport+1
            && i.run(4)==Stop::AddressError && i.cp0.cause==cause && i.cp0.epc==ib && i.cp0.bad_vaddr==iport+1 && bus_state(*b)==unchanged;
    }
    check("Both CPUs retain real alignment exceptions, delay EPC/BD and r0 checks",alignment);
    start(e,{brk});start(i,{brk});e.pc=eport;e.next_pc=eport+4;i.pc=iport;i.next_pc=iport+4;
    check("SIF registers are data-only and cannot be instruction-fetched by either CPU",e.run(1)==Stop::AddressError
        && i.run(1)==Stop::AddressError && !e.instructions && !i.instructions && bus_state(*b)==unchanged);

    b->reset();start(e,{imm(4,0,0,1),imm(0x2b,1,2,0),brk});e.GPR.r[1].UD[0]=eport;e.GPR.r[2].UD[0]=42;
    bool slots=e.run(1)==Stop::Budget && !b->mscom() && e.run(1)==Stop::Budget && b->mscom()==42 && e.run(1)==Stop::Break;
    start(e,{imm(0x15,0,0,1),imm(0x2b,1,2,0),brk});e.GPR.r[1].UD[0]=eport;e.GPR.r[2].UD[0]=99;
    check("Budget-split delay stores publish once; untaken EE likely slots annul writes",slots && e.run(4)==Stop::Break && b->mscom()==42);

    check("Guest EE command / IOP response / EE acknowledgement completes in 13 and 11 instructions",prepare_sif_smoke(e,i,b) && run_sif_smoke(e,i));
    const auto expected=state(e,i,*b);prepare_sif_smoke(e,i,b);const auto zero=state(e,i,*b);
    bool budgets=!run_sif_smoke(e,i,0) && state(e,i,*b)==zero;
    for(u64 chunk=1;chunk<=16;++chunk){prepare_sif_smoke(e,i,b);budgets &= run_sif_smoke(e,i,chunk) && state(e,i,*b)==expected;}
    prepare_sif_smoke(e,i,b);for(unsigned n=0;n<7;++n)e.step();for(unsigned n=0;n<11;++n)i.step();for(unsigned n=0;n<6;++n)e.step();
    check("Zero work is inert; fixed phases match public step and chunks 1..16",budgets && state(e,i,*b)==expected);

    prepare_sif_smoke(e,i,b);for(unsigned n=0;n<128 && (e.stop!=Stop::Break || i.stop!=Stop::Break);++n){i.run(1);e.run(1);}
    check("Polling guest programs also exchange correctly when IOP starts first",e.stop==Stop::Break && i.stop==Stop::Break
        && e.GPR.r[2].UD[0]==0x12345679 && i.r[2]==0x12345679 && !b->msflg() && !b->smflg() && !e.exception_count && !i.exception_count);
    prepare_sif_smoke(e,i,b);run_sif_smoke(e,i);bool negative=verify_sif_smoke(e,i,*b);
    --e.instructions;negative &= !verify_sif_smoke(e,i,*b);++e.instructions;
    ++i.fault_pc;negative &= !verify_sif_smoke(e,i,*b);--i.fault_pc;
    b->write_ee(eport+32,4,1);negative &= !verify_sif_smoke(e,i,*b);b->write_iop(iport+32,4,1);
    b->write_iop(iport+16,4,0);negative &= !verify_sif_smoke(e,i,*b);b->write_iop(iport+16,4,0x12345679);
    i.attach_sif(other);negative &= !verify_sif_smoke(e,i,*b);i.attach_sif(b);
    e.GPR.r[2].UD[0]^=1;negative &= !verify_sif_smoke(e,i,*b);e.GPR.r[2].UD[0]^=1;
    check("Exchange verifier rejects wrong counts, PCs, flags, payloads, attachment and results",negative && verify_sif_smoke(e,i,*b));
    const auto control=sif_control_tests(e,i,emit,context,total);passed+=control.passed;total+=control.total;
    const auto runner=sif_runner_tests(e,i,emit,context,total);passed+=runner.passed;total+=runner.total;
    char summary[100];std::snprintf(summary,sizeof(summary),"SIF SELFTEST %u/%u %s",passed,total,passed==total ? "PASS" : "FAIL");emit(context,summary);
    return passed==total && total==64;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sif_diagnostics.hpp"
#include "vitasx2/runner.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include <cstdio>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 eb=0x00100000,ib=IopCpu::lab_entry,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
void simple(Cpu& e,IopCpu& i){e.reset(eb);i.reset(ib);e.write(eb,4,imm(9,0,2,1));e.write(eb+4,4,brk);i.write(ib,4,imm(9,0,2,2));i.write(ib+4,4,brk);}
std::vector<u64> state(const Cpu& e,const IopCpu& i,const SifRegisters& b) {
    std::vector<u64> v={e.pc,e.next_pc,e.code,e.fault_pc,e.fault_address,e.instructions,u64(e.stop),e.delay_slot,e.exception_count,
        e.cp0.status,e.cp0.cause,e.cp0.epc,i.pc,i.next_pc,i.code,i.fault_pc,i.fault_address,i.instructions,u64(i.stop),i.delay_slot,i.fault_delay,
        i.cp0.status,i.cp0.cause,i.cp0.epc,i.cp0.bad_vaddr,i.exception_count,i.exception.cause,i.exception.epc,i.exception.vector,
        i.exception.dispatched,i.intc_status(),i.intc_mask(),i.intc_control(),b.mscom(),b.smcom(),b.msflg(),b.smflg(),b.control(),b.iop_request_pending()};
    for(unsigned n=0;n<32;++n){v.push_back(e.GPR.r[n].UD[0]);v.push_back(e.GPR.r[n].UD[1]);v.push_back(i.r[n]);}
    return v;
}
RunnerResult finish(CooperativeRunner& runner,u64 chunk) {
    RunnerResult all;if(!chunk)return all;
    // Test/smoke ceiling remains bounded even when the guest never replies.
    u64 left=1024;
    while(left){const u64 budget=chunk<left ? chunk:left;const auto r=runner.run(budget);
        all.ee_steps+=r.ee_steps;all.iop_steps+=r.iop_steps;all.stop=r.stop;
        const u64 used=r.ee_steps+r.iop_steps;left-=used;
        if(r.stop!=RunnerStop::Budget || !used)break;
    }
    return all;
}
bool same(const RunnerResult& a,const RunnerResult& b){return a.stop==b.stop && a.ee_steps==b.ee_steps && a.iop_steps==b.iop_steps;}
}
bool prepare_sif_runner(Cpu& e,IopCpu& i,const std::shared_ptr<SifRegisters>& b,bool irq) {
    if(!(irq ? prepare_sif_irq_smoke(e,i,b):prepare_sif_smoke(e,i,b)))return false;
    if(irq) {
        // Unlike the fixed-phase fixture, the IOP remains runnable until its
        // handler has produced v0. Either starting core can signal first.
        i.write(ib+32,4,imm(4,2,0,-1));i.write(ib+36,4,0);
        i.write(ib+40,4,imm(9,0,16,0x55));i.write(ib+44,4,brk);
    }
    return true;
}
bool verify_sif_runner(const Cpu& e,const IopCpu& i,const SifRegisters& b,const RunnerResult& r,bool irq) {
    const u64 ee_min=irq ? 15:13,iop_min=irq ? 24:11;
    if(r.stop!=RunnerStop::Complete || r.ee_steps!=e.instructions || r.iop_steps!=i.instructions+(irq ? 1:0)
        || e.instructions<ee_min || (e.instructions-ee_min)%3 || i.instructions<iop_min || (!irq && (i.instructions-iop_min)%3)
        || e.sif().get()!=&b || i.sif().get()!=&b || e.stop!=Stop::Break || i.stop!=Stop::Break
        || e.code!=brk || i.code!=brk || e.fault_pc!=eb+(irq ? 56:48) || i.fault_pc!=ib+(irq ? 44:40)
        || e.pc!=e.fault_pc+4 || e.next_pc!=e.fault_pc+8 || i.pc!=i.fault_pc+4 || i.next_pc!=i.fault_pc+8
        || e.delay_slot || i.delay_slot || i.fault_delay || e.fault_address || i.fault_address
        || e.GPR.r[2].UD[0]!=0x12345679 || i.r[2]!=0x12345679 || e.GPR.r[0].UD[0] || i.r[0]
        || e.exception_count || e.exception.valid || e.intc_status() || e.intc_mask()
        || b.mscom()!=0x12345678 || b.smcom()!=0x12345679 || b.msflg() || b.smflg() || b.control() || b.iop_request_pending())return false;
    if(!irq)return !i.exception_count && !i.exception.valid && !i.intc_status() && !i.intc_mask() && !i.intc_control();
    return i.r[16]==0x55 && i.r[26]==ib+32 && i.cp0.status==0x401 && i.cp0.cause==(i.exception.cause&0x80000000u) && i.cp0.epc==ib+32 && !i.cp0.bad_vaddr
        && i.exception_count==1 && i.exception.valid && i.exception.dispatched && i.exception.vector==0x80000080
        && i.exception.epc==ib+32 && (i.exception.cause==0x400 || i.exception.cause==0x80000400)
        && i.r[4]==i.exception.cause && !i.intc_status() && i.intc_mask()==2 && i.intc_control()==1;
}
bool sif_runner_smoke(Cpu& e,IopCpu& i,Emit emit,void* context) {
    struct Restore {Cpu& e;IopCpu& i;std::shared_ptr<SifRegisters> a,b;~Restore(){e.attach_sif(a);i.attach_sif(b);}} restore{e,i,e.sif(),i.sif()};
    const auto b=std::make_shared<SifRegisters>();bool all=true;
    for(bool irq:{false,true}) {
        const bool ready=prepare_sif_runner(e,i,b,irq);CooperativeRunner runner(e,i);const auto r=ready ? finish(runner,64):RunnerResult{};
        emit(context,irq ? "SIF cooperative IRQ exchange (EE first; no cycle timing)":"SIF cooperative polling exchange (EE first; no cycle timing)");
        report_cpu(e,emit,context);report_iop(i,emit,context);
        char line[180];std::snprintf(line,sizeof(line),"RUNNER EE steps=%llu IOP steps=%llu complete=%u; SIF flags=%08x/%08x CTRL=%08x queued=%u",
            static_cast<unsigned long long>(r.ee_steps),static_cast<unsigned long long>(r.iop_steps),unsigned(r.stop==RunnerStop::Complete),b->msflg(),b->smflg(),b->control(),unsigned(b->iop_request_pending()));emit(context,line);
        const bool ok=ready && verify_sif_runner(e,i,*b,r,irq);all &= ok;
        emit(context,irq ? (ok ? "SIF RUNNER IRQ PASS":"SIF RUNNER IRQ FAIL"):(ok ? "SIF RUNNER POLL PASS":"SIF RUNNER POLL FAIL"));
    }
    emit(context,all ? "SIF RUNNER SMOKE PASS":"SIF RUNNER SMOKE FAIL");return all;
}
TestStats sif_runner_tests(Cpu& e,IopCpu& i,Emit emit,void* context,unsigned first_index) {
    const auto b=e.sif();TestStats result;auto check=[&](const char* name,bool ok){++result.total;result.passed+=ok;char s[190];
        std::snprintf(s,sizeof(s),"%s SIF %02u %s",ok ? "PASS":"FAIL",first_index+result.total,name);emit(context,s);};
    if(!b || i.sif()!=b){emit(context,"FAIL SIF runner: missing shared bus");return {0,16};}
    simple(e,i);b->reset();b->write_ee(SifRegisters::ee_base+0x40,4,SifRegisters::request_iop);CooperativeRunner zero(e,i);
    const auto before=state(e,i,*b);const auto zr=zero.run(0);
    check("Runner zero work preserves both CPUs, pending SIF signal and next turn",zr.stop==RunnerStop::Budget && !zr.ee_steps && !zr.iop_steps && state(e,i,*b)==before && zero.next_cpu()==RunnerCpu::Ee);

    simple(e,i);b->reset();CooperativeRunner alternation(e,i);const auto a=alternation.run(1);
    bool order=a.ee_steps==1 && !a.iop_steps && e.GPR.r[2].UD[0]==1 && !i.instructions && alternation.next_cpu()==RunnerCpu::Iop;
    const auto a2=alternation.run(1);
    check("One-attempt calls alternate cores and preserve the next turn across budgets",order && a2.iop_steps==1 && !a2.ee_steps && i.r[2]==2 && alternation.next_cpu()==RunnerCpu::Ee);

    simple(e,i);CooperativeRunner first_iop(e,i,RunnerCpu::Iop);const auto fi=first_iop.run(1);
    check("IOP-first configuration starts IOP without advancing EE",fi.iop_steps==1 && !fi.ee_steps && !e.instructions && i.r[2]==2 && first_iop.next_cpu()==RunnerCpu::Ee);

    simple(e,i);e.stop=i.stop=Stop::Break;CooperativeRunner complete(e,i);const auto completed_state=state(e,i,*b);const auto cr=complete.run(~u64(0));
    check("Both BREAK states complete immediately without executing or consuming work",cr.stop==RunnerStop::Complete && !cr.ee_steps && !cr.iop_steps && state(e,i,*b)==completed_state);

    simple(e,i);e.stop=Stop::Break;CooperativeRunner only_i(e,i);const auto oi=only_i.run(~u64(0));
    check("A completed EE is skipped while IOP runs to BREAK within a huge ceiling",oi.stop==RunnerStop::Complete && !oi.ee_steps && oi.iop_steps==2 && i.r[2]==2);

    simple(e,i);i.stop=Stop::Break;CooperativeRunner only_e(e,i,RunnerCpu::Iop);const auto oe=only_e.run(2);
    check("A completed IOP is skipped and completion is reported on the final allowed step",oe.stop==RunnerStop::Complete && oe.ee_steps==2 && !oe.iop_steps && e.GPR.r[2].UD[0]==1);

    bool faults=true;for(Stop stop:{Stop::Unsupported,Stop::AddressError,Stop::Exception})for(bool ee:{false,true}) {
        simple(e,i);if(ee)e.stop=stop;else i.stop=stop;CooperativeRunner r(e,i);const auto saved=state(e,i,*b);const auto out=r.run(8);
        faults &= out.stop==(ee ? RunnerStop::EeFault:RunnerStop::IopFault) && !out.ee_steps && !out.iop_steps && state(e,i,*b)==saved;
    }
    check("Preexisting diagnostic stops block both cores without hiding the faulting side",faults);

    bool cancelled=true;for(bool ee:{false,true}) {
        simple(e,i);e.stop=ee ? Stop::Cancelled:Stop::Unsupported;i.stop=ee ? Stop::AddressError:Stop::Cancelled;
        CooperativeRunner r(e,i);const auto saved=state(e,i,*b);const auto out=r.run(10);
        cancelled &= out.stop==RunnerStop::Cancelled && !out.ee_steps && !out.iop_steps && state(e,i,*b)==saved;
    }
    check("Either core cancellation stops both and takes precedence over a peer fault",cancelled);

    bool last=true;for(bool ee:{false,true}) {
        simple(e,i);if(ee)e.write(eb,4,0xffffffff);else i.write(ib,4,0xffffffff);
        CooperativeRunner r(e,i,ee ? RunnerCpu::Ee:RunnerCpu::Iop);const auto out=r.run(1);
        last &= out.stop==(ee ? RunnerStop::EeFault:RunnerStop::IopFault) && out.ee_steps==(ee ? 1u:0u) && out.iop_steps==(ee ? 0u:1u)
            && (ee ? !i.instructions:!e.instructions);
    }
    check("A fault on the last budgeted attempt is returned immediately without peer progress",last);

    simple(e,i);for(unsigned n=0;n<4;++n)e.write(eb+4*n,4,0);e.write(eb+16,4,brk);
    i.write(ib,4,imm(4,0,0,1));i.write(ib+4,4,0xffffffff);CooperativeRunner slot(e,i);const auto sr=slot.run(16);
    check("Joint execution preserves delay-slot fault diagnostics and stops the peer promptly",sr.stop==RunnerStop::IopFault && sr.ee_steps==2 && sr.iop_steps==2 && i.fault_delay && i.fault_pc==ib+4 && e.instructions==2);

    for(bool irq:{false,true}) {
        bool chunks=true;for(RunnerCpu first:{RunnerCpu::Ee,RunnerCpu::Iop}) {
            prepare_sif_runner(e,i,b,irq);CooperativeRunner full(e,i,first);const auto expected_result=finish(full,1024);const auto expected=state(e,i,*b);
            chunks &= verify_sif_runner(e,i,*b,expected_result,irq);
            for(u64 budget=1;budget<=32;++budget) {
                prepare_sif_runner(e,i,b,irq);CooperativeRunner partial(e,i,first);const auto actual=finish(partial,budget);
                chunks &= same(actual,expected_result) && state(e,i,*b)==expected && verify_sif_runner(e,i,*b,actual,irq);
            }
        }
        check(irq ? "Joint IRQ exchange completes from either starting core with identical chunk results":"Joint polling exchange completes from either starting core with identical chunk results",chunks);
    }

    bool steps=true;for(bool irq:{false,true})for(RunnerCpu first:{RunnerCpu::Ee,RunnerCpu::Iop}) {
        prepare_sif_runner(e,i,b,irq);CooperativeRunner runner(e,i,first);const auto expected_result=finish(runner,64);const auto expected=state(e,i,*b);
        prepare_sif_runner(e,i,b,irq);RunnerCpu next=first;RunnerResult actual;
        for(unsigned n=0;n<1024 && (e.stop!=Stop::Break || i.stop!=Stop::Break);++n) {
            const bool ee=e.stop!=Stop::Break && (next==RunnerCpu::Ee || i.stop==Stop::Break);
            if(ee){if(e.stop==Stop::Budget)e.stop=Stop::Running;e.step();++actual.ee_steps;next=RunnerCpu::Iop;}
            else {if(i.stop==Stop::Budget)i.stop=Stop::Running;i.step();++actual.iop_steps;next=RunnerCpu::Ee;}
        }
        actual.stop=RunnerStop::Complete;steps &= same(actual,expected_result) && state(e,i,*b)==expected;
    }
    check("Both exchanges match public step interleaving, including IRQ-entry attempts",steps);

    simple(e,i);e.write(eb,4,imm(4,0,0,-1));e.write(eb+4,4,0);i.write(ib,4,imm(4,0,0,-1));i.write(ib+4,4,0);
    CooperativeRunner loops(e,i);const auto l1=loops.run(127),l2=loops.run(1);
    check("Nonterminating guests remain bounded and resume fairly without a false completion",l1.stop==RunnerStop::Budget && l1.ee_steps==64 && l1.iop_steps==63
        && l2.stop==RunnerStop::Budget && !l2.ee_steps && l2.iop_steps==1 && e.instructions==64 && i.instructions==64);

    simple(e,i);b->reset();e.write(eb,4,imm(0x2b,1,2,0));e.GPR.r[1].UD[0]=SifRegisters::ee_base+0x40;e.GPR.r[2].UD[0]=SifRegisters::request_iop;i.stop=Stop::Break;
    CooperativeRunner paused(e,i);const auto p1=paused.run(8);bool pending=p1.stop==RunnerStop::Complete && b->iop_request_pending() && !i.intc_status();
    i.reset(ib);i.write(ib,4,brk);const auto p2=paused.run(1);
    check("Runner never wakes a BREAK core; a queued SBUS signal is admitted after explicit reset",pending && p2.stop==RunnerStop::Complete && p2.iop_steps==1 && i.intc_status()==2 && !b->iop_request_pending());

    prepare_sif_runner(e,i,b,true);CooperativeRunner good(e,i);auto out=finish(good,64);bool negative=verify_sif_runner(e,i,*b,out,true);
    ++out.iop_steps;negative &= !verify_sif_runner(e,i,*b,out,true);--out.iop_steps;
    e.GPR.r[2].UD[0]^=1;negative &= !verify_sif_runner(e,i,*b,out,true);e.GPR.r[2].UD[0]^=1;
    b->write_ee(SifRegisters::ee_base+0x20,4,1);negative &= !verify_sif_runner(e,i,*b,out,true);b->write_iop(SifRegisters::iop_base+0x20,4,1);
    i.exception.epc^=4;negative &= !verify_sif_runner(e,i,*b,out,true);i.exception.epc^=4;
    i.attach_sif({});negative &= !verify_sif_runner(e,i,*b,out,true);i.attach_sif(b);
    check("Joint exchange verifier rejects wrong work counts, results, flags, event and attachment",negative && verify_sif_runner(e,i,*b,out,true));
    return result;
}
} // namespace vitasx2

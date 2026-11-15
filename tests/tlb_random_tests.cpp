// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include "vitasx2/ee_timers.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 pc=0x80100000,va=0x00400000,pa=0x00200000;
u32 cp(bool wr,unsigned rt,unsigned rd){return 0x40000000u|(wr?4u<<21:0)|(rt<<16)|(rd<<11);}
void stage(EeTlb& t,u32 index,u32 hi=va,u32 lo0=0x8017,u32 lo1=0xc017,u32 mask=0){t.write(0,index);t.write(10,hi);t.write(2,lo0);t.write(3,lo1);t.write(5,mask);}
std::shared_ptr<EeTlb> fresh(Cpu& c){c.reset(pc);auto t=std::make_shared<EeTlb>();c.attach_tlb(t);c.set_native_mmu(true);return t;}
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u64 word(const Cpu& c,u32 at){u64 x=0;c.read(at,4,x);return x;}
std::vector<u64> state(const EeTlb& t){const auto& r=t.registers();std::vector<u64> out{r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired,t.reads(),t.writes(),t.indexed_reads(),t.indexed_writes(),t.probes(),t.random_native(),t.wired_generation(),t.random_writes()};for(const auto& e:t.entries())for(u64 v:{u64(e.mask),u64(e.hi),u64(e.lo0),u64(e.lo1),u64(e.written)})out.push_back(v);return out;}
void refill(Cpu& c){program(c,0x80000000,{0x340a8017,cp(true,10,2),0x340ac017,cp(true,10,3),cp(true,0,5),0x42000006,0x42000018});}
void setup_refill(Cpu& c,bool fetch=false,bool delay=false){fresh(c);stage(*c.tlb(),63);c.exception_mode=ExceptionMode::Vector;refill(c);c.GPR.r[8].UD[0]=va;c.write(pa,4,0x12345678);
    if(fetch){program(c,pa,{0x24021234,13});c.pc=va;c.next_pc=va+4;}
    else program(c,pc,delay?std::vector<u32>{0x10000001,0x8d090000,13}:std::vector<u32>{0x8d090000,13});
}
}
int main(){
    unsigned total=0,passed=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s TLB RANDOM %02u %s\n",ok?"PASS":"FAIL",total,name);};
    EeTlb bank;u32 value=0;check("Fresh bank initializes native Random=47 and Wired=0",bank.random_native()==47&&bank.registers().wired==0&&!bank.random_writes()&&!bank.wired_generation()&&bank.read_native(1,value)&&value==47);
    bool ok=true;
    for(unsigned wired=0;wired<48;++wired){bank=EeTlb{};ok &= bank.write_native(6,wired);for(unsigned n=0;n<3*(48-wired)+2;++n){const unsigned expected=47-n%(48-wired);ok &= bank.random_native()==expected&&bank.read_native(1,value)&&value==expected;bank.tick_native();}}
    check("All 48 Wired bounds follow three complete countdown/wrap periods",ok);
    bank=EeTlb{};bank.tick_native();const auto before_readonly=state(bank);ok=!bank.write_native(1,12)&&!bank.read(1,value)&&!bank.write(1,12)&&state(bank)==before_readonly;
    for(unsigned wired=48;wired<64;++wired){const auto before=state(bank);ok &= !bank.write_native(6,wired)&&state(bank)==before;}
    check("Read-only Random and undefined Wired values reject atomically in bank API",ok);
    ok=bank.write_native(6,0xffffffdf)&&bank.registers().wired==31&&bank.random_native()==47&&bank.wired_generation()==1;
    bank.tick_native();ok &= bank.random_native()==46&&bank.write_native(6,31)&&bank.random_native()==47&&bank.wired_generation()==2;
    check("Wired masks to six bits and every accepted write resets Random",ok);
    bank=EeTlb{};stage(bank,0xffffffff);const auto registers=bank.registers();const auto writes=bank.writes();ok=bank.write_random_native();
    check("TLBWR selects Random, preserves Index/staging and has its own write counter",ok&&bank.entries()[47].written&&!bank.entries()[46].written&&bank.registers().index==registers.index&&bank.registers().hi==registers.hi&&bank.registers().lo0==registers.lo0&&bank.registers().lo1==registers.lo1&&bank.registers().mask==registers.mask&&bank.writes()==writes&&bank.random_writes()==1&&!bank.indexed_writes());
    ok=true;for(unsigned mode=0;mode<8;++mode)for(bool spr:{false,true}){bank=EeTlb{};stage(bank,63,va,(spr?0x80000000u:0)|6|(mode<<3),6|(mode<<3));ok &= bank.write_random_native();const unsigned expected=spr?3:(mode==2||mode==3||mode==7?mode:2);const auto& e=bank.entries()[47];ok &= ((e.lo0>>3)&7)==expected&&((e.lo1>>3)&7)==expected&&e.written;}
    check("Random and indexed writes share PFN/SPR/cache descriptor normalization",ok);
    ok=true;for(unsigned wired=0;wired<48;++wired){bank=EeTlb{};for(unsigned i=0;i<wired;++i){stage(bank,i,0x10000000+i*0x2000);bank.write_indexed();}const auto protected_entries=bank.entries();bank.write_native(6,wired);
        for(unsigned n=0;n<3*(48-wired);++n){stage(bank,63,0x20000000+n*0x2000);ok &= bank.write_random_native();bank.tick_native();}
        for(unsigned i=0;i<wired;++i){const auto& a=protected_entries[i];const auto& b=bank.entries()[i];ok &= a.mask==b.mask&&a.hi==b.hi&&a.lo0==b.lo0&&a.lo1==b.lo1&&a.written==b.written;}
        for(unsigned i=wired;i<48;++i)ok &= bank.entries()[i].written;
    }
    check("Repeated TLBWR covers each eligible slot and never changes any wired entry",ok);
    bank=EeTlb{};bank.write_native(6,47);stage(bank,0);ok=bank.write_indexed();
    check("TLBWI can explicitly replace a wired slot",ok&&bank.entries()[0].written&&bank.indexed_writes()==1&&!bank.random_writes());
    bank=EeTlb{};bank.write(6,48);const auto invalid=state(bank);value=123;
    check("Raw invalid Wired state rejects native reads/TLBWR without guessed replacement",!bank.read_native(1,value)&&!bank.write_random_native()&&value==123&&state(bank)==invalid);
    Cpu c;auto t=fresh(c);c.GPR.r[2].UD[1]=0x123456789abcdef0ULL;program(c,pc,{cp(false,2,1),cp(false,3,1),13});c.run(3);
    check("MFC0 samples Random before its cycle and preserves the upper GPR half",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==47&&c.GPR.r[3].UD[0]==46&&c.GPR.r[2].UD[1]==0x123456789abcdef0ULL&&t->random_native()==44&&t->reads()==2);
    t=fresh(c);c.GPR.r[4].UD[0]=46;program(c,pc,{cp(true,4,6),cp(false,2,1),cp(false,3,1),13});c.run(4);
    check("Guest Wired reset wins over its own instruction cycle",c.stop==Stop::Break&&t->registers().wired==46&&c.GPR.r[2].UD[0]==47&&c.GPR.r[3].UD[0]==46&&t->random_native()==46&&t->wired_generation()==1);
    t=fresh(c);c.GPR.r[4].UD[0]=47;program(c,pc,{cp(true,4,6),cp(false,2,1),0,cp(false,3,1),13});c.run(5);
    check("Wired=47 keeps the single eligible Random slot stable",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==47&&c.GPR.r[3].UD[0]==47&&t->random_native()==47);
    t=fresh(c);c.GPR.r[4].UD[0]=12;program(c,pc,{cp(true,4,1)});c.run(1);
    check("Guest Random write is Unsupported but its counted instruction still ticks",c.stop==Stop::Unsupported&&c.instructions==1&&!c.exception_count&&t->random_native()==46&&!t->writes());
    ok=true;for(unsigned bad=48;bad<64;++bad){t=fresh(c);c.GPR.r[4].UD[0]=bad;program(c,pc,{cp(true,4,6)});c.run(1);ok &= c.stop==Stop::Unsupported&&!t->registers().wired&&!t->wired_generation()&&!t->writes()&&t->random_native()==46;}
    check("Guest invalid Wired write preserves control state except normal instruction time",ok);
    t=fresh(c);stage(*t,63);c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x2468ace0;program(c,pc,{cp(false,2,1),0x42000006,0xad090000,0x8d0a0000,13});c.run(8);
    check("Guest TLBWR ignores invalid Index and translates actual CPU data accesses",c.stop==Stop::Break&&!c.exception_count&&c.GPR.r[2].UD[0]==47&&c.GPR.r[10].UD[0]==0x2468ace0&&word(c,pa)==0x2468ace0&&t->entries()[46].written&&!t->entries()[47].written&&t->registers().index==63&&t->random_writes()==1&&!t->indexed_writes()&&t->random_native()==42);
    t=fresh(c);stage(*t,63,0x70000000,0x83ffffdf,0x03ffffdf);t->write_native(6,47);c.GPR.r[8].UD[0]=0x70000000;c.GPR.r[9].UD[0]=0x13579bdf;program(c,pc,{0x42000006,0xad093ffc,0x8d0a3ffc,13});c.run(4);
    check("Guest random insertion maps the complete SPR window without a physical PFN alias",c.stop==Stop::Break&&!c.exception_count&&c.GPR.r[10].UD[0]==0x13579bdf&&word(c,Cpu::scratch_base+0x3ffc)==0x13579bdf&&!word(c,0x3ffc)&&t->random_writes()==1&&t->random_native()==47);
    t=fresh(c);stage(*t,63);program(c,pc,{0x10000001,0x42000006,13});c.run(3);ok=c.stop==Stop::Break&&t->entries()[46].written&&t->random_writes()==1&&t->random_native()==44;
    t=fresh(c);stage(*t,63);program(c,pc,{0x54000001,0x42000006,13});c.run(3);
    check("Delay-slot TLBWR runs once while an annulled slot consumes no replacement or cycle",ok&&c.stop==Stop::Break&&c.instructions==2&&!t->random_writes()&&t->random_native()==45);
    setup_refill(c);t=c.tlb();c.run(32);
    check("Real guest refill handler uses TLBWR and ERET to retry an unmapped load",c.stop==Stop::Break&&c.instructions==10&&c.exception_count==1&&c.GPR.r[9].UD[0]==0x12345678&&c.cp0.epc==pc&&c.cp0.cause==8&&!(c.cp0.status&Cpu::status_exl)&&t->entries()[41].written&&t->random_native()==37&&t->random_writes()==1&&t->registers().index==63);
    setup_refill(c,true);t=c.tlb();c.run(32);
    check("Instruction-fetch refill does not tick before the first fetched handler instruction",c.stop==Stop::Break&&c.instructions==9&&c.exception_count==1&&c.GPR.r[2].UD[0]==0x1234&&c.cp0.epc==va&&t->entries()[42].written&&t->random_native()==38&&t->random_writes()==1);
    setup_refill(c,false,true);t=c.tlb();c.run(32);
    check("Delay-slot refill preserves EPC/BD and replays branch/load after random insertion",c.stop==Stop::Break&&c.instructions==12&&c.exception_count==1&&c.cp0.epc==pc&&c.cp0.cause==0x80000008&&c.GPR.r[9].UD[0]==0x12345678&&t->entries()[40].written&&t->random_native()==35);
    ok=true;for(u32 address:{va,pc+1}){t=fresh(c);c.pc=address;c.next_pc=address+4;c.run(1);ok &= !c.instructions&&t->random_native()==47;}
    t=fresh(c);u32 instruction=123;const auto before_observe=state(*t);ok &= !c.instruction_word(va,instruction)&&state(*t)==before_observe;c.run(0);ok &= !c.instructions&&t->random_native()==47;
    check("Unfetched faults, instruction observation and zero budgets do not tick",ok);
    t=fresh(c);c.cp0.status=0x10401;c.exception_mode=ExceptionMode::Vector;c.request_intc(2);c.write(Cpu::intc_mask_address,4,4);program(c,0x80000200,{0,13});c.step();
    ok=c.exception_count==1&&!c.instructions&&c.pc==0x80000200&&t->random_native()==47;c.step();
    check("IRQ-only boundary leaves Random unchanged; the next fetched instruction ticks",ok&&c.instructions==1&&t->random_native()==46);
    t=fresh(c);program(c,pc,{0x42000046});c.run(1);
    check("Noncanonical TLBWR is Unsupported without a random descriptor write",c.stop==Stop::Unsupported&&c.instructions==1&&!t->random_writes()&&t->random_native()==46);
    t=fresh(c);stage(*t,0,0x100000,0x4017,0x4417);t->write_indexed();program(c,0x100000,{0x42000006});c.pc=0x100000;c.next_pc=c.pc+4;c.cp0.status=0x10;c.run(1);
    check("COP0 unusable precedes random replacement in user mode",c.stop==Stop::Exception&&c.cp0.cause==44&&c.exception_count==1&&!t->random_writes()&&t->random_native()==46);
    t=fresh(c);t->tick_native();c.set_native_mmu(false);t->write(6,0xffffffff);const auto before_flat=state(*t);program(c,pc,{0x42000006});c.run(1);
    check("Flat profile retains raw Wired, Unsupported TLBWR and no native clock effects",c.stop==Stop::Unsupported&&state(*t)==before_flat);
    std::vector<u64> reference;ok=true;
    for(bool timed:{false,true})for(unsigned budget:{1u,2u,7u,64u}){
        setup_refill(c);if(timed)c.attach_timers(std::make_shared<EeTimers>());
        for(unsigned n=0;n<64&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);
        std::vector<u64> result{u64(c.stop),c.instructions,c.exception_count,c.pc,c.next_pc,c.cp0.epc,c.cp0.cause,c.GPR.r[9].UD[0]};const auto bank_state=state(*c.tlb());result.insert(result.end(),bank_state.begin(),bank_state.end());
        if(reference.empty())reference=result;else ok &= result==reference;
        ok &= c.stop==Stop::Break&&c.tlb()->random_native()==37&&(!timed||c.timers()->cycles()==10);
    }
    setup_refill(c);for(unsigned n=0;n<32&&c.stop==Stop::Running;++n)c.step();
    check("Random replacement is invariant across budgets, step/run and optional timers",ok&&c.stop==Stop::Break&&c.instructions==10&&c.tlb()->random_native()==37&&c.tlb()->entries()[41].written);
    t=c.tlb();const auto external=state(*t);c.reset(pc);EeTlb empty;EeTlb copy=*t;copy.tick_native();
    check("Reset detaches without changing external bank; new/copy clock states are independent",!c.native_mmu()&&!c.tlb()&&state(*t)==external&&empty.random_native()==47&&!empty.random_writes()&&copy.random_native()!=t->random_native());
    std::printf("TLB RANDOM %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

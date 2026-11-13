// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_timers.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 base=0x100000,brk=13;
struct Kind {const char* name;u32 rt;bool negative,likely;};
constexpr Kind kinds[]={{"BLTZAL",16,true,false},{"BGEZAL",17,false,false},{"BLTZALL",18,true,true},{"BGEZALL",19,false,true}};
u32 link(const Kind& k,u32 rs,int offset){return 0x04000000u|(rs<<21)|(k.rt<<16)|u16(offset);}
void program(Cpu& c,const std::vector<u32>& words,u32 address=base){c.reset(address);for(u32 w:words){c.write(address,4,w);address+=4;}}
std::vector<u64> registers(const Cpu& c){
    std::vector<u64> r;for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto g:{c.HI,c.LO}){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(u32 f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0_config()})r.push_back(v);
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=registers(c);for(u64 v:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),c.instructions,c.exception_count,u64(c.stop),u64(c.fault_pc),u64(c.fault_address),c.timers()?c.timers()->cycles():0})r.push_back(v);return r;
}
}
int main(){
    Cpu c;if(!c.ready())return 2;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s BRANCH LINK %02u %s\n",ok?"PASS":"FAIL",total,name);};
    struct Value {u64 bits;bool negative;};
    constexpr Value values[]={{0,false},{1,false},{0x7fffffffu,false},{0x80000000u,false},{0xffffffffu,false},{0x100000000ULL,false},{0x7fffffffffffffffULL,false},{0x8000000000000000ULL,true},{0xffffffff80000000ULL,true},{~u64(0),true}};
    for(const auto& k:kinds){
        bool ok=true;
        for(auto v:values)for(int offset:{-32768,-2,0,1,3,32767}){
            program(c,{link(k,7,offset),0x03e04025});
            for(unsigned n=1;n<32;++n){c.GPR.r[n].UD[0]=0x1357000000000000ULL+n;c.GPR.r[n].UD[1]=0x9876000000000000ULL+n;}
            c.GPR.r[7].UD[0]=v.bits;c.GPR.r[7].UD[1]=~v.bits;auto expected=registers(c);expected[62]=base+8;
            const bool taken=v.negative==k.negative,annul=!taken&&k.likely;
            ok &= c.step()&&c.pc==base+(annul?8:4)&&c.next_pc==(taken?u32(s64(base+4)+s64(offset)*4):base+(annul?12:8))&&c.delay_slot==!annul&&c.instructions==1&&registers(c)==expected&&!c.exception_count;
            if(!annul){ok &= c.step()&&c.GPR.r[8].UD[0]==base+8&&c.GPR.r[31].UD[1]==0x987600000000001fULL&&!c.delay_slot;}
        }
        check(k.name,ok);
    }
    for(const auto& k:kinds){
        bool ok=true;
        for(bool taken:{false,true}){
            program(c,{link(k,1,2),0x24080007,0x2408000b,brk});c.GPR.r[1].SD[0]=(taken==k.negative)?-1:1;c.run(10);
            ok &= c.stop==Stop::Break&&c.GPR.r[31].UD[0]==base+8&&c.GPR.r[8].UD[0]==(taken?7:11)&&c.instructions==(taken||k.likely?3u:4u);
        }
        check("Taken/untaken instruction counts and fallthrough",ok);
    }
    program(c,{0x04110002,0x24080007,brk,0x03e00008,0x25080001});c.run(20);
    check("BAL/JR executes both delay slots and returns to PC+8",c.stop==Stop::Break&&c.GPR.r[8].UD[0]==8&&c.GPR.r[31].UD[0]==base+8&&c.instructions==5);
    bool ok=true;
    for(const auto& k:kinds){program(c,{link(k,0,2),0x24080007,0x2409000b,brk});c.run(10);ok &= c.stop==Stop::Break&&c.GPR.r[0].UD[0]==0&&c.GPR.r[0].UD[1]==0&&c.GPR.r[31].UD[0]==base+8&&c.GPR.r[8].UD[0]==(k.negative&&k.likely?0u:7u)&&c.GPR.r[9].UD[0]==(k.negative?11u:0u);}
    check("Zero source supplies BAL and defined untaken link variants",ok);
    for(const auto& k:kinds){
        ok=true;for(bool taken:{false,true}){
            program(c,{link(k,1,2),12,brk,brk});c.GPR.r[1].SD[0]=(taken==k.negative)?-1:1;c.run(10);
            const bool annul=!taken&&k.likely;
            ok &= c.GPR.r[31].UD[0]==base+8&&c.instructions==2;
            ok &= annul?(c.stop==Stop::Break&&!c.exception_count&&!c.cp0.cause):(c.stop==Stop::Exception&&c.cp0.cause==0x80000020u&&c.cp0.epc==base&&c.exception_count==1);
        }
        check("Delay-slot syscall preserves link/EPC/BD; annulled syscall has no effects",ok);
    }
    for(const auto& k:kinds){
        program(c,{link(k,1,2),0x8c820001,brk,brk});c.GPR.r[1].SD[0]=k.negative?-1:1;c.GPR.r[4].UD[0]=0x2000;c.run(10);
        check("Faulting slot preserves link and exact address/branch provenance",c.stop==Stop::AddressError&&c.cp0.epc==base&&c.cp0.cause==0x80000010u&&c.cp0.bad_vaddr==0x2001&&c.GPR.r[31].UD[0]==base+8&&c.instructions==2);
    }
    for(const auto& k:kinds){
        ok=true;for(u32 slot:{0x8c820001u,0x48000000u,0x10000001u}){
            program(c,{link(k,1,2),slot,brk});c.GPR.r[1].SD[0]=k.negative?1:-1;c.GPR.r[4].UD[0]=0x10000000;c.run(10);
            if(k.likely)ok &= c.stop==Stop::Break&&c.instructions==2&&!c.exception_count&&c.GPR.r[31].UD[0]==base+8;
            else ok &= c.stop!=Stop::Break;
        }
        check("Untaken likely annuls address faults, unsupported ops and nested branches",ok);
    }
    for(const auto& k:kinds){
        program(c,{0x10000003,link(k,1,1),brk,brk,brk});c.GPR.r[31].UD[0]=0x89abcdef;c.run(5);
        check("Nested link branch stops before count or RA/PC mutation",c.stop==Stop::Unsupported&&c.fault_pc==base+4&&c.instructions==1&&c.pc==base+4&&c.next_pc==base+16&&c.delay_slot&&c.GPR.r[31].UD[0]==0x89abcdef&&!c.exception_count);
    }
    ok=true;for(const auto& k:kinds){
        program(c,{link(k,31,2),brk});c.GPR.r[31].UD[0]=0x8123456789abcdefULL;auto before=registers(c);c.run(5);
        ok &= c.stop==Stop::Unsupported&&c.fault_pc==base&&c.instructions==0&&c.pc==base&&c.next_pc==base+4&&!c.delay_slot&&!c.exception_count&&registers(c)==before;
    }
    check("Undefined source r31 is rejected without architectural effects",ok);
    ok=true;for(u32 address:{base,0x80100000u,0xa0100000u})for(const auto& k:kinds){
        program(c,{link(k,1,1),0x03e04025,brk},address);c.GPR.r[1].SD[0]=k.negative?-1:1;c.GPR.r[31].UD[1]=0xfedcba9876543210ULL;c.run(10);
        ok &= c.stop==Stop::Break&&c.GPR.r[31].UD[0]==address+8&&c.GPR.r[8].UD[0]==address+8&&c.GPR.r[31].UD[1]==0xfedcba9876543210ULL;
    }
    check("RAM/KSEG links zero-extend the 32-bit virtual PC and preserve upper lane",ok);
    ok=true;for(u32 address:{base,0x80100000u,0xa0100000u}){
        program(c,{0x0c000000u|(((address+12)>>2)&0x3ffffffu),0x03e04025,brk,0x03e00008,0},address);c.GPR.r[31].UD[1]=0xaabbccdd;c.run(10);
        ok &= c.stop==Stop::Break&&c.GPR.r[31].UD[0]==address+8&&c.GPR.r[8].UD[0]==address+8&&c.GPR.r[31].UD[1]==0xaabbccdd;
    }
    check("JAL uses the same 32-bit link convention on KSEG aliases",ok);
    ok=true;for(u32 address:{base,0x80100000u,0xa0100000u}){
        program(c,{0x03e0f809,0x03e04025,brk,0x03e00008,0},address);c.GPR.r[31].UD[0]=address+12;c.GPR.r[31].UD[1]=0xaabbccdd;c.run(10);
        ok &= c.stop==Stop::Break&&c.GPR.r[31].UD[0]==address+8&&c.GPR.r[8].UD[0]==address+8&&c.GPR.r[31].UD[1]==0xaabbccdd;
    }
    check("JALR captures an overlapping target before writing its alias link",ok);
    program(c,{0x00200009,0,brk,brk});c.GPR.r[1].UD[0]=base+12;c.GPR.r[31].UD[0]=0x1234;c.run(10);
    check("JALR with rd zero has no link-register effect",c.stop==Stop::Break&&c.GPR.r[31].UD[0]==0x1234&&!c.GPR.r[0].UD[0]&&!c.GPR.r[0].UD[1]);
    for(const auto& k:kinds){
        program(c,{link(k,1,2),0x24080007,brk,brk});c.GPR.r[1].SD[0]=k.negative?-1:1;c.run(1);
        c.write(Cpu::intc_mask_address,4,1u<<9);c.request_intc(9);c.cp0.status=0x10401;c.stop=Stop::Running;c.run(1);
        check("Interrupt before delay slot keeps BD/EPC/link and instruction count",c.stop==Stop::Exception&&c.cp0.epc==base&&c.cp0.cause==0x80000400u&&c.GPR.r[31].UD[0]==base+8&&c.instructions==1&&!c.GPR.r[8].UD[0]);
    }
    auto run=[&](u64 budget,bool step,bool clock){
        program(c,{0x04110002,0x24080007,brk,0x04100001,0x25080001,0x04120001,0x25080063,0x03e00008,0});
        // Save the outer return before nested links; return target is explicit
        // to avoid an intentional self-loop caused by overwriting RA.
        c.write(base+28,4,0x01200008);c.GPR.r[9].UD[0]=base+8;
        if(clock)c.attach_timers(std::make_shared<EeTimers>());
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);
        return state(c);
    };
    for(bool clock:{false,true}){
        auto expected=run(100,false,clock);ok=c.stop==Stop::Break&&c.GPR.r[8].UD[0]==8&&c.instructions==8&&(!clock||c.timers()->cycles()==8);
        for(u64 budget:{1u,2u,3u,7u})ok &= run(budget,false,clock)==expected;
        check("Nested links and likely annul agree across run/step with optional timer",ok&&run(1,true,clock)==expected);
    }
    std::printf("BRANCH LINK %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_tlb.hpp"
#include "vitasx2/mmu_lab.hpp"
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/ee_timers.hpp"
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/gif.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 pc=0x80100000,va=0x40000000,pa=0x200000;
void put(EeTlb& t,unsigned i,u32 hi,u32 lo0,u32 lo1,u32 mask=0){t.write(0,i);t.write(5,mask);t.write(10,hi);t.write(2,lo0);t.write(3,lo1);t.write_indexed();}
std::shared_ptr<EeTlb> fresh(Cpu& c){c.reset(pc);auto bank=std::make_shared<EeTlb>();c.attach_tlb(bank);c.set_native_mmu(true);return bank;}
void program(Cpu& c,u32 address,std::initializer_list<u32> words){for(u32 w:words){c.write(address,4,w);address+=4;}}
u32 word(const Cpu& c,u32 address){u64 x=0;c.read(address,4,x);return u32(x);}
u32 mem(unsigned op,unsigned offset=0){return (op<<26)|(8u<<21)|(9u<<16)|offset;}
std::vector<u64> state(const Cpu& c){std::vector<u64> v{c.pc,c.next_pc,c.instructions,c.exception_count,u64(c.stop),c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0_context(),c.tlb()->indexed_writes()};for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}for(u32 address:{pa,0x300000u}){u64 x=0;c.read(address,4,x);v.push_back(x);}return v;}
}
int main(int argc,char** argv){
    unsigned total=0,passed=0;auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s EE MMU %02u %s\n",ok?"PASS":"FAIL",total,label);};
    Cpu c;check("Native profile requires an explicit bank",!c.native_mmu()&&!c.set_native_mmu(true));
    auto bank=fresh(c);put(*bank,0,va,0x8017,0xc017);c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x89abcdef;
    program(c,pc,{mem(0x2b),mem(0x27),13});c.run(4);
    check("Guest SW/LWU reach translated RAM rather than the flat virtual bus",c.stop==Stop::Break&&word(c,pa)==0x89abcdef&&c.GPR.r[9].UD[0]==0x89abcdef&&!c.exception_count);
    bool ok=true;
    for(unsigned op:{0x20u,0x24u,0x21u,0x25u,0x23u,0x27u,0x37u,0x28u,0x29u,0x2bu,0x3fu,0x31u,0x39u,0x1eu,0x1fu,0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du}){
        std::vector<u64> reference;
        for(bool translated:{false,true}){
            bank=fresh(c);put(*bank,0,va,0x8017,0xc017);c.set_native_mmu(translated);
            c.GPR.r[8].UD[0]=translated?va:pa;c.GPR.r[9].UD[0]=0x8877665544332211ULL;c.GPR.r[9].UD[1]=0xffeeddccbbaa9988ULL;c.fpr[9]=0xdeadbeef;
            for(unsigned n=0;n<32;++n)c.write(pa+n,1,u8(n*37+0x83));
            program(c,pc,{mem(op,8),13});c.run(3);
            std::vector<u64> out{u64(c.stop),c.instructions,c.exception_count,c.GPR.r[9].UD[0],c.GPR.r[9].UD[1],c.fpr[9]};
            for(unsigned n=0;n<32;n+=8){u64 x=0;c.read(pa+n,8,x);out.push_back(x);}
            if(!translated)reference=out;else ok &= out==reference&&c.stop==Stop::Break;
        }
    }
    check("Scalar/COP1/quadword/merge instructions retain physical byte-lane semantics",ok);
    bank=fresh(c);put(*bank,0,va,0x8017,0xc017);c.GPR.r[8].UD[0]=va+0x1000;program(c,pc,{mem(0x27),13});c.write(0x300000,4,0x13579bdf);c.run(2);
    check("Odd virtual page selects its independent physical PFN",c.stop==Stop::Break&&c.GPR.r[9].UD[0]==0x13579bdf);
    bank=fresh(c);put(*bank,0,va,0x8017,0xc017);program(c,pa,{0x24021234,13});c.pc=va;c.next_pc=va+4;u32 observed=0;
    ok=c.instruction_word(va,observed)&&observed==0x24021234;c.run(2);
    check("Instruction observer and live fetch use the same translated code page",ok&&c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1234&&c.pc==va+8);
    bank=fresh(c);program(c,pc,{mem(0x23),13});c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0xfeedface;c.run(1);
    check("Load miss records original VA/EntryHi/Context without a destination write",c.stop==Stop::Exception&&c.instructions==1&&c.cp0.cause==8&&c.cp0.bad_vaddr==va&&c.cp0.epc==pc&&c.GPR.r[9].UD[0]==0xfeedface&&c.tlb()->registers().hi==va&&c.cp0_context()==0x200000&&c.exception.vector==0x80000000);
    bank=fresh(c);program(c,pc,{mem(0x2b),13});c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x11223344;c.run(1);
    check("Store miss produces TLBS and no physical side effect",c.stop==Stop::Exception&&c.cp0.cause==12&&word(c,pa)==0&&c.exception.vector==0x80000000);
    bank=fresh(c);put(*bank,0,va,0x8011,0xc017);program(c,pc,{mem(0x23),13});c.GPR.r[8].UD[0]=va;c.run(1);
    check("Invalid page uses common vector rather than refill vector",c.stop==Stop::Exception&&c.cp0.cause==8&&c.exception.vector==0x80000180);
    bank=fresh(c);put(*bank,0,va,0x8013,0xc017);program(c,pc,{mem(0x2b),13});c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0x12345678;c.write(pa,4,0xdeadbeef);c.run(1);
    check("Modified exception preserves protected physical data",c.stop==Stop::Exception&&c.cp0.cause==4&&c.exception.vector==0x80000180&&word(c,pa)==0xdeadbeef);
    bank=fresh(c);c.pc=va;c.next_pc=va+4;c.run(1);
    check("Unfetched instruction miss has zero retired instructions",c.stop==Stop::Exception&&!c.instructions&&!c.code&&c.cp0.cause==8&&c.cp0.epc==va&&c.cp0.bad_vaddr==va);
    ok=true;for(bool store:{false,true}){bank=fresh(c);program(c,pc,{mem(store?0x2b:0x23,1)});c.GPR.r[8].UD[0]=va;c.run(1);ok &= c.stop==Stop::AddressError&&c.cp0.cause==(store?20u:16u)&&c.cp0.bad_vaddr==va+1&&c.tlb()->registers().hi==0;}
    check("Scalar alignment errors precede TLB lookup and preserve TLB staging",ok);
    bank=fresh(c);program(c,pc,{0x10000001,mem(0x23),13});c.GPR.r[8].UD[0]=va;c.run(2);
    check("Delay-slot miss preserves branch EPC and BD",c.stop==Stop::Exception&&c.cp0.epc==pc&&c.cp0.cause==0x80000008&&c.instructions==2&&c.cp0.bad_vaddr==va);
    bank=fresh(c);program(c,pc,{0x54000001,mem(0x23),13});c.GPR.r[8].UD[0]=va;c.run(3);
    check("Annulled likely-branch memory slot cannot fault",c.stop==Stop::Break&&!c.exception_count&&c.instructions==2);
    ok=true;for(bool bev:{false,true})for(bool nested:{false,true}){
        bank=fresh(c);c.cp0.status=(bev?Cpu::status_bev:0)|(nested?Cpu::status_exl:0);c.cp0.epc=0x13572468;c.cp0.cause=0x80000000;
        program(c,pc,{mem(0x23)});c.GPR.r[8].UD[0]=va;c.run(1);
        ok &= c.exception.vector==(bev?(nested?0xbfc00380u:0xbfc00200u):(nested?0x80000180u:0x80000000u))&&c.cp0.epc==(nested?0x13572468u:pc)&&c.cp0.cause==(nested?0x80000008u:8u);
    }
    check("BEV and nested EXL select vectors while preserving nested EPC/BD",ok);
    ok=true;for(unsigned mode:{1u,2u})for(u32 target:{0x80000000u,0xa0000000u,0xc0000000u,0xe0000000u}){
        bank=fresh(c);put(*bank,0,0x100000,0x4017,0x4417);c.pc=0x100000;c.next_pc=c.pc+4;c.cp0.status=mode<<3;program(c,0x100000,{mem(0x23)});c.GPR.r[8].UD[0]=target;c.run(1);
        const bool supervisor=mode==1&&target==0xc0000000;
        ok &= c.stop==(supervisor?Stop::Exception:Stop::AddressError)&&c.cp0.cause==(supervisor?8u:16u)&&c.cp0.bad_vaddr==target;
    }
    check("User/supervisor segment privileges precede translation",ok);
    ok=true;for(u32 alias:{0x80000000u,0xa0000000u}){bank=fresh(c);program(c,pc,{mem(0x27),13});c.GPR.r[8].UD[0]=alias|pa;c.write(pa,4,0x12345678);c.run(2);ok &= c.stop==Stop::Break&&c.GPR.r[9].UD[0]==0x12345678&&!c.exception_count;}
    check("Kernel kseg0/kseg1 bypass the TLB without SDK virtual aliases",ok);
    bank=fresh(c);program(c,pc,{mem(0x27),13});c.cp0.status=Cpu::status_erl;c.GPR.r[8].UD[0]=pa;c.write(pa,4,0xaabbccdd);c.run(2);
    check("ERL maps kuseg directly for valid physical accesses",c.stop==Stop::Break&&c.GPR.r[9].UD[0]==0xaabbccdd);
    ok=true;for(u32 physical:{0x20000000u,0x30000000u,0x70000000u,0xbfff0000u}){bank=fresh(c);put(*bank,0,va,((physical>>12)<<6)|0x17,0xc017);program(c,pc,{mem(0x27)});c.GPR.r[8].UD[0]=va;c.cp0.bad_vaddr=0xdeadbeef;c.run(1);ok &= c.stop==Stop::Exception&&c.cp0.cause==28&&c.cp0.bad_vaddr==0xdeadbeef;}
    check("Physical PFNs cannot turn into flat SDK/scratch/HLE aliases",ok);
    bank=fresh(c);put(*bank,0,va,0x8017,0xc017);c.pc=va;c.next_pc=va+4;c.attach_tlb({});c.run(1);
    check("Detached ownership stops Unsupported without inventing a refill",c.stop==Stop::Unsupported&&!c.exception_count&&!c.instructions);
    bank=fresh(c);put(*bank,0,va,0x8017,0xc017);put(*bank,1,va,0x8017,0xc017);program(c,pc,{mem(0x23)});c.GPR.r[8].UD[0]=va;c.run(1);
    check("Ambiguous mapping stops Unsupported before data or exception state changes",c.stop==Stop::Unsupported&&!c.exception_count&&!word(c,pa));
    bank=fresh(c);program(c,pc,{0x40892000,0x400a2000,13});c.GPR.r[9].UD[0]=0xaaffffff;c.GPR.r[10].UD[1]=0xfeedface;c.run(3);
    check("Native Context transfers mask writable PTEBase and preserve upper GPR",c.stop==Stop::Break&&c.cp0_context()==0xaa800000&&c.GPR.r[10].UD[0]==0xffffffffaa800000ULL&&c.GPR.r[10].UD[1]==0xfeedface);
    bank=fresh(c);put(*bank,0,0x100000,0x4017,0x4417);program(c,0x100000,{0x40026000});c.pc=0x100000;c.next_pc=c.pc+4;c.cp0.status=0x10;c.run(1);
    check("User COP0 without CU0 raises unusable with CE zero",c.stop==Stop::Exception&&c.cp0.cause==44&&!c.GPR.r[2].UD[0]);
    bank=fresh(c);program(c,pc,{mem(0x2b),13});c.GPR.r[8].UD[0]=0xa0000000|Cpu::intc_mask_address;c.GPR.r[9].UD[0]=8;c.run(2);
    check("Direct physical MMIO keeps INTC XOR command semantics",c.stop==Stop::Break&&c.intc_mask()==8);
    bank=fresh(c);put(*bank,0,va,((Cpu::intc_mask_address>>12)<<6)|0x17,0xc017);program(c,pc,{mem(0x2b,0x10),13});c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=8;c.run(2);
    check("Translated physical MMIO is dispatched only after successful permission lookup",c.stop==Stop::Break&&c.intc_mask()==8);
    bank=fresh(c);put(*bank,0,va,((Cpu::intc_stat_address>>12)<<6)|0x17,0xc017);c.pc=va;c.next_pc=va+4;c.cp0.bad_vaddr=0x12345678;c.attach_timers(std::make_shared<EeTimers>());c.run(1);
    check("MMIO cannot become an instruction source or consume a fetch clock cycle",c.stop==Stop::Exception&&c.cp0.cause==24&&!c.instructions&&!c.code&&c.cp0.bad_vaddr==0x12345678&&!c.timers()->cycles());
    bank=fresh(c);u32 unchanged=0xdeadbeef;const auto observer_before=state(c);ok=!c.instruction_word(va,unchanged);
    check("Failed instruction observation never raises a live exception",ok&&unchanged==0xdeadbeef&&state(c)==observer_before);
    bank=fresh(c);put(*bank,0,va,0x8016,0xc016);bank->write(10,0x99);const auto writes=bank->writes();program(c,pc,{mem(0x23)});c.GPR.r[8].UD[0]=va;c.run(1);
    check("Implicit EntryHi fault update retains ASID without counting a guest MTC0",c.stop==Stop::Exception&&bank->registers().hi==(va|0x99)&&bank->writes()==writes);
    bank=fresh(c);program(c,0x80000000,{0x341a8017,0x409a1000,0x341ac017,0x409a1800,0x40800000,0x40802800,0x42000002,0x42000018});program(c,pa,{0x24021234,13});c.pc=va;c.next_pc=va+4;c.exception_mode=ExceptionMode::Vector;c.run(20);
    check("Guest refill handler installs a page and retries an unfetched instruction through ERET",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1234&&c.exception_count==1&&c.instructions==10&&bank->indexed_writes()==1&&!(c.cp0.status&Cpu::status_exl));
    bank=fresh(c);std::vector<u8> rom(Cpu::rom_size);rom[0]=0x34;rom[1]=0x12;rom[2]=2;rom[3]=0x24;rom[4]=13;ok=c.load_rom(rom.data(),rom.size());put(*bank,0,va,((Cpu::rom_base>>12)<<6)|0x17,0xc017);c.pc=va;c.next_pc=va+4;c.run(2);
    check("Translated fetch can read an installed physical ROM",ok&&c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1234);
    bank=fresh(c);put(*bank,0,va,((Cpu::rom_base>>12)<<6)|0x17,0xc017);program(c,pc,{mem(0x2b)});c.GPR.r[8].UD[0]=va;c.GPR.r[9].UD[0]=0xaabbccdd;c.run(1);
    check("TLB write permission cannot make a physical ROM writable",c.stop==Stop::Exception&&c.cp0.cause==28&&word(c,Cpu::rom_base)==0x24021234);
    bank=fresh(c);c.attach_bootstrap(std::make_shared<BootstrapKernel>());c.set_native_mmu(false);ok=!c.set_native_mmu(true);
    check("An attached HLE kernel cannot silently switch into native address routing",ok&&!c.native_mmu());
    bank=fresh(c);auto gs=std::make_shared<GifGs>();auto dma=std::make_shared<GifDma>();c.attach_gif(gs);c.attach_gif_dma(dma);
    c.write(pa,8,0x1000000000008001ULL);c.write(pa+8,8,0xe);c.write(pa+16,8,0x3f80000089abcdefULL);c.write(pa+24,8,1);
    dma->write(GifDma::ctrl_address,4,1,c);c.GPR.r[8].UD[0]=0xb000a000;c.GPR.r[9].UD[0]=pa;c.GPR.r[10].UD[0]=2;c.GPR.r[11].UD[0]=0x101;
    program(c,pc,{0xad090010,0xad0a0020,0xad0b0000,13});c.run(4);
    check("DMA reads physical RAM without requiring a guest TLB mapping for its source",c.stop==Stop::Break&&dma->transfers()==1&&gs->registers()[1]==0x3f80000089abcdefULL);
    c.attach_gif({});c.attach_gif_dma({});
    bank=fresh(c);put(*bank,0,va,0x8017,0xc017);const auto held=bank;c.reset();check("Reset restores flat mode, clears Context and detaches only the CPU owner",!c.native_mmu()&&!c.cp0_context()&&!c.tlb()&&held->indexed_writes()==1);
    std::vector<u64> reference;ok=true;
    for(bool timed:{false,true})for(unsigned budget:{1u,2u,7u,32u,4096u}){
        ok &= prepare_mmu_lab(c);if(timed)c.attach_timers(std::make_shared<EeTimers>());u64 attempts=0;
        while(attempts<4096&&(c.stop==Stop::Running||c.stop==Stop::Budget)){c.run(budget);attempts+=budget;}
        const bool verified=verify_mmu_lab(c);ok &= verified&&(!timed||c.timers()->cycles()==c.instructions);
        if(!verified)std::printf("LAB DEBUG count=%llu pc=%08x stop=%s exceptions=%llu cause=%08x ctx=%08x s0=%llx s1=%llx s2=%llx xor=%llx\n",(unsigned long long)c.instructions,c.pc,stop_name(c.stop),(unsigned long long)c.exception_count,c.cp0.cause,c.cp0_context(),(unsigned long long)c.GPR.r[16].UD[0],(unsigned long long)c.GPR.r[17].UD[0],(unsigned long long)c.GPR.r[18].UD[0],(unsigned long long)c.GPR.r[6].UD[0]);
        const auto now=state(c);if(reference.empty())reference=now;else ok &= now==reference;
    }
    check("Shared Vita lab installs/remaps TLB, calls translated code and handles four real faults identically across budgets",ok);
    char report[600];
    std::snprintf(report,sizeof(report),"{\"success\":%s,\"profile\":\"native_ee_mmu_lab\",\"instructions\":%llu,\"exceptions\":%llu,\"tlb_writes\":%llu,\"even\":\"%08x\",\"odd\":\"%08x\",\"xor\":\"%08x\",\"context\":\"%08x\",\"last_bad_vaddr\":\"%08x\",\"hle\":false}\n",passed==total?"true":"false",(unsigned long long)c.instructions,(unsigned long long)c.exception_count,(unsigned long long)c.tlb()->indexed_writes(),word(c,pa),word(c,0x300000),c.GPR.r[6].UL[0],c.cp0_context(),c.cp0.bad_vaddr);
    std::printf("MMU_LAB_RESULT %s",report);
    if(argc==2){FILE* file=std::fopen(argv[1],"wb");if(!file)return 1;
        const bool wrote=std::fputs(report,file)>=0;const bool closed=std::fclose(file)==0;if(!wrote||!closed)return 1;
    }
    std::printf("EE MMU %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

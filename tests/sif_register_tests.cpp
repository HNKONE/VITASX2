// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/runner.hpp"
#include "vitasx2/qualification.hpp"
#include <cstdio>
#include <cstring>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x100,marker=0x300000,port=SifRegisters::ee_base;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
void program(IopCpu& c,const std::vector<u32>& words){u32 at=IopCpu::lab_entry;for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> bus(const SifRegisters& b){return {b.mscom(),b.smcom(),b.msflg(),b.smflg(),b.control(),b.iop_request_pending()};}
std::vector<u64> state(const Cpu& c){
    auto r=bus(*c.sif());const auto k=c.bootstrap();for(auto v:k->sif_system())r.push_back(v);
    for(u64 v:{k->sif_reads(),k->sif_writes(),u64(k->sif_last_register()),k->handled_calls(),c.instructions,c.exception_count,u64(c.pc),u64(c.next_pc),u64(c.delay_slot),u64(c.stop),c.timers()?c.timers()->cycles():0})r.push_back(v);
    for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}for(unsigned n=0;n<8;++n)r.push_back(word(c,marker+n*4));return r;
}
int sdk_peer(const char* file,const char* output){
    Cpu c;GraphicsElfSession session(c);std::string error;
    if(!session.load_file(file,ExceptionMode::Stop,error,true))return 2;
    if(c.run(50000)!=Stop::Budget||!c.sif()||c.sif()->smflg()||session.kernel()->sif_system()!=std::array<u32,3>{})return 1;
    IopCpu i;if(!i.ready())return 2;i.attach_sif(c.sif());
    // An original seven-instruction IOP fixture posts its receive buffer and
    // CMDINIT through decoded stores. No host write to the shared mailbox.
    program(i,{0x3c081d00,0x3c090001,0x35298000,0xad090010,0x3c090002,0xad090030,13});
    const bool peer=i.run(100)==Stop::Break&&i.instructions==7&&!i.exception_count&&c.sif()->smcom()==0x18000&&c.sif()->smflg()==0x20000;
    const auto checkpoint=qualify_elf(c,104);
    const std::string cache_report=std::string(output)+".cache.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),checkpoint,cache_report.c_str(),error))return 2;
    const bool cache=c.stop==Stop::Budget&&c.instructions==50104&&c.pc==0x107a1c&&c.code==0xbd180000&&!c.exception_count
        &&checkpoint.count&&checkpoint.trace[checkpoint.count-1].pc==0x107a18&&checkpoint.trace[checkpoint.count-1].opcode==0xbd180000&&checkpoint.trace[checkpoint.count-1].counted;
    const auto before=qualify_elf(c,17);
    const std::string before_report=std::string(output)+".submit.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),before,before_report.c_str(),error))return 2;
    const auto submitted=qualify_elf(c,1);
    const std::string submitted_report=std::string(output)+".enqueue.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),submitted,submitted_report.c_str(),error))return 2;
    const bool queued=c.stop==Stop::Budget&&c.instructions==50122&&c.pc==0x108e68&&c.GPR.r[2].UD[0]==1&&c.sif1_dma()->queued()==1;
    std::array<u32,8> expected{};const auto transfer=c.sif1_dma()->transfer(0,0);
    if(!queued||!transfer||transfer->bytes!=32||transfer->destination!=0x18000)return 1;
    for(unsigned n=0;n<8;++n)expected[n]=word(c,transfer->source+n*4);
    const auto alias_checkpoint=qualify_elf(c,33);
    const std::string alias_report=std::string(output)+".alias.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),alias_checkpoint,alias_report.c_str(),error))return 2;
    const bool alias=c.stop==Stop::Budget&&c.instructions==50155&&c.pc==0x105fd4&&c.code==0x8c430010&&!c.exception_count;
    const auto q=qualify_elf(c,9967);
    if(!write_qualification(c,*session.gs(),*session.dma(),q,output,error))return 2;
    std::printf("SDK_SIF_PEER {\"iop_instructions\":%llu,\"iop_exceptions\":%llu,\"ee_instructions\":%llu,\"ee_pc\":\"%08x\",\"ee_opcode\":\"%08x\",\"ee_stop\":\"%s\"}\n",(unsigned long long)i.instructions,(unsigned long long)i.exception_count,(unsigned long long)c.instructions,c.fault_pc,c.code,qualification_stop(c));
    const u32 rpc_table=word(c,0x11f344),rpc_count=word(c,0x11f348),sregs=word(c,0x124f5c);
    bool clean=rpc_count==32;for(unsigned n=0;n<32;++n)clean &= !(word(c,rpc_table+n*64+16)&1)&&word(c,rpc_table+n*64+24)==0;
    std::printf("SDK_RPC_WAIT {\"table\":\"%08x\",\"count\":%u,\"sregs\":\"%08x\",\"sreg0\":%u,\"rpcinit\":%u,\"flags_clean\":%s,\"queued\":%u}\n",rpc_table,rpc_count,sregs,word(c,sregs),session.kernel()->sif_system()[2],clean?"true":"false",c.sif1_dma()->queued());
    const auto rpc_transfer=c.sif1_dma()->transfer(1,0);std::array<u32,4> rpc_expected{};
    if(!rpc_transfer||rpc_transfer->bytes!=16||rpc_transfer->destination!=0x18000)return 1;
    for(unsigned n=0;n<4;++n)rpc_expected[n]=word(c,rpc_transfer->source+n*4);
    // Explicit bounded consumer seam, not an IOP DMA10 implementation. Observe
    // pending first, then deliver genuine queued bytes and execute IOP loads.
    i.attach_sif1_dma(c.sif1_dma());Sif1Dma::Receipt receipt{};
    bool delivered=c.sif1_dma()->receive(c,i,receipt)&&receipt.id==1&&receipt.payload_bytes==32&&receipt.interrupt_requests==1;
    u32 at=i.pc;std::vector<u32> reader={0x3c080001,0x35088000};
    for(unsigned n=0;n<8;++n)reader.push_back(0x8d000000u|((16+n)<<16)|(n*4));
    reader.push_back(0);reader.push_back(13);
    for(u32 op:reader){i.write(at,4,op);at+=4;}i.stop=Stop::Running;
    delivered &= i.run(100)==Stop::Break&&i.instructions==19&&!i.exception_count;
    for(unsigned n=0;n<8;++n)delivered &= i.r[16+n]==expected[n];
    std::printf("SDK_SIF1_RECEIPT {\"id\":%u,\"payload_bytes\":%u,\"interrupt_requests\":%u,\"iop_instructions\":%llu,\"iop_exceptions\":%llu,\"words\":[",receipt.id,receipt.payload_bytes,receipt.interrupt_requests,(unsigned long long)i.instructions,(unsigned long long)i.exception_count);
    for(unsigned n=0;n<8;++n)std::printf("%s\"%08x\"",n?",":"",i.r[16+n]);
    std::puts("]}");
    const std::string delivered_report=std::string(output)+".delivered.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),q,delivered_report.c_str(),error))return 2;
    delivered &= c.sif1_dma()->receive(c,i,receipt)&&receipt.id==2&&receipt.payload_bytes==16&&receipt.interrupt_requests==1;
    at=i.pc;reader={0x3c080001,0x35088000};
    for(unsigned n=0;n<4;++n)reader.push_back(0x8d000000u|((16+n)<<16)|(n*4));
    reader.push_back(0);reader.push_back(13);
    for(u32 op:reader){i.write(at,4,op);at+=4;}i.stop=Stop::Running;
    delivered &= i.run(100)==Stop::Break&&i.instructions==27&&!i.exception_count;
    for(unsigned n=0;n<4;++n)delivered &= i.r[16+n]==rpc_expected[n];
    std::printf("SDK_SIF1_RPC_RECEIPT {\"id\":%u,\"payload_bytes\":%u,\"interrupt_requests\":%u,\"iop_instructions\":%llu,\"iop_exceptions\":%llu,\"words\":[",receipt.id,receipt.payload_bytes,receipt.interrupt_requests,(unsigned long long)i.instructions,(unsigned long long)i.exception_count);
    for(unsigned n=0;n<4;++n)std::printf("%s\"%08x\"",n?",":"",i.r[16+n]);
    std::puts("]}");
    const std::string rpc_report=std::string(output)+".rpc-delivered.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),q,rpc_report.c_str(),error))return 2;
    // Merely receiving EE's requests cannot stand in for an IOP RPC reply.
    const auto still_waiting=qualify_elf(c,1000);
    const std::string waiting_report=std::string(output)+".waiting.json";
    if(!write_qualification(c,*session.gs(),*session.dma(),still_waiting,waiting_report.c_str(),error))return 2;
    return peer&&cache&&queued&&alias&&clean&&delivered&&c.stop==Stop::Budget&&c.fault_pc==0x107e48&&c.instructions==61122&&!c.fault_address&&!c.exception_count&&word(c,sregs)==0&&session.kernel()->sif_system()[2]==0&&session.kernel()->sif_writes()==2?0:1;
}
}
int main(int argc,char** argv){
    if(argc==4&&!std::strcmp(argv[1],"--sdk-peer"))return sdk_peer(argv[2],argv[3]);
    if(argc!=2)return 2;
    Cpu c;if(!c.ready())return 2;GraphicsElfSession session(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SIF REGS %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 reg=0,u32 value=0){program(c,entry,{12});c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=reg;c.GPR.r[5].UD[0]=value;c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true){
        if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        if(!root)return true;
        u32 args=0;for(const auto& r:session.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;
        return args&&service(60,0x200000,0xffffffffu);
    };
    fresh();auto k=session.kernel();auto b=c.sif();
    check("New root owns zeroed physical and separate software banks",b&&k->sif_attached(c)&&bus(*b)==std::vector<u64>({0,0,0,0,0,0})&&k->sif_system()==std::array<u32,3>{}&&!k->sif_reads()&&!k->sif_writes());
    bool ok=true;for(u32 reg:{1u,2u,3u,4u,0x80000000u,0x80000001u,0x80000002u})ok &= service(122,reg)&&c.GPR.r[2].UD[0]==0;
    check("Unset registers do not synthesize IOP readiness or buffer addresses",ok&&k->sif_reads()==7);
    ok=true;for(u32 reg:{0x80000000u,0x80000001u,0x80000002u})for(u32 value:{0u,1u,0x80000000u,0xffffffffu,0x12345678u}){
        c.GPR.r[2].UD[1]=0xfedcba9876543210ULL;ok &= service(121,reg,value)&&c.GPR.r[2].UD[0]==0&&service(122,reg)&&c.GPR.r[2].UD[0]==u64(s64(s32(value)))&&c.GPR.r[2].UD[1]==0xfedcba9876543210ULL;
    }
    check("All three system registers round trip32 bits with selected signed int ABI",ok&&bus(*b)==std::vector<u64>({0,0,0,0,0,0})&&k->sif_system()==std::array<u32,3>{0x12345678,0x12345678,0x12345678});
    fresh();b=c.sif();k=session.kernel();ok=service(121,1,0x89abcdef)&&b->mscom()==0x89abcdef;
    ok &= c.write(port,4,0x12345678)&&service(122,1)&&c.GPR.r[2].UD[0]==0x12345678;
    check("Hardware syscall and EE MMIO views share MSCOM",ok);
    IopCpu i;i.attach_sif(b);program(i,{0x3c081d00,0x8d020000,0,13});ok=i.run(20)==Stop::Break&&i.r[2]==0x12345678;
    check("Decoded IOP load observes the value written by EE",ok&&!i.exception_count);
    i.reset();i.attach_sif(b);program(i,{0x3c081d00,0x3c0989ab,0x3529cdef,0xad090010,13});ok=i.run(20)==Stop::Break&&service(122,2)&&c.GPR.r[2].UD[0]==0xffffffff89abcdefULL;
    check("Decoded IOP store reaches sign-extended EE SIF_REG_SUBADDR",ok&&b->smcom()==0x89abcdef);
    ok=service(121,3,0x10000)&&service(121,3,0x20000)&&b->msflg()==0x30000&&service(122,3)&&c.GPR.r[2].UD[0]==0x30000;
    check("EE MSFLAG sets bits by OR through the same hardware bank",ok);
    i.reset();i.attach_sif(b);program(i,{0x3c081d00,0x3c090001,0xad090020,0x3c090003,0xad090030,13});ok=i.run(20)==Stop::Break&&b->msflg()==0x20000&&b->smflg()==0x30000;
    ok &= service(121,4,0x10000)&&b->smflg()==0x20000&&service(122,4)&&c.GPR.r[2].UD[0]==0x20000;
    check("IOP acknowledgements and EE SMFLAG W1C preserve unrelated bits",ok);
    service(121,0x80000000u,0x1111);check("System cached SUBADDR stays independent from live SMCOM",service(122,0x80000000u)&&c.GPR.r[2].UD[0]==0x1111&&b->smcom()==0x89abcdef);
    auto reject=[&](u32 call,u32 reg,u32 value){
        c.GPR.r[3].UD[0]=call;c.GPR.r[4].UD[0]=reg;c.GPR.r[5].UD[0]=value;c.code=12;const auto before=state(c);
        if(k->call(c,entry,false)||state(c)!=before)return false;
        return !service(call,reg,value)&&c.stop==Stop::Exception&&c.cp0.cause==0x20;
    };
    ok=true;for(u32 reg:{0u,5u,0x1000f200u,0x80000003u,0xffffffffu})for(u32 call:{121u,122u}){fresh();k=session.kernel();ok &= reject(call,reg,0xdeadbeef);}
    check("Unknown IDs cannot alias control/MMIO or expand the system bank",ok);
    fresh();k=session.kernel();b=c.sif();b->write_iop(SifRegisters::iop_base+16,4,0x55);
    check("EE cannot replace IOP-owned SMCOM through a successful fake setter",reject(121,2,0xdeadbeef)&&b->smcom()==0x55&&!k->sif_writes());
    fresh(false);check("Missing root retains native syscall failure",!service(122,4)&&c.cp0.cause==0x20&&!session.kernel()->sif_reads());
    fresh();k=session.kernel();b=c.sif();c.attach_sif(std::make_shared<SifRegisters>());ok=!service(122,4)&&c.cp0.cause==0x20&&!k->sif_reads()&&!k->sif_attached(c);c.attach_sif(b);
    check("A replaced bridge cannot be used as the active process bank",ok);
    fresh();ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){fresh();c.cp0.status=status;ok &= !service(122,4)&&!session.kernel()->sif_reads();}
    check("EXL/ERL keep existing native exception guards",ok);
    fresh();program(c,entry,{0x10000001,12,13});c.GPR.r[3].UD[0]=121;c.GPR.r[4].UD[0]=1;c.GPR.r[5].UD[0]=0x55;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(3);
    check("Delay-slot service preserves EPC/BD and shared bus",c.stop==Stop::Exception&&c.cp0.cause==0x80000020u&&c.cp0.epc==entry&&!c.sif()->mscom()&&!session.kernel()->sif_writes());
    fresh();program(c,handler,{0x24021234,0x03e00008,0});service(116,122,handler);service(122,0xffffffff);c.run(4);
    check("Registered guest overrides retain precedence over register validation",c.GPR.r[2].UD[0]==0x1234&&!session.kernel()->sif_reads()&&session.kernel()->returns()==1);
    fresh();program(c,handler,{0x3c048000,0x24050055,0x24030079,12,0x2403007a,12,0x3c080030,0xad020000,0x00001025,0x03e00008,0});c.GPR.r[6].UD[0]=0xffffffffu;c.GPR.r[7].UD[0]=0;service(18,5,handler);service(22,5);c.write(GifDma::ctrl_address,4,1);c.gif_dma()->dmac()->complete_sif0();program(c,entry+4,{13});c.pc=entry+4;c.next_pc=entry+8;c.cp0.status=0x10801;c.stop=Stop::Running;
    for(unsigned n=0;n<100&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(100);
    check("Real DMAC callback may access the shared software register bank",c.stop==Stop::Break&&word(c,marker)==0x55&&session.kernel()->sif_system()[0]==0x55&&session.kernel()->sif_writes()==1&&session.kernel()->sif_reads()==1&&session.kernel()->dmac_returns()==1);
    fresh();service(121,0x80000000u,0x1234);auto held=session.kernel();b=c.sif();auto before=state(c);
    ok=!session.load_file("",ExceptionMode::Stop,error,true)&&session.kernel()==held&&c.sif()==b&&state(c)==before;
    ok &= fresh()&&session.kernel()!=held&&c.sif()!=b&&session.kernel()->sif_system()==std::array<u32,3>{};
    check("Rejected reload retains both banks; accepted reload creates fresh process/bridge",ok&&held->sif_system()[0]==0x1234);
    auto saved=c.sif();{GraphicsElfSession inner(c);ok=inner.load_file(argv[1],ExceptionMode::Stop,error,true)&&c.sif()!=saved;}
    check("Session scope restores the caller's original bridge attachment",ok&&c.sif()==saved);
    fresh();b=c.sif();c.reset();check("CPU-only reset preserves bus ownership but detaches process services",c.sif()==b&&!c.bootstrap());
    {GraphicsElfSession raw(c);ok=raw.load_file(argv[1],ExceptionMode::Stop,error)&&c.sif()==b&&!c.bootstrap();service(122,4);ok &= c.stop==Stop::Exception&&c.cp0.cause==0x20;}
    check("Raw session preserves explicit caller bridge without enabling HLE",ok&&c.sif()==b);
    auto cooperative=[&](RunnerCpu first,u64 chunk){
        fresh();IopCpu peer;peer.attach_sif(c.sif());
        program(c,entry,{0x24040004,0x2403007a,12,0x30420001,0x1040fffb,0,0x24040002,0x2403007a,12,0x00408025,0x24040001,0x24051234,0x24030079,12,0x24040003,0x24050002,0x24030079,12,13});
        program(peer,{0x3c081d00,0x34095678,0xad090010,0x24090001,0xad090030,0x8d020020,0,0x30420002,0x1040fffc,0,0x8d030000,0,13});
        c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;CooperativeRunner runner(c,peer,first);RunnerResult r;
        for(unsigned attempts=0;attempts<1000;++attempts){r=runner.run(chunk);if(r.stop!=RunnerStop::Budget)break;}
        return r.stop==RunnerStop::Complete&&c.GPR.r[16].UD[0]==0x5678&&peer.r[3]==0x1234&&!c.exception_count&&!peer.exception_count&&c.sif()==peer.sif()&&c.sif()->smflg()==1&&c.sif()->msflg()==2;
    };
    ok=true;for(auto first:{RunnerCpu::Ee,RunnerCpu::Iop})for(u64 chunk:{1u,2u,7u,31u})ok &= cooperative(first,chunk);
    check("Decoded EE syscalls and IOP loads/stores complete a bilateral handshake in either run order",ok);
    auto run=[&](u64 chunk,bool step){fresh();program(c,entry,{0x3c048000,0x2405ffff,0x24030079,12,0x2403007a,12,0x00408025,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);return state(c);};
    auto expected=run(100,false);ok=c.stop==Stop::Break&&c.GPR.r[16].UD[0]==~u64(0);
    for(u64 chunk:{1u,2u,3u,7u})ok &= run(chunk,false)==expected;
    check("Whole run, budgets and step agree across register services",ok&&run(1,true)==expected);
    std::printf("SIF REGISTERS %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

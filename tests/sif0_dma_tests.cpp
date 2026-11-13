// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,destination=0x300000,brk=13;
using Q=Sif0Dma::Qword;
Q tag(unsigned id,u32 at,unsigned qwc,bool irq=false){return {u64(at)<<32|u64(irq?0x80000000u:0u)|(u64(id)<<28)|qwc,0xdeadbeef01234567ULL};}
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u64 memory(const Cpu& c,u32 at,unsigned bytes=8){u64 v=0;c.read(at,bytes,v);return v;}
std::vector<u64> state(const Cpu& c,const Sif0Dma& s){
    std::vector<u64> r{s.chcr(),s.madr(),s.qwc(),s.reads(),s.writes(),s.starts(),s.stops(),s.packets(),s.tags(),s.qwords(),s.dmac()?s.dmac()->control():0,s.dmac()?s.dmac()->status():0,c.instructions,c.exception_count,c.pc,c.next_pc,u64(c.stop)};
    for(u32 base:{destination,Cpu::ram_size-256})for(unsigned n=0;n<256;n+=8)r.push_back(memory(c,base+n));
    for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;if(!c.ready())return 2;unsigned total=0,passed=0;std::string error;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SIF0 DMA %02u %s\n",ok?"PASS":"FAIL",total,name);};
    std::shared_ptr<DmacRegisters> dmac;std::shared_ptr<GifDma> gif;std::shared_ptr<Sif0Dma> sif;
    auto fresh=[&]{c.reset(entry);dmac=std::make_shared<DmacRegisters>(true);gif=std::make_shared<GifDma>(dmac);sif=std::make_shared<Sif0Dma>(dmac);c.attach_gif(std::make_shared<GifGs>());c.attach_gif_dma(gif);c.attach_sif0_dma(sif);};
    auto write=[&](u32 a,u32 v){return c.write(a,4,v);};
    auto arm=[&](u32 value=0x184u){return write(Sif0Dma::chcr_address,value);};
    auto normal=[&](unsigned qwc=2){return write(Sif0Dma::madr_address,destination)&&write(Sif0Dma::qwc_address,qwc)&&arm(0x100);};
    const std::vector<Q> packet={tag(1,destination,1),{0x1122334455667788ULL,0xaabbccddeeff0011ULL},tag(7,destination+32,1),{0x8877665544332211ULL,0x1100ffeeddccbbaaULL}};
    fresh();bool ok=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(u32 address:{Sif0Dma::chcr_address,Sif0Dma::madr_address,Sif0Dma::qwc_address}){
        u64 v=~u64(0);ok &= c.mapped(address|alias,4)&&c.writable_mapped(address|alias,4)&&c.read(address|alias,4,v)&&v==0;
        for(unsigned width:{1u,2u,8u,16u})ok &= !c.mapped(address|alias,width)&&!c.writable_mapped(address|alias,width);
    }
    check("Exact word registers and KSEG aliases start at real zero state",ok&&!sif->armed()&&!sif->packets()&&dmac==gif->dmac()&&dmac==sif->dmac());
    ok=true;u64 untouched=0x1234;for(u32 address:{0x1000c001u,0x1000c004u,0x1000c030u,0x1000c080u})ok &= !c.read(address,4,untouched)&&untouched==0x1234&&!c.write(address,4,0);
    check("Unknown channel registers and invalid lanes stay unmapped",ok);
    auto before=state(c,*sif);ok=true;for(u32 value:{1u,2u,8u,0x40u,0x200u,0xffffu})ok &= !arm(value)&&state(c,*sif)==before;
    check("Unsupported CHCR modes/bits reject transactionally",ok);
    ok=arm();before=state(c,*sif);ok &= sif->armed()&&sif->chcr()==0x184&&!sif->receive(c,packet)&&state(c,*sif)==before;
    check("Disabled DMAE permits arming but never invents data/completion",ok&&!dmac->status()&&sif->starts()==1);
    c.run(0);before=state(c,*sif);ok=c.run(0)==Stop::Budget&&state(c,*sif)==before;
    check("Waiting receiver consumes no autonomous instructions or completion events",ok&&!sif->packets());
    ok=write(GifDma::ctrl_address,1)&&sif->receive(c,packet);
    check("Destination CNT/END packet copies both 128-bit payloads",ok&&memory(c,destination)==packet[1].low&&memory(c,destination+8)==packet[1].high&&memory(c,destination+32)==packet[3].low&&memory(c,destination+40)==packet[3].high&&memory(c,destination+16)==0);
    check("Completion records final MADR/TAG/QWC and one shared D_STAT bit",!sif->armed()&&sif->chcr()==0x70000084&&sif->madr()==destination+48&&!sif->qwc()&&sif->packets()==1&&sif->tags()==2&&sif->qwords()==2&&gif->status()==0x20&&!c.exception_count&&!c.intc_status());
    before=state(c,*sif);check("Completed receiver cannot consume a duplicate packet",!sif->receive(c,packet)&&state(c,*sif)==before);
    ok=write(GifDma::stat_address,0x00200000)&&gif->status()==0x00200020&&write(GifDma::stat_address,0x20)&&gif->status()==0x00200000&&write(GifDma::stat_address,0x00200000)&&!gif->status();
    check("D_STAT completion is W1C while channel masks toggle by command",ok&&!c.intc_pending()&&!c.exception_count);
    fresh();normal();write(GifDma::ctrl_address,1);ok=sif->receive(c,{packet[1],packet[3]});
    check("Normal receive uses programmed MADR/QWC without parsing source data",ok&&sif->chcr()==0&&sif->madr()==destination+32&&!sif->qwc()&&!sif->tags()&&sif->qwords()==2&&memory(c,destination+16)==packet[3].low);
    fresh();normal();write(GifDma::ctrl_address,1);before=state(c,*sif);
    ok=!sif->receive(c,{packet[1]})&&state(c,*sif)==before&&!sif->receive(c,{packet[1],packet[3],packet[1]})&&state(c,*sif)==before;
    check("Normal short/trailing data cannot cause partial RAM/register updates",ok);
    fresh();arm();write(GifDma::ctrl_address,1);before=state(c,*sif);
    auto reject=[&](std::vector<Q> stream){return !sif->receive(c,stream)&&state(c,*sif)==before;};
    ok=reject({})&&reject({tag(7,destination,2),packet[1]})&&reject({tag(1,destination,1),packet[1]})&&reject({tag(7,destination,1),packet[1],packet[3]});
    check("Incomplete chains, missing terminators and trailing data reject atomically",ok);
    ok=true;for(unsigned id:{0u,2u,3u,4u,5u,6u})ok &= reject({tag(id,destination,1),packet[1]});
    for(u64 bits:{u64(1)<<16,u64(1)<<26,u64(1)<<27,u64(1)<<63}){auto bad=packet;bad[2].low|=bits;ok &= reject(bad);}
    check("CNTS/stall, source-chain IDs, PCE/reserved bits and SPR reject",ok);
    ok=true;for(u32 address:{destination+1,Cpu::ram_size-16,Cpu::ram_size,0x10000000u,0x70000000u,0x80000000u,0xfffffff0u}){
        auto bad=packet;bad[2]=tag(7,address,2);bad.push_back(packet[1]);ok &= reject(bad);
    }
    check("Late invalid destinations preserve earlier valid packet bytes",ok);
    auto big=std::vector<Q>(Sif0Dma::max_qwc+Sif0Dma::max_tags+1);ok=reject(big);
    std::vector<Q> excessive;for(unsigned n=0;n<65;++n)excessive.push_back(tag(n==64?7:1,destination,0));ok &= reject(excessive);
    auto qwc_big=std::vector<Q>(1026);qwc_big[0]=tag(7,destination,1025);ok &= reject(qwc_big);
    check("Packet, tag and aggregate payload limits reject without effects",ok);
    std::vector<Q> maximum;for(unsigned n=0;n<64;++n){maximum.push_back(tag(n==63?7:1,destination+n*256,16));for(unsigned q=0;q<16;++q)maximum.push_back({u64(n*16+q),~u64(n*16+q)});}
    check("Exactly 64 tags/1024 payload qwords are accepted",sif->receive(c,maximum)&&sif->tags()==64&&sif->qwords()==1024&&memory(c,destination+1023*16)==1023&&memory(c,destination+1023*16+8)==~u64(1023));
    fresh();arm();write(GifDma::ctrl_address,1);ok=sif->receive(c,{tag(7,Cpu::ram_size-16,1),packet[1]});
    check("Destination may end at the exact RAM boundary",ok&&sif->madr()==Cpu::ram_size&&memory(c,Cpu::ram_size-8)==packet[1].high);
    fresh();arm();write(GifDma::ctrl_address,1);ok=sif->receive(c,{tag(7,0,0)});
    check("Zero-QWC END completes an actual tag without a memory write",ok&&sif->packets()==1&&sif->tags()==1&&!sif->qwords()&&!sif->madr()&&dmac->status()==0x20);
    fresh();arm();write(GifDma::ctrl_address,1);ok=sif->receive(c,{tag(1,destination,1,true),packet[1]});
    check("TIE plus tag IRQ terminates CNT and retains tag bits",ok&&sif->chcr()==0x90000084&&sif->tags()==1&&sif->qwords()==1);
    fresh();arm(0x104);write(GifDma::ctrl_address,1);auto irq_ignored=packet;irq_ignored[0]=tag(1,destination,1,true);
    check("IRQ without TIE continues to the END tag",sif->receive(c,irq_ignored)&&sif->tags()==2&&sif->chcr()==0x70000004);
    fresh();normal();before=state(c,*sif);ok=!arm()&&!write(Sif0Dma::madr_address,0)&&!write(Sif0Dma::qwc_address,0)&&state(c,*sif)==before;
    ok &= arm(0)&&!sif->armed()&&sif->stops()==1&&sif->qwc()==2&&!dmac->status();
    check("Active reprogramming rejects; explicit stop retains pending MADR/QWC",ok);
    fresh();before=state(c,*sif);ok=!arm(0x100)&&state(c,*sif)==before;
    for(u32 address:{1u,0x80000000u,0x10000000u,Cpu::ram_size+16})ok &= !write(Sif0Dma::madr_address,address)&&state(c,*sif)==before;
    ok &= !write(Sif0Dma::qwc_address,1025)&&state(c,*sif)==before;
    check("Invalid programmed normal DMA ranges/counts reject before starting",ok);
    fresh();normal();auto held=sif;c.reset();check("CPU reset detaches process receive ownership",!c.sif0_dma()&&!held->receive(c,{packet[1],packet[3]})&&held->armed());
    fresh();normal();held=sif;c.attach_sif0_dma(std::make_shared<Sif0Dma>(dmac));check("Detached receiver cannot write current CPU RAM",!held->receive(c,{packet[1],packet[3]})&&memory(c,destination)==0);
    fresh();arm();c.attach_gif_dma(std::make_shared<GifDma>());before=state(c,*sif);
    check("Mismatched global DMAC owner prevents packet transfer",!sif->receive(c,packet)&&state(c,*sif)==before);
    fresh();before=state(c,*sif);ok=true;for(u32 command:{0x00400000u,0x80000000u,0x00400001u})ok &= !write(GifDma::stat_address,command)&&state(c,*sif)==before;
    check("Unsupported DMAC masks reject before any lower-half acknowledgement",ok);
    fresh();dmac->complete_gif();dmac->complete_sif0();ok=gif->status()==0x24&&write(GifDma::stat_address,4)&&gif->status()==0x20&&write(GifDma::stat_address,0x00240020)&&gif->status()==0x00240000;
    check("GIF and SIF0 completions/masks share state with isolated acknowledgement",ok);
    fresh();arm();write(GifDma::ctrl_address,1);ok=sif->receive(c,packet);
    c.write(0x200000,8,0x1000000000008001ULL);c.write(0x200008,8,0xe);
    c.write(0x200010,8,0x3f800000aabbccddULL);c.write(0x200018,8,1);
    ok &= write(GifDma::madr_address,0x200000)&&write(GifDma::qwc_address,2)&&write(GifDma::chcr_address,0x101);
    check("Actual GIF transfer retains completed SIF0 state on the shared controller",ok&&gif->status()==0x24&&gif->transfers()==1&&c.gif()->registers()[1]==0x3f800000aabbccddULL&&sif->packets()==1&&memory(c,destination)==packet[1].low);
    fresh();ok=true;
    for(unsigned op:{0x1au,0x1bu,0x22u,0x26u,0x2au,0x2cu,0x2du,0x2eu}){
        c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;c.GPR.r[8].UD[0]=Sif0Dma::chcr_address;c.GPR.r[9].UD[0]=0x12345678;
        program(c,entry,{(op<<26)|(8<<21)|(9<<16),brk});c.run(2);
        ok &= c.stop==Stop::AddressError&&!sif->reads()&&!sif->writes()&&!sif->armed()&&c.GPR.r[9].UD[0]==0x12345678;
    }
    check("Merge loads/stores cannot use RAM read-modify-write on channel registers",ok);
    GifDma legacy;u32 v=0;ok=legacy.dmac()->write_status(4)&&!legacy.dmac()->write_status(0x20)&&!legacy.dmac()->write_status(0x40000)&&legacy.read(GifDma::stat_address,4,v)&&v==0;
    check("Legacy GIF-only profile retains its original strict register contract",ok);
    fresh();auto saved=sif;{GraphicsElfSession session(c);ok=session.load_file(argv[1],ExceptionMode::Stop,error,true)&&c.sif0_dma()!=saved&&c.sif0_dma()->dmac()==session.dma()->dmac();auto process=c.sif0_dma();auto current=session.dma();
        ok &= !session.load_file("",ExceptionMode::Stop,error,true)&&c.sif0_dma()==process&&session.dma()==current;
        ok &= session.load_file(argv[1],ExceptionMode::Stop,error,true)&&c.sif0_dma()!=process;
    }
    check("Bootstrap loads own fresh receive state; rejected loads and scope restore preserve prior owners",ok&&c.sif0_dma()==saved&&c.gif_dma()==gif);
    {GraphicsElfSession session(c);ok=session.load_file(argv[1],ExceptionMode::Stop,error)&&!c.sif0_dma()&&!session.dma()->dmac()->has_sif0();}
    check("Raw ELF mode leaves SIF0 unmapped and restores caller attachment afterwards",ok&&c.sif0_dma()==saved);
    GraphicsElfSession session(c);
    auto service=[&](u32 id){program(c,entry,{12});c.GPR.r[3].UD[0]=id;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;return c.run(1)==Stop::Budget;};
    auto root=[&](bool establish=true){if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;if(!establish)return true;
        u32 args=0;for(const auto& r:session.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[4].UD[0]=0x200000;c.GPR.r[5].UD[0]=0xffffffffu;c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=entry+0x100;return args&&service(60);
    };
    root();sif=c.sif0_dma();c.GPR.r[2].UD[0]=0x123456789abcdef0ULL;c.GPR.r[2].UD[1]=0xfedcba9876543210ULL;
    check("Real SetDChain syscall arms shared receiver and preserves void return lanes",service(120)&&sif->chcr()==0x184&&sif->starts()==1&&sif->writes()==1&&c.GPR.r[2].UD[0]==0x123456789abcdef0ULL&&c.GPR.r[2].UD[1]==0xfedcba9876543210ULL&&!c.exception_count);
    root();check("Exact interrupt syscall variant arms the same selected device",service(u32(-120))&&c.sif0_dma()->armed());
    root(false);check("Missing bootstrap root keeps the native syscall exception",!service(120)&&c.cp0.cause==0x20&&!c.sif0_dma()->armed());
    root();sif=c.sif0_dma();c.attach_sif0_dma({});ok=!service(120)&&c.cp0.cause==0x20&&!sif->armed();c.attach_sif0_dma(sif);
    check("Missing receive attachment cannot fabricate SetDChain success",ok);
    root();sif=c.sif0_dma();service(120);auto calls=session.kernel()->handled_calls();
    check("Restarting an active channel retains a native exception and existing transfer",!service(120)&&c.cp0.cause==0x20&&sif->starts()==1&&sif->writes()==1&&session.kernel()->handled_calls()==calls&&sif->armed());
    root();sif=c.sif0_dma();program(c,entry,{0x10000001,12,brk});c.GPR.r[3].UD[0]=120;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(3);
    check("Delay-slot SetDChain keeps EPC/BD and receiver unchanged",c.stop==Stop::Exception&&c.cp0.cause==0x80000020u&&c.cp0.epc==entry&&!sif->armed());
    root();sif=c.sif0_dma();program(c,entry+0x100,{0x24021234,0x03e00008,0});c.GPR.r[4].UD[0]=120;c.GPR.r[5].UD[0]=entry+0x100;service(116);service(120);c.run(4);
    check("Registered guest override retains precedence over native channel arming",!sif->armed()&&c.GPR.r[2].UD[0]==0x1234&&session.kernel()->returns()==1);
    for(bool safe:{false,true}){
        root();sif=c.sif0_dma();program(c,entry+0x100,{safe?0x2403ff88u:0x24030078u,12,0x00001025,0x03e00008,0});
        c.GPR.r[4].UD[0]=11;c.GPR.r[5].UD[0]=entry+0x100;c.GPR.r[6].UD[0]=0xffffffffu;c.GPR.r[7].UD[0]=0;service(16);
        c.GPR.r[4].UD[0]=11;service(20);c.request_intc(11);c.cp0.status=0x10401;
        program(c,entry+0x80,{brk});c.pc=entry+0x80;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(20);
        check(safe?"Interrupt variant arms SIF0 inside an actual protected callback":"Normal variant rejects active interrupt ownership before device effects",
            safe?(c.stop==Stop::Break&&sif->armed()&&sif->starts()==1&&!c.exception_count&&session.kernel()->list_returns()==1)
                :(c.stop==Stop::Exception&&c.cp0.epc==entry+0x104&&!sif->armed()&&!sif->writes()));
    }
    auto executed=[&](u64 budget,bool step){root();program(c,entry,{0x24030078,12,0x3c081000,0x3508c000,0x8d090000,0x3c0a1000,0x354ae000,0x240b0001,0xad4b0000,brk});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);
        auto r=state(c,*c.sif0_dma());r.push_back(c.timers()->cycles());return r;};
    auto expected=executed(100,false);ok=c.stop==Stop::Break&&c.GPR.r[9].UD[0]==0x184&&c.sif0_dma()->reads()==1;
    for(u64 budget:{1u,2u,3u,7u})ok &= executed(budget,false)==expected;
    check("Guest syscall/LW/SW run, step and budgets agree with instruction clock",ok&&executed(1,true)==expected);
    std::printf("SIF0 DMA %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

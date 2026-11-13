// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/iop.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x100,table=0x300000,source=0x310000,destination=0x18000,marker=0x320000;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const IopCpu& c,u32 at){u32 v=0;c.read(at,4,v);return v;}
void descriptor(Cpu& c,u32 at=table,u32 src=source,u32 dest=destination,u32 size=20,u32 attr=0x44){c.write(at,4,src);c.write(at+4,4,dest);c.write(at+8,4,size);c.write(at+12,4,attr);}
void pattern(Cpu& c,u32 at,unsigned bytes,u8 seed=17){for(unsigned n=0;n<bytes;++n)c.write(at+n,1,u8(seed+n*37));}
std::vector<u64> state(const Sif1Dma& s){
    std::vector<u64> r={s.queued(),s.next_id(),s.last_completed(),s.submissions(),s.completions(),s.submitted_bytes(),s.delivered_bytes(),s.status_queries()};
    for(unsigned n=0;n<s.queued();++n){const auto b=s.summary(n);for(u32 v:{b.id,b.transfers,b.logical_bytes,b.payload_bytes,b.hash})r.push_back(v);
        for(unsigned k=0;k<b.transfers;++k){const auto t=s.transfer(n,k);for(u32 v:{t->source,t->destination,t->size,t->bytes,t->attributes})r.push_back(v);}
    }return r;
}
bool payload(const IopCpu& i,u32 dest,unsigned bytes,u8 seed=17){for(unsigned n=0;n<bytes;++n){u32 v=0;if(!i.read(dest+n,1,v)||v!=u8(seed+n*37))return false;}return true;}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;IopCpu i;if(!c.ready()||!i.ready())return 2;
    unsigned total=0,passed=0;std::shared_ptr<SifRegisters> bus;std::shared_ptr<Sif1Dma> s;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s SIF1 %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto fresh=[&](){c.reset();i.reset();bus=std::make_shared<SifRegisters>();s=std::make_shared<Sif1Dma>(bus);c.attach_sif(bus);i.attach_sif(bus);c.attach_sif1_dma(s);i.attach_sif1_dma(s);descriptor(c);pattern(c,source,64);};
    u32 id=0;Sif1Dma::Receipt receipt{};fresh();
    check("Fresh shared transport has no ready data, IDs or fabricated completions",s->attached(c)&&!s->queued()&&s->next_id()==1&&!s->submissions()&&!s->completions()&&!s->transfer(0,0)&&!s->summary(0).id);
    bool ok=s->submit(c,table,1,id)&&id==1&&s->queued()==1&&s->status(id)==1&&!s->completions()&&!word(i,destination);
    const auto b=s->summary(0);const auto t=s->transfer(0,0);
    check("SDK-shaped20-byte command queues32 real source bytes, still pending",ok&&b.logical_bytes==20&&b.payload_bytes==32&&b.transfers==1&&t&&t->source==source&&t->destination==destination&&t->attributes==0x44);
    pattern(c,source,32,91);descriptor(c,table,source+32,destination+64,16,0);
    ok=s->receive(c,i,receipt)&&receipt.id==id&&receipt.transfers==1&&receipt.payload_bytes==32&&receipt.interrupt_requests==1;
    check("Queue owns immutable bytes and metadata after source/table reuse",ok&&payload(i,destination,32)&&!word(i,destination+64)&&s->status(id)==-1&&!s->queued());
    check("Receipt requests an interrupt without inventing native IRQs or CPU work",!c.instructions&&!i.instructions&&!c.exception_count&&!i.exception_count&&!c.intc_status()&&!i.intc_status()&&s->completions()==1&&s->delivered_bytes()==32&&!bus->smflg()&&!bus->msflg());
    const u32 read_back[]={0x3c080001,0x35088000,0x8d100000,0,0x3c091d00,0xad300010,13};
    for(unsigned n=0;n<7;++n)i.write(IopCpu::lab_entry+n*4,4,read_back[n]);
    i.run(20);
    check("Decoded IOP LW reads delivered packet and SW posts its value back to EE",i.stop==Stop::Break&&i.instructions==7&&!i.exception_count&&i.r[16]==0x805b3611&&bus->smcom()==0x805b3611);
    auto before=state(*s);receipt={99,98,97,96};
    check("Empty/duplicate receive preserves receipt and all transport state",!s->receive(c,i,receipt)&&receipt.id==99&&receipt.interrupt_requests==96&&state(*s)==before);
    fresh();ok=true;
    for(unsigned n=0;n<16;++n){pattern(c,source+n*64,48,u8(n+1));descriptor(c,table+n*16,source+n*64,destination+n*64,n+17,n==15?0x44:0);}
    ok=s->submit(c,table,16,id)&&s->receive(c,i,receipt)&&receipt.transfers==16;
    for(unsigned n=0;n<16;++n)ok &= payload(i,destination+n*64,(n+32)&~15u,u8(n+1));
    check("Sixteen descriptors retain order, sizes and each rounded padding byte",ok);
    fresh();descriptor(c,table,source,destination,32,0);descriptor(c,table+16,source+32,destination+16,16,0x44);
    ok=s->submit(c,table,2,id)&&s->receive(c,i,receipt);
    check("Overlapping destinations commit in descriptor order",ok&&payload(i,destination,16)&&payload(i,destination+16,16,u8(17+32*37)));
    fresh();pattern(c,Cpu::ram_size-Sif1Dma::max_bytes,Sif1Dma::max_bytes);descriptor(c,table,Cpu::ram_size-Sif1Dma::max_bytes,IopCpu::ram_size-Sif1Dma::max_bytes,Sif1Dma::max_bytes-1);
    check("Maximum aggregate payload can end at both exact RAM boundaries",s->submit(c,table,1,id)&&s->receive(c,i,receipt)&&receipt.payload_bytes==Sif1Dma::max_bytes&&payload(i,IopCpu::ram_size-Sif1Dma::max_bytes,Sif1Dma::max_bytes));
    fresh();ok=true;for(u32 alias:{0u,0x80000000u,0xa0000000u}){descriptor(c,table,source|alias,destination,1);ok &= s->submit(c,table|alias,1,id)&&s->receive(c,i,receipt)&&payload(i,destination,16);}
    check("EE table/source RAM aliases retain physical IOP destination semantics",ok);
    fresh();before=state(*s);id=77;ok=true;
    for(u32 count:{0u,17u,0x80000000u,0xffffffffu})ok &= !s->submit(c,table,count,id)&&id==77&&state(*s)==before;
    for(u32 address:{0u,table+1,Cpu::ram_size-4,0x70000000u,0x1000f200u,0xfffffffcu})ok &= !s->submit(c,address,1,id)&&id==77&&state(*s)==before;
    check("Bad counts and incomplete/unmapped descriptor tables reject atomically",ok);
    ok=true;
    for(u32 src:{source+1,Cpu::ram_size-16,0x70000000u,0x1fc00000u,0x1000f240u,0xfffffff0u}){descriptor(c,table,src);ok &= !s->submit(c,table,1,id)&&state(*s)==before;}
    for(u32 dest:{destination+1,IopCpu::ram_size-16,IopCpu::ram_size,0x80018000u,0x1f800000u,0xfffffffcu}){descriptor(c,table,source,dest);ok &= !s->submit(c,table,1,id)&&state(*s)==before;}
    for(u32 size:{0u,16385u,0x7fffffffu,0x80000000u,0xffffffffu}){descriptor(c,table,source,destination,size);ok &= !s->submit(c,table,1,id)&&state(*s)==before;}
    check("Source, destination and rounded size bounds never access devices or wrap",ok&&!bus->iop_request_pending()&&!word(i,destination));
    fresh();ok=true;for(u32 attr=0;attr<256;++attr){descriptor(c,table,source,destination,16,attr);before=state(*s);
        const bool selected=attr==0||attr==4||attr==0x40||attr==0x44;
        if(selected)ok &= s->submit(c,table,1,id)&&s->receive(c,i,receipt)&&receipt.interrupt_requests==unsigned((attr&4)!=0);
        else ok &= !s->submit(c,table,1,id)&&state(*s)==before;
    }
    check("All eight-bit attribute patterns select only0/INT_O/ERT combinations",ok);
    fresh();descriptor(c,table,source,destination,16,0x40);descriptor(c,table+16,source+16,destination+16,16,0);before=state(*s);
    ok=!s->submit(c,table,2,id)&&state(*s)==before;
    descriptor(c,table,source,destination,16,0);descriptor(c,table+16,source+16,IopCpu::ram_size-16,32,0x44);
    check("Early ERT and a late invalid descriptor cannot enqueue an earlier prefix",ok&&!s->submit(c,table,2,id)&&state(*s)==before&&!word(i,destination));
    fresh();descriptor(c,table,source,destination,Sif1Dma::max_bytes,0);descriptor(c,table+16,source,destination,1,0x44);before=state(*s);
    check("Aggregate limit applies across descriptors before any payload allocation",!s->submit(c,table,2,id)&&state(*s)==before);
    fresh();ok=true;for(unsigned n=0;n<8;++n){pattern(c,source,32,u8(n+1));ok &= s->submit(c,table,1,id)&&id==n+1;}
    before=state(*s);id=99;ok &= s->submit(c,table,1,id)&&id==0&&state(*s)==before;
    for(unsigned n=0;n<8;++n)ok &= s->receive(c,i,receipt)&&receipt.id==n+1&&payload(i,destination,32,u8(n+1));
    check("Full queue returns real backpressure; pending batches drain FIFO",ok&&!s->queued()&&s->next_id()==9);
    ok=true;for(unsigned n=0;n<24;++n)ok &= s->submit(c,table,1,id)&&id==n+9&&s->status(id)==1&&s->receive(c,i,receipt)&&receipt.id==id&&s->status(id)==-1;
    check("Ring reuse does not reuse handles or revive completed/unknown jobs",ok&&s->status(0)==-1&&s->status(1)==-1&&s->status(0xffffffffu)==-1);
    fresh();s->submit(c,table,1,id);before=state(*s);auto held=s;
    c.attach_sif1_dma(std::make_shared<Sif1Dma>(bus));ok=!held->receive(c,i,receipt)&&!held->submit(c,table,1,id)&&state(*held)==before;
    c.attach_sif1_dma(held);c.attach_sif(std::make_shared<SifRegisters>());ok &= !held->receive(c,i,receipt)&&!held->submit(c,table,1,id)&&state(*held)==before;c.attach_sif(bus);
    i.attach_sif1_dma({});ok &= !s->receive(c,i,receipt)&&state(*s)==before;i.attach_sif1_dma(s);i.attach_sif(std::make_shared<SifRegisters>());
    check("Detached/replaced sender, receiver or mailbox bridge cannot transfer",ok&&!s->receive(c,i,receipt)&&state(*s)==before&&!word(i,destination));
    fresh();s->submit(c,table,1,id);held=s;c.reset();
    check("EE reset detaches process send ownership and cannot deliver retained packets",!c.sif1_dma()&&!held->receive(c,i,receipt)&&held->queued()==1);
    fresh();auto saved=s;std::string error;
    {GraphicsElfSession session(c);ok=session.load_file(argv[1],ExceptionMode::Stop,error,true)&&c.sif1_dma()!=saved&&c.sif1_dma()->attached(c);auto process=c.sif1_dma();
        ok &= !session.load_file("",ExceptionMode::Stop,error,true)&&c.sif1_dma()==process;
        ok &= session.load_file(argv[1],ExceptionMode::Stop,error,true)&&c.sif1_dma()!=process;
    }
    check("Accepted reload replaces send state; rejected reload and scope restore preserve owners",ok&&c.sif1_dma()==saved&&c.sif()==bus);
    {GraphicsElfSession session(c);ok=session.load_file(argv[1],ExceptionMode::Stop,error)&&!c.sif1_dma();}
    check("Raw ELF launch disables process submissions and restores explicit caller transport",ok&&c.sif1_dma()==saved);
    GraphicsElfSession session(c);
    auto service=[&](u32 call,u32 a=table,u32 b=1){program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;c.GPR.r[3].UD[0]=call;c.GPR.r[4].UD[0]=a;c.GPR.r[5].UD[0]=b;return c.run(1)==Stop::Budget;};
    auto root=[&](bool establish=true){if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;s=c.sif1_dma();bus=c.sif();i.reset();i.attach_sif(bus);i.attach_sif1_dma(s);descriptor(c);pattern(c,source,64);if(!establish)return true;
        u32 args=0;for(const auto& r:session.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;return args&&service(60,0x200000,0xffffffffu);
    };
    root();c.GPR.r[2].UD[1]=0xfedcba9876543210ULL;
    ok=service(119)&&c.GPR.r[2].UD[0]==1&&c.GPR.r[2].UD[1]==0xfedcba9876543210ULL&&s->queued()==1;
    ok &= service(118,1)&&c.GPR.r[2].UD[0]==1&&!s->completions();s->receive(c,i,receipt);
    check("Real syscalls return accepted handle, pending state and signed completion status",ok&&service(118,1)&&c.GPR.r[2].UD[0]==~u64(0)&&c.GPR.r[2].UD[1]==0xfedcba9876543210ULL);
    root();ok=service(u32(-119))&&c.GPR.r[2].UD[0]==1&&service(u32(-118),1)&&c.GPR.r[2].UD[0]==1;
    check("Exact interrupt-form service IDs share the same transport and status",ok&&s->queued()==1&&s->status_queries()==1);
    root(false);before=state(*s);check("No root retains native syscall exception before any queue effect",!service(119)&&c.cp0.cause==0x20&&state(*s)==before);
    ok=true;for(u32 flags:{Cpu::status_exl,Cpu::status_erl}){root();before=state(*s);c.cp0.status=flags;ok &= !service(119)&&state(*s)==before;}
    root();before=state(*s);ok &= !service(119,table,0)&&c.cp0.cause==0x20&&state(*s)==before;
    root();before=state(*s);c.GPR.r[3].UD[0]=119;c.GPR.r[4].UD[0]=table;c.GPR.r[5].UD[0]=1;program(c,entry,{0x10000001,12,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(3);
    check("Invalid requests, EXL/ERL and delay slots preserve transport before native failure",ok&&c.cp0.cause==0x80000020u&&c.cp0.epc==entry&&state(*s)==before);
    root();program(c,handler,{0x24020077,0x03e00008,0});service(116,119,handler);service(119,0,0);c.run(4);
    check("Positive guest syscall override precedes descriptor validation",c.GPR.r[2].UD[0]==0x77&&!s->queued()&&session.kernel()->returns()==1);
    root();program(c,handler,{0x3c040030,0x24050001,0x2403ff89,12,0x00402025,0x2403ff8a,12,0x3c080032,0xad020000,0x00001025,0x03e00008,0});
    c.GPR.r[6].UD[0]=0xffffffffu;c.GPR.r[7].UD[0]=0;service(18,5,handler);service(22,5);c.write(GifDma::ctrl_address,4,1);c.gif_dma()->dmac()->complete_sif0();program(c,entry+4,{13});c.pc=entry+4;c.next_pc=entry+8;c.cp0.status=0x10801;c.stop=Stop::Running;c.run(100);
    u64 mark=0;c.read(marker,4,mark);
    check("Protected DMAC callback can enqueue/poll via exact interrupt variants",c.stop==Stop::Break&&mark==1&&s->queued()==1&&session.kernel()->dmac_returns()==1&&!c.exception_count);
    root();program(c,handler,{0x3c040030,0x24050001,0x24030077,12,0x03e00008,0});c.GPR.r[6].UD[0]=0xffffffffu;c.GPR.r[7].UD[0]=0;service(18,5,handler);service(22,5);c.gif_dma()->dmac()->complete_sif0();c.write(GifDma::ctrl_address,4,1);program(c,entry+4,{13});c.pc=entry+4;c.next_pc=entry+8;c.cp0.status=0x10801;c.stop=Stop::Running;c.run(100);
    check("Normal submit form in a protected callback retains native failure without enqueue",c.stop==Stop::Exception&&c.cp0.cause==0x20&&!s->queued()&&session.kernel()->dmac_callbacks()==1&&!session.kernel()->dmac_returns());
    auto execute=[&](u64 chunk,bool step){root();program(c,entry,{0x3c040030,0x24050001,0x24030077,12,0x00402025,0x24030076,12,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);
        auto result=state(*s);for(u64 v:{c.instructions,c.exception_count,u64(c.pc),u64(c.next_pc),u64(c.stop),session.kernel()->handled_calls(),c.timers()->cycles()})result.push_back(v);
        for(auto g:c.GPR.r){result.push_back(g.UD[0]);result.push_back(g.UD[1]);}return result;
    };
    const auto expected=execute(100,false);ok=c.stop==Stop::Break&&s->queued()==1&&c.GPR.r[2].UD[0]==1;
    for(u64 budget:{1u,2u,3u,7u})ok &= execute(budget,false)==expected;
    check("Whole/split/timed/step execution agrees across real submit and status syscalls",ok&&execute(1,true)==expected);
    std::printf("SIF1 DMA %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,handler=entry+0x80,second=entry+0xc0,marker=0x300000,vector=0x80000200;
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> table(const BootstrapKernel& k){
    std::vector<u64> r{k.dmac_size(),k.dmac_updates(),k.dmac_mask_changes(),k.dmac_interrupts(),k.dmac_returns(),k.dmac_callbacks(),k.dmac_callback_returns(),k.dmac_active()};
    for(unsigned n=0;n<k.dmac_size();++n){const auto h=k.dmac_handler(k.dmac_order()[n]);for(u32 v:{h->id,h->cause,h->address,h->arg,h->gp})r.push_back(v);}return r;
}
std::vector<u64> regs(const Cpu& c){
    std::vector<u64> r;for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto g:{c.HI,c.LO}){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}for(auto f:c.fpr)r.push_back(f);
    for(u32 v:{c.sa,c.fpu_acc,c.fcr31,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0.error_epc,c.cp0_config()})r.push_back(v);
    return r;
}
std::vector<u64> state(const Cpu& c){
    auto r=regs(c);for(u64 v:{u64(c.pc),u64(c.next_pc),u64(c.delay_slot),c.instructions,c.exception_count,u64(c.stop),u64(c.dmac_pending()),u64(c.gif_dma()->control()),u64(c.gif_dma()->status()),c.timers()?c.timers()->cycles():0})r.push_back(v);
    if(c.bootstrap()){auto t=table(*c.bootstrap());r.insert(r.end(),t.begin(),t.end());}for(unsigned n=0;n<16;++n)r.push_back(word(c,marker+n*4));return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;if(!c.ready())return 2;GraphicsElfSession session(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s DMAC IRQ %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 a0=0,u32 a1=0,u32 a2=0,u32 a3=0){program(c,entry,{12});c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a0;c.GPR.r[5].UD[0]=a1;c.GPR.r[6].UD[0]=a2;c.GPR.r[7].UD[0]=a3;c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;return c.run(1)==Stop::Budget;};
    auto fresh=[&](bool root=true){
        if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        c.zero_ram(marker,1024);
        if(!root)return true;
        u32 args=0;for(const auto& r:session.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[8].UD[0]=handler; // service overwrites a0..a3 only.
        if(!args||!service(60,0x200000,0xffffffffu,0x20000,args))return false;
        c.GPR.r[29].UD[0]=c.GPR.r[2].UD[0];return true;
    };
    auto add=[&](u32 channel=5,u32 address=handler,u32 next=0xffffffffu,u32 arg=0){service(18,channel,address,next,arg);return s32(c.GPR.r[2].UL[0]);};
    auto remove=[&](u32 channel,u32 id){service(19,channel,id);return s32(c.GPR.r[2].UL[0]);};
    auto mask=[&](u32 channel=5,u32 id=22){service(id,channel);return s32(c.GPR.r[2].UL[0]);};
    auto finish=[&]{for(unsigned n=0;n<1000&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(100);};
    auto fire=[&](u32 flags=0x20){
        c.write(GifDma::ctrl_address,4,1);auto d=c.gif_dma()->dmac();if(flags&4)d->complete_gif();if(flags&0x20)d->complete_sif0();
        c.cp0.status=0x10801;c.pc=entry+4;c.next_pc=entry+8;c.delay_slot=false;c.stop=Stop::Running;
    };
    auto logger=[&]{program(c,handler,{0x3c080030,0x8d090000,0x00095080,0x01485021,0xad450004,0x25290001,0xad090000,0x00001025,0x03e00008,0});program(c,entry+4,{13});};
    fresh();check("New process has independent empty DMAC and INTC queues",!session.kernel()->dmac_size()&&!session.kernel()->intc_size()&&!session.kernel()->dmac_updates());
    fresh(false);add();check("Missing root keeps the original syscall exception",c.stop==Stop::Exception&&c.cp0.cause==0x20&&!session.kernel()->dmac_size());
    fresh();c.GPR.r[28].UD[0]=0x80023450;c.GPR.r[2].UD[1]=0x123456789abcdef0ULL;const auto id=u32(add(5,handler,0,0xfedcba98));auto h=session.kernel()->dmac_handler(id);
    check("Registration captures channel/address/opaque arg/GP with a positive ID",id==1&&h&&h->cause==5&&h->address==handler&&h->arg==0xfedcba98&&h->gp==0x80023450&&c.GPR.r[2].UD[1]==0x123456789abcdef0ULL);
    auto before=table(*session.kernel());bool ok=true;for(u32 channel:{0u,1u,3u,4u,6u,9u,15u,31u,32u,0xffffffffu})ok &= add(channel)==-1&&table(*session.kernel())==before;
    check("Only implemented channels2/5 can allocate handlers",ok);
    ok=true;for(u32 address:{0u,handler+1,0x200000u,0x90000u,Cpu::scratch_base,Cpu::rom_base,BootstrapKernel::interrupt_return_pc})ok &= add(5,address)==-1&&table(*session.kernel())==before;
    for(u32 anchor:{2u,33u,0x80000000u})ok &= add(5,handler,anchor)==-1&&table(*session.kernel())==before;
    check("Invalid code/anchors reject before allocating handles",ok&&add()==2);
    fresh();auto a=u32(add(5,handler,0xffffffffu,1)),b=u32(add(5,handler,0,2)),d=u32(add(5,handler,a,3));
    check("Front/back/before-ID insertion retains queue order",session.kernel()->dmac_order()[0]==b&&session.kernel()->dmac_order()[1]==d&&session.kernel()->dmac_order()[2]==a);
    check("Removal returns remaining handlers on that channel",remove(2,b)==-1&&remove(5,b)==2&&remove(5,d)==1&&remove(5,a)==0&&!session.kernel()->dmac_size());
    fresh();ok=true;for(unsigned n=0;n<32;++n)ok &= add()==s32(n+1);before=table(*session.kernel());ok &= add()==-1&&table(*session.kernel())==before&&remove(5,1)==31&&add()==33;
    check("Capacity is bounded and retired handles never repeat",ok&&session.kernel()->dmac_size()==32);
    fresh();c.GPR.r[5].UD[0]=handler;c.GPR.r[6].UD[0]=0xffffffffu;service(16,11,handler,0xffffffffu);ok=c.GPR.r[2].UL[0]==1&&add()==1;
    check("INTC and DMAC have separate ID namespaces",ok&&session.kernel()->intc_size()==1&&session.kernel()->dmac_size()==1);
    fresh();ok=mask()==1&&mask()==0&&c.gif_dma()->status()==0x00200000&&mask(5,u32(-29))==1&&mask(5,23)==0&&mask(2,u32(-28))==1;
    check("Normal/exact negative mask services are idempotent XOR commands",ok&&c.gif_dma()->status()==0x00040000&&session.kernel()->dmac_mask_changes()==3);
    before=table(*session.kernel());const auto status=c.gif_dma()->status();ok=true;for(u32 channel:{0u,31u,32u,0xffffffffu})ok &= mask(channel)==-1&&table(*session.kernel())==before&&c.gif_dma()->status()==status;
    check("Invalid mask channels cannot shift or alter global status",ok);
    fresh();logger();add(5,handler,0xffffffffu,1);add(5,handler,0,2);add(2,handler,0,9);mask();fire();auto n=c.instructions,cycles=c.timers()->cycles();c.run(1);
    check("HLE DMAC entry acknowledges only its flag without counting/ticking",c.pc==handler&&c.instructions==n&&c.timers()->cycles()==cycles&&session.kernel()->dmac_active()&&!session.kernel()->timer3_active()&&!session.kernel()->list_active()&&c.gif_dma()->status()==0x00200000&&!c.exception_count);
    finish();check("Matching callbacks run in queue order and restore interrupted execution",c.stop==Stop::Break&&word(c,marker)==2&&word(c,marker+4)==2&&word(c,marker+8)==1&&session.kernel()->dmac_callbacks()==2&&session.kernel()->dmac_returns()==1&&session.kernel()->dmac_callback_returns()==2);
    fresh();add(5,handler,0,0x80000055);c.GPR.r[28].UD[0]=0x80012340;remove(5,1);add(5,handler,0,0x80000055);
    program(c,handler,{0x3c080030,0xad040000,0xad050004,0xad060008,0xad1c000c,0x00001025,0x03e00008,0});program(c,entry+4,{13});mask();fire();finish();
    check("Callback ABI supplies channel, signed32 arg/GP and null native frame",c.stop==Stop::Break&&word(c,marker)==5&&word(c,marker+4)==0x80000055&&word(c,marker+8)==0&&word(c,marker+12)==0x80012340);
    fresh();add();add(5,second);program(c,handler,{0x2402ffff,0x03e00008,0});program(c,second,{0x48000000});program(c,entry+4,{13});mask();fire();finish();
    check("Negative callback return terminates the chain",c.stop==Stop::Break&&session.kernel()->dmac_callbacks()==1&&session.kernel()->dmac_returns()==1);
    fresh();add();add(5,second);program(c,handler,{0x24040005,0x24050002,0x24030013,12,0x24040005,0x3c050010,0x34a500c0,0x2406ffff,0x24030012,12,0x00001025,0x03e00008,0});program(c,second,{0x48000000});program(c,entry+4,{13});mask();fire();finish();
    check("Remove/reallocate during callback cannot revive a stale pending ID",c.stop==Stop::Break&&!session.kernel()->dmac_handler(2)&&session.kernel()->dmac_handler(3)&&session.kernel()->dmac_callbacks()==1);
    fresh();add();program(c,handler,{0x03e00008,0});mask();fire();
    for(unsigned j=1;j<32;++j){c.GPR.r[j].UD[0]=0x1234000000000000ULL+j;c.GPR.r[j].UD[1]=0x5678000000000000ULL+j;}
    c.HI.UD[0]=1;c.HI.UD[1]=2;c.LO.UD[0]=3;c.LO.UD[1]=4;for(unsigned j=0;j<32;++j)c.fpr[j]=0x80000000+j;
    c.sa=77;c.fcr31=0x800000;c.fpu_acc=0x3f800000;c.cp0.status=0x10801;c.cp0.cause=0x12340000;c.cp0.epc=0x1234;c.cp0.error_epc=0x5678;c.cp0.bad_vaddr=0x9abc;
    auto saved=regs(c);c.run(1);
    for(unsigned j=1;j<31;++j)c.GPR.r[j].UD[0]=c.GPR.r[j].UD[1]=0xcccc;
    c.GPR.r[31].UD[1]=0xdddd;c.HI={};c.LO={};for(auto& f:c.fpr)f=0;c.sa=c.fcr31=c.fpu_acc=0;c.cp0.status=0;c.cp0.cause=c.cp0.epc=c.cp0.error_epc=c.cp0.bad_vaddr=0;
    c.GPR.r[2].UD[0]=0;c.run(3);
    check("Protected return restores all128-bit GPR/HI/LO, COP1/SA/CP0 state",regs(c)==saved&&c.pc==entry+4&&c.next_pc==entry+8&&!c.delay_slot&&!c.exception_count&&session.kernel()->dmac_returns()==1);
    fresh();add();program(c,handler,{0x2403005a,12,0x00001025,0x03e00008,0});program(c,second,{0x24020007,0x03e00008,0});service(116,90,second);program(c,entry+4,{13});mask();fire();finish();
    check("Nested guest syscall capsules return to the owning DMAC callback",c.stop==Stop::Break&&session.kernel()->returns()==1&&session.kernel()->dmac_returns()==1&&!session.kernel()->depth());
    fresh();logger();add();mask();service(120);c.write(GifDma::ctrl_address,4,1);
    const auto ins=c.instructions;const std::vector<Sif0Dma::Qword> packet={{(u64(marker+0x100)<<32)|0x70000001u,0},{0x1122334455667788ULL,0x99aabbccddeeff00ULL}};
    ok=c.sif0_dma()->receive(c,packet)&&c.dmac_pending()==0x20&&c.instructions==ins;c.cp0.status=0x10801;c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;finish();
    check("Actual SIF0 packet completion delivers its guest callback after committing data",ok&&c.stop==Stop::Break&&word(c,marker)==1&&word(c,marker+0x100)==0x55667788&&session.kernel()->dmac_interrupts()==1&&c.sif0_dma()->packets()==1&&!c.dmac_pending());
    fresh();logger();add(2);mask(2);c.write(0x200000,8,0x1000000000008001ULL);c.write(0x200008,8,0xe);c.write(0x200010,8,0x3f800000aabbccddULL);c.write(0x200018,8,1);
    c.write(GifDma::madr_address,4,0x200000);c.write(GifDma::qwc_address,4,2);c.write(GifDma::ctrl_address,4,1);ok=c.write(GifDma::chcr_address,4,0x101);c.cp0.status=0x10801;c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;finish();
    check("Actual GIF completion uses the same separate DMAC line",ok&&c.stop==Stop::Break&&word(c,marker)==1&&session.kernel()->dmac_interrupts()==1&&c.gif_dma()->transfers()==1);
    fresh();logger();add();mask();fire(0x24);finish();
    check("Acknowledgement retains another masked channel's completion flag",c.stop==Stop::Break&&c.gif_dma()->status()==0x00200004);
    fresh();logger();add();mask();mask(2);fire(0x24);c.run(1);
    check("Multiple DMAC channels retain native IP1 traps without HLE acknowledgement",c.stop==Stop::Exception&&c.cp0.cause==0x800&&c.gif_dma()->status()==0x00240024&&!session.kernel()->dmac_interrupts());
    fresh();logger();add();mask();fire();c.write(Cpu::intc_mask_address,4,1u<<11);c.request_intc(11);c.cp0.status=0x10c01;c.run(1);
    check("Mixed INTC/DMAC lines retain combined native cause and both pending states",c.stop==Stop::Exception&&c.cp0.cause==0xc00&&c.intc_status()==(1u<<11)&&c.dmac_pending()==0x20&&!session.kernel()->dmac_interrupts());
    fresh();mask();fire();c.run(1);check("Unregistered channel retains a native trap and completion flag",c.stop==Stop::Exception&&c.cp0.cause==0x800&&c.dmac_pending()==0x20&&!session.kernel()->dmac_interrupts());
    fresh();add();mask();fire();program(c,handler,{0x2403007f,12,0x03e00008,0});c.exception_mode=ExceptionMode::Vector;c.run(1);
    check("Vector mode uses native DMAC exception entry",c.exception.dispatched&&c.pc==vector&&c.cp0.cause==0x800&&!session.kernel()->dmac_interrupts()&&c.dmac_pending()==0x20);
    fresh();logger();add();mask();fire();c.write(GifDma::ctrl_address,4,0);c.run(1);
    check("DMAE clear suppresses the line while retaining status and mask",c.stop==Stop::Break&&!c.exception_count&&c.gif_dma()->status()==0x00200020&&!session.kernel()->dmac_interrupts());
    auto native=[&](u32 status=0x10801){c.reset(entry);auto dma=std::make_shared<GifDma>(std::make_shared<DmacRegisters>(true));c.attach_gif_dma(dma);program(c,entry,{13});dma->dmac()->write_control(1);dma->dmac()->write_status(0x00200000);dma->dmac()->complete_sif0();c.cp0.status=status;};
    ok=true;for(u32 status:{0u,1u,0x800u,0x10001u,0x10800u,0x10801u|2,0x10801u|4,0x10401u}){native(status);c.run(1);ok &= c.stop==Stop::Break&&!c.exception_count&&c.dmac_pending()==0x20;}
    native();c.cp0.bad_vaddr=0x12345678;c.run(1);ok &= c.stop==Stop::Exception&&c.instructions==0&&c.cp0.cause==0x800&&c.cp0.epc==entry&&c.cp0.bad_vaddr==0x12345678&&c.exception_count==1&&c.dmac_pending()==0x20;
    check("Native IRQ gates IE/EIE/IM1/EXL/ERL live without fetching/counting",ok);
    native();c.cp0.status|=Cpu::status_bev;c.exception_mode=ExceptionMode::Vector;c.run(1);
    check("Native BEV selects the common boot interrupt vector",c.pc==0xbfc00400u&&c.cp0.cause==0x800&&c.exception.dispatched&&!c.instructions);
    native();c.gif_dma()->dmac()->write_status(0x20);program(c,entry,{0x10000002,0x2408002a,13,13});c.run(1);c.gif_dma()->dmac()->complete_sif0();c.stop=Stop::Running;c.run(1);
    check("Native DMAC entry before a delay slot records branch EPC and BD",c.stop==Stop::Exception&&c.cp0.cause==0x80000800u&&c.cp0.epc==entry&&c.instructions==1&&!c.GPR.r[8].UD[0]);
    native();c.exception_mode=ExceptionMode::Vector;program(c,vector,{0x3c081000,0x3508e010,0x24090020,0xad090000,0x42000018});program(c,entry,{0x2402002a,13});c.run(20);
    check("Native vector acknowledgement and ERET resume the interrupted program",c.stop==Stop::Break&&c.GPR.r[2].UD[0]==42&&c.exception_count==1&&!c.dmac_pending()&&c.cp0.status==0x10801);
    native();program(c,entry,{0x3c081000,0x3508e010,0x24090020,0xad090000,13});c.gif_dma()->dmac()->write_status(0x00200000);c.run(3);c.gif_dma()->dmac()->write_status(0x00200000);c.stop=Stop::Running;c.run(1);
    check("Raw extended-controller run observes newly pending IRQ before the next store",c.stop==Stop::Exception&&c.instructions==3&&c.cp0.epc==entry+12);
    c.attach_gif_dma(std::make_shared<GifDma>());c.reset(entry);program(c,entry,{13});c.cp0.status=0x10801;c.gif_dma()->dmac()->complete_gif();c.run(1);
    check("Legacy GIF-only attachments retain their old non-IRQ profile",c.stop==Stop::Break&&!c.exception_count&&!c.dmac_pending());
    fresh();logger();add();mask();fire();c.run(1);program(c,handler,{12});c.GPR.r[3].UD[0]=0xffff;c.run(1);const auto stopped=state(c);c.pc=BootstrapKernel::interrupt_return_pc;c.next_pc=c.pc+4;c.stop=Stop::Running;c.run(1);
    check("A callback exception prevents protected return from hiding its fault",c.stop==Stop::Exception&&c.exception_count==2&&session.kernel()->dmac_returns()==0&&session.kernel()->dmac_active()&&stopped!=state(c));
    fresh();add();mask();auto old=session.kernel();auto device=c.gif_dma();before=table(*old);
    ok=!session.load_file("",ExceptionMode::Stop,error,true)&&session.kernel()==old&&table(*old)==before&&c.gif_dma()==device;
    ok &= fresh()&&session.kernel()!=old&&!session.kernel()->dmac_size()&&!c.gif_dma()->status();
    check("Rejected reload preserves queue; accepted reload creates fresh DMAC process state",ok&&old->dmac_size()==1);
    fresh();program(c,marker+0x80,{0,1,0,0,0,0});service(64,marker+0x80);program(c,0x400000,{0,second,0x500000,0x1000,0x200000,0,0,0,0});service(32,0x400000);service(41,1,1);
    program(c,second,{0x00808025,0x24040001,0x24030044,12,0xae020000,0x03e00008,0});program(c,entry+4,{13});service(34,2,marker+0x100);finish();ok=session.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Waiting;
    program(c,handler,{0x24040001,0x2403ffbd,12,0x00001025,0x03e00008,0});add();mask();
    program(c,entry+4,{0x10000002,0x2408002a,0x24080007,13});c.pc=entry+4;c.next_pc=entry+8;c.stop=Stop::Running;c.run(1);c.attach_timers({});c.write(GifDma::ctrl_address,4,1);c.gif_dma()->dmac()->complete_sif0();c.cp0.status=0x10801;c.stop=Stop::Running;c.run(1);c.run(3);
    ok &= session.kernel()->dmac_active()&&session.kernel()->current_thread()==1&&session.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Ready;c.run(4);
    ok &= !session.kernel()->dmac_active()&&session.kernel()->current_thread()==1&&c.pc==entry+8&&c.next_pc==entry+16&&c.delay_slot;c.run(1);finish();
    check("DMAC semaphore wake defers switching until exact interrupted slot completes without timers",ok&&c.stop==Stop::Break&&c.GPR.r[8].UD[0]==42&&word(c,marker+0x100)==1&&session.kernel()->current_thread()==1&&session.kernel()->dmac_returns()==1);
    auto run=[&](u64 chunk,bool step){fresh();logger();add(5,handler,0xffffffffu,0x55);mask();fire();if(step){while(c.step()){}}else finish();(void)chunk;return state(c);};
    auto expected=run(100,false);ok=c.stop==Stop::Break&&word(c,marker)==1;
    for(u64 chunk:{1u,2u,3u,7u}){fresh();logger();add(5,handler,0xffffffffu,0x55);mask();fire();for(unsigned tries=0;tries<1000&&(c.stop==Stop::Running||c.stop==Stop::Budget);++tries)c.run(chunk);ok &= state(c)==expected;}
    check("Whole run, small budgets and step agree across DMAC entry/return",ok&&run(1,true)==expected);
    std::printf("DMAC INTERRUPTS %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/iop.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include <fstream>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,data=0x200000,handler=entry+0x80,table=0x300000,stack=0x400000;
constexpr u32 aliases[]={0,0x20000000,0x30000000,0x80000000,0xa0000000};
void put16(std::vector<u8>& b,unsigned at,u32 v){b[at]=u8(v);b[at+1]=u8(v>>8);}
void put32(std::vector<u8>& b,unsigned at,u32 v){for(unsigned n=0;n<4;++n)b[at+n]=u8(v>>(n*8));}
std::vector<u8> image(u32 code_alias=0,u32 data_alias=0,u32 entry_alias=0){
    std::vector<u8> b(0x400);b[0]=0x7f;b[1]='E';b[2]='L';b[3]='F';b[4]=b[5]=b[6]=1;
    put16(b,16,2);put16(b,18,8);put32(b,20,1);put32(b,24,entry|entry_alias);put32(b,28,52);put32(b,36,0x1001);put16(b,40,52);put16(b,42,32);put16(b,44,2);
    const u32 code[]={1,0x100,entry|code_alias,0,0x100,0x100,5,0x100};
    const u32 bytes[]={1,0x300,data|data_alias,0,16,0x4000,6,0x100};
    for(unsigned n=0;n<8;++n){put32(b,52+n*4,code[n]);put32(b,84+n*4,bytes[n]);}
    put32(b,0x100,0x24021234);put32(b,0x104,13);put32(b,0x300,0x89abcdef);return b;
}
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 op:words){c.write(at,4,op);at+=4;}}
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
std::vector<u64> state(const Cpu& c){
    std::vector<u64> r={c.pc,c.next_pc,c.instructions,u64(c.stop),c.fault_pc,c.fault_address,c.exception_count,c.cp0.status,c.cp0.cause,c.cp0.epc};
    for(auto g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(u32 at:{entry,data,stack,Cpu::scratch_base}){u64 v=0;c.read(at,8,v);r.push_back(v);}return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;if(!c.ready())return 2;unsigned total=0,passed=0;std::string error;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s RAM ALIAS %02u %s\n",ok?"PASS":"FAIL",total,name);};
    bool ok=true;
    for(u32 alias:aliases)for(u32 offset:{0u,1u,0x1000u,Cpu::ram_size-16,Cpu::ram_size-1}){
        ok &= c.main_ram_mapped(alias+offset,1)&&c.mapped(alias+offset,1)&&c.writable_mapped(alias+offset,1);
        for(unsigned bytes:{1u,2u,4u,8u,16u})ok &= c.main_ram_mapped(alias+offset,bytes)==(bytes<=Cpu::ram_size-offset);
    }
    check("All five views cover exactly the same32 MiB and reject crossing spans",ok);
    ok=true;
    for(u32 address:{0x02000000u,0x1fffffffu,0x22000000u,0x2fffffffu,0x32000000u,0x3fffffffu,0x40000000u,0xffffffffu}){
        u64 v=0x11223344;ok &= !c.main_ram_mapped(address,1)&&!c.read(address,1,v)&&v==0x11223344&&!c.write(address,1,0);
    }
    for(u32 alias:{0x20000000u,0x30000000u}){ok &= !c.main_ram_mapped(alias+Cpu::ram_size-1,2)&&!c.zero_ram(alias+Cpu::ram_size-1,2);}
    check("Window edges and other virtual regions are not blanket-masked into RAM",ok);
    ok=true;
    for(u32 writer:aliases)for(unsigned bytes:{1u,2u,4u,8u}){
        const u64 value=0xfedcba9876543210ULL,mask=bytes==8?~u64(0):(u64(1)<<(8*bytes))-1;
        ok &= c.write((data+32)|writer,bytes,value);
        for(u32 reader:aliases){u64 v=0;ok &= c.read((data+32)|reader,bytes,v)&&v==(value&mask);}
    }
    check("Byte/half/word/dword writes are immediately coherent across every view",ok);
    const u8 bytes[]={0x80,0xff,0x12,0x34,0x56,0x78,0x9a,0xbc};ok=c.copy_to_ram(data|0x20000000u,bytes,sizeof(bytes));
    ok &= c.zero_ram((data+2)|0x30000000u,3)&&word(c,data)==0x0000ff80&&word(c,data+4)==0xbc9a7800;
    check("Bulk copy and zero operate on the same backing without private shadow buffers",ok);
    auto execute=[&](u32 alias,unsigned op,unsigned offset){
        c.reset();program(c,entry,{(op<<26)|(8<<21)|(9<<16)|offset,13});
        for(unsigned n=0;n<64;++n)c.write(data+n,1,u8(0x83+n*37));
        c.GPR.r[8].UD[0]=data|alias;c.GPR.r[9].UD[0]=0x8877665544332211ULL;c.GPR.r[9].UD[1]=0xffeeddccbbaa9988ULL;c.fpr[9]=0xdeadbeef;c.run(2);
        std::vector<u64> r={u64(c.stop),c.instructions,c.exception_count,c.GPR.r[9].UD[0],c.GPR.r[9].UD[1],c.fpr[9]};
        for(unsigned n=0;n<64;n+=8){u64 v=0;c.read(data+n,8,v);r.push_back(v);}return r;
    };
    ok=true;
    for(unsigned op:{0x20u,0x24u,0x21u,0x25u,0x23u,0x27u,0x37u,0x28u,0x29u,0x2bu,0x3fu,0x31u,0x39u}){
        const auto expected=execute(0,op,8);for(u32 alias:{0x20000000u,0x30000000u})ok &= execute(alias,op,8)==expected&&c.stop==Stop::Break;
    }
    check("Decoded scalar signed/unsigned and raw COP1 loads/stores match physical accesses",ok);
    ok=true;for(unsigned op:{0x22u,0x26u,0x2au,0x2eu,0x1au,0x1bu,0x2cu,0x2du})for(unsigned offset=0;offset<8;++offset){
        const auto expected=execute(0,op,offset);for(u32 alias:{0x20000000u,0x30000000u})ok &= execute(alias,op,offset)==expected&&c.stop==Stop::Break;
    }
    check("All unaligned merge lanes preserve existing32/64-bit load/store rules",ok);
    ok=true;for(unsigned op:{0x1eu,0x1fu})for(unsigned offset=0;offset<16;++offset){const auto expected=execute(0,op,offset);for(u32 alias:{0x20000000u,0x30000000u})ok &= execute(alias,op,offset)==expected&&c.stop==Stop::Break;}
    check("LQ/SQ retain both128-bit lanes and EE align-down semantics",ok);
    ok=true;for(u32 alias:aliases){c.reset(entry|alias);program(c,entry,{0x24021234,13});u32 op=0;ok &= c.instruction_word(entry|alias,op)&&op==0x24021234;c.run(2);
        ok &= c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1234&&c.fault_pc==((entry+4)|alias)&&c.pc==((entry+8)|alias);
    }
    check("Instruction observer and execution fetch coherently through each alias",ok);
    ok=true;for(u32 alias:{0x20000000u,0x30000000u}){
        c.reset(entry|alias);program(c,entry,{0xad090010,0x10000002,0,0,0x24020055,13});c.GPR.r[8].UD[0]=entry;c.GPR.r[9].UD[0]=0x24025678;c.run(10);
        ok &= c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x5678&&c.instructions==5;
    }
    check("Guest-modified instructions are fetched after a cross-view store and branch slot",ok);
    ok=true;for(u32 alias:{0x20000000u,0x30000000u})for(bool delay:{false,true}){
        c.reset();program(c,entry,delay?std::vector<u32>{0x10000001,0x8d090001,13}:std::vector<u32>{0x8d090001,13});c.GPR.r[8].UD[0]=data|alias;c.run(3);
        ok &= c.stop==Stop::AddressError&&c.cp0.bad_vaddr==((data|alias)+1)&&c.cp0.epc==entry&&c.cp0.cause==(delay?0x80000010u:0x10u);
    }
    check("Misalignment keeps the original virtual BadVAddr and EPC/BD provenance",ok);
    c.reset();auto bridge=std::make_shared<SifRegisters>();auto timer=std::make_shared<EeTimers>();auto gif=std::make_shared<GifDma>();c.attach_sif(bridge);c.attach_timers(timer);c.attach_gif_dma(gif);
    c.request_intc(3);c.write(Cpu::intc_mask_address,4,8);bridge->write_ee(SifRegisters::ee_base+0x40,4,SifRegisters::request_iop);ok=true;
    for(u32 address:{0x2000f000u,0x3000f010u,0x3000f240u,0x3000a000u,0x30000010u}){ok &= c.write(address,4,0xdeadbeef)&&word(c,address&0x01ffffffu)==0xdeadbeef;}
    check("Register-shaped addresses inside RAM windows never acknowledge IRQs or touch MMIO",ok&&c.intc_status()==8&&c.intc_mask()==8&&bridge->iop_request_pending()&&!gif->transfers()&&!gif->chcr()&&!timer->reads()&&!timer->writes());
    c.attach_timers({});c.attach_gif_dma({});c.attach_sif({});std::vector<u8> rom(Cpu::rom_size,0x5a);c.load_rom(rom.data(),rom.size());u64 v=0;ok=c.read(Cpu::rom_base,4,v)&&v==0x5a5a5a5a;
    for(u32 address:{0x2fc00000u,0x3fc00000u,0x2fff0000u,0x3fff0000u})ok &= !c.mapped(address,4)&&!c.read(address,4,v)&&!c.write(address,4,0);
    check("Selected RAM aliases do not create ROM, scratch or HLE gate mirrors",ok);
    ok=true;for(u32 ca:aliases)for(u32 da:aliases){ElfImage loaded;auto b=image(ca,da,ca);ok &= load_elf(c,b,error,&loaded)&&loaded.end==data+0x4000&&loaded.ranges.size()==2&&loaded.ranges[0].begin==entry&&loaded.ranges[1].begin==data&&word(c,data)==0x89abcdef;c.run(2);ok &= c.stop==Stop::Break&&c.GPR.r[2].UD[0]==0x1234;}
    check("ELF code/data aliases retain physical image metadata and executable entry resolution",ok);
    ok=true;for(u32 ca:aliases)for(u32 ea:aliases){auto b=image(ca,0,ea);ok &= load_elf(c,b,error);c.run(2);ok &= c.stop==Stop::Break&&c.fault_pc==((entry+4)|ea);}
    check("ELF entry and PT_LOAD may use different views of the same file-backed instruction",ok);
    c.reset();c.GPR.r[7].UD[0]=0xfedcba9876543210ULL;c.write(data,4,0x12345678);const auto before=state(c);ok=true;
    for(u32 ca:aliases)for(u32 da:aliases){auto b=image(ca,da,ca);put32(b,84+8,(entry+0x80)|da);put32(b,84+28,16);ok &= !load_elf(c,b,error)&&state(c)==before;}
    check("ELF overlap checks reject all25 alias pairs transactionally",ok);
    for(u32 alias:{0x20000000u,0x30000000u}){auto b=image();put32(b,84+8,(Cpu::ram_size-16)|alias);put32(b,84+28,16);ok &= !load_elf(c,b,error)&&state(c)==before;}
    check("Aliased PT_LOAD spans cannot cross a backing boundary",ok);
    const auto own=image();{std::ofstream f(argv[1],std::ios::binary);f.write(reinterpret_cast<const char*>(own.data()),own.size());if(!f)return 2;}
    GraphicsElfSession session(c);
    auto service=[&](u32 id,u32 a=0,u32 b=0){program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.delay_slot=false;c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=a;c.GPR.r[5].UD[0]=b;return c.run(1)==Stop::Budget;};
    auto root=[&](u32 alias){if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;c.GPR.r[6].UD[0]=0x20000;c.GPR.r[7].UD[0]=(data+16)|alias;c.GPR.r[8].UD[0]=handler|alias;return service(60,data,0xffffffffu)&&session.kernel()->root().active;};
    ok=true;for(u32 alias:{0x20000000u,0x30000000u}){ok &= root(alias)&&session.kernel()->root().args==((data+16)|alias)&&word(c,(data+16)|alias)==0;program(c,handler,{0x24025678,0x03e00008,0});service(116,90,handler|alias);service(90);c.run(4);ok &= c.GPR.r[2].UD[0]==0x5678&&session.kernel()->returns()==1&&!c.exception_count;}
    check("Root argument BSS and registered guest callbacks resolve selected RAM aliases",ok);
    auto create=[&](u32 alias,u32 stack_address,u32 descriptor=table){program(c,descriptor,{0,handler|alias,stack_address,0x400,data,1,0,0,0});service(32,descriptor);return c.GPR.r[2].UD[0];};
    ok=true;for(u32 alias:{0x20000000u,0x30000000u}){root(alias);const auto k=session.kernel();
        ok &= create(alias,(data+16)|alias)==~u64(0)&&!k->thread(2);
        ok &= create(alias,k->root().stack_base|alias)==~u64(0)&&!k->thread(2);
        ok &= create(alias,entry|alias)==~u64(0)&&!k->thread(2);
        ok &= create(alias,stack|alias)==2&&create(alias,(stack+0x200)|(alias^0x10000000u))==~u64(0)&&!k->thread(3);
        ok &= create(alias,(stack+0x1000)|alias,(stack+0x1000)|(alias^0x10000000u))==~u64(0)&&!k->thread(3);
    }
    check("Thread stack/code/descriptor/root-argument overlap guards use shared physical spans",ok);
    root(0);ok=create(0x20000000u,stack|0x30000000u,table|0x20000000u)==2;program(c,handler,{0x24021234,0x03e00008,0});service(41,1,2);program(c,entry+4,{13});service(34,2);c.run(20);
    check("An aliased child entry and stack execute, return through the gate and resume root",ok&&c.stop==Stop::Break&&session.kernel()->thread(2)->state==BootstrapKernel::ThreadState::Dormant&&session.kernel()->current_thread()==1&&!c.exception_count);
    root(0);const auto sender=c.sif1_dma();IopCpu i;i.attach_sif(c.sif());i.attach_sif1_dma(sender);ok=true;
    for(u32 alias:{0x20000000u,0x30000000u}){program(c,table,{data|alias,0x18000,17,0x44});for(unsigned n=0;n<32;++n)c.write((data+n)|alias,1,u8(n*37));u32 id=0;Sif1Dma::Receipt receipt;
        ok &= sender->submit(c,table|alias,1,id)&&sender->receive(c,i,receipt)&&receipt.id==id;
        for(unsigned n=0;n<32;++n){u32 byte=0;ok &= i.read(0x18000+n,1,byte)&&byte==u8(n*37);}
    }
    check("SIF HLE source/table pointers can use either new CPU RAM view",ok);
    root(0);const auto d=session.dma();ok=true;for(u32 alias:{0x20000000u,0x30000000u}){
        ok &= !c.write(GifDma::madr_address,4,table|alias)&&!c.write(GifDma::tadr_address,4,table|alias)&&!c.write(Sif0Dma::madr_address,4,data|alias)&&!d->madr()&&!d->tadr()&&!c.sif0_dma()->madr();
    }
    c.write(table|0x20000000u,8,0x1000000000008001ULL);c.write((table+8)|0x20000000u,8,0xe);c.write((table+16)|0x30000000u,8,0x3f80000089abcdefULL);c.write((table+24)|0x30000000u,8,1);
    ok &= c.write(GifDma::madr_address,4,table)&&c.write(GifDma::qwc_address,4,2)&&c.write(GifDma::ctrl_address,4,1)&&c.write(GifDma::chcr_address,4,0x101);
    check("Hardware DMA fields stay physical while DMA sees bytes stored through CPU aliases",ok&&d->transfers()==1&&session.gs()->registers()[1]==0x3f80000089abcdefULL);
    u32 instruction=0;ok=c.instruction_word(0xbfff0000u,instruction)&&instruction==BootstrapKernel::return_opcode;
    ok &= !c.instruction_word(0x3fff0000u,instruction)&&!c.instruction_word(0x2fff0000u,instruction);
    check("An active HLE process keeps immutable gates outside the new RAM windows",ok);
    ok=true;for(u32 alias:{0x20000000u,0x30000000u}){u32 value=0x1234;ok &= !i.main_ram_mapped(alias+0x18000,4)&&!i.read(alias+0x18000,4,value)&&value==0x1234&&!i.write(alias+0x18000,4,0);}
    check("EE SDK aliases do not change IOP memory translation",ok);
    auto run=[&](u64 budget,bool step){root(0);program(c,entry,{0x3c082020,0x24091234,0xad090000,0x3c083020,0x8d0a0000,0x10000001,0x25080004,13});c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);
        auto r=state(c);r.push_back(c.timers()->cycles());return r;
    };
    const auto final=run(100,false);ok=c.stop==Stop::Break&&c.GPR.r[10].UD[0]==0x1234;
    for(u64 budget:{1u,2u,3u,7u})ok &= run(budget,false)==final;
    check("Step, clocked run and split budgets agree across new-view stores and loads",ok&&run(1,true)==final);
    std::remove(argv[1]);std::printf("EE RAM ALIASES %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

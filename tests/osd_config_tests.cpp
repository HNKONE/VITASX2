// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000,buffer=0x300000,output=buffer+0x200,handler=entry+0x100;
u32 word(const Cpu& c,u32 at){u64 v=0;c.read(at,4,v);return u32(v);}
void program(Cpu& c,u32 at,const std::vector<u32>& words){for(u32 w:words){c.write(at,4,w);at+=4;}}
std::vector<u64> registers(const Cpu& c){
    std::vector<u64> r;for(const auto& g:c.GPR.r){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(auto g:{c.HI,c.LO}){r.push_back(g.UD[0]);r.push_back(g.UD[1]);}
    for(u32 f:c.fpr)r.push_back(f);
    for(u32 x:{c.sa,c.fcr31,c.fpu_acc,c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.cp0_config()})r.push_back(x);
    return r;
}
std::vector<u64> state(const Cpu& c){
    const auto k=c.bootstrap();std::vector<u64> r{k->osd_config(),k->osd_reads(),k->osd_writes(),k->osd_extended_reads(),k->osd_extended_writes(),k->handled_calls(),k->last_service(),k->last_pc()};
    for(auto b:k->osd_extended())r.push_back(b);
    for(u32 at:{buffer,output,Cpu::ram_size-128})for(unsigned n=0;n<128;++n){u64 v=0;c.read(at+n,1,v);r.push_back(v);}
    auto g=registers(c);r.insert(r.end(),g.begin(),g.end());return r;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Cpu c;GraphicsElfSession session(c);std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s OSD %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto service=[&](u32 id,u32 address,u32 size=0,u32 offset=0){
        program(c,entry,{12});c.pc=entry;c.next_pc=entry+4;c.delay_slot=false;c.stop=Stop::Running;
        c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=address;c.GPR.r[5].UD[0]=size;c.GPR.r[6].UD[0]=offset;return c.run(1)==Stop::Budget;
    };
    auto fresh=[&](bool root=true){
        if(!session.load_file(argv[1],ExceptionMode::Stop,error,true))return false;
        if(!root)return true;
        u32 args=0;for(const auto& r:session.kernel()->image().ranges)if((r.flags&2)&&r.end-r.files_end>=328){args=(r.files_end+3)&~3u;break;}
        c.GPR.r[7].UD[0]=args;c.GPR.r[8].UD[0]=handler;
        return args&&service(60,0x200000,0xffffffffu,0x20000);
    };
    auto bytes=[&](u32 at,unsigned count){std::vector<u8> r;for(unsigned n=0;n<count;++n){u64 v=0;c.read(at+n,1,v);r.push_back(u8(v));}return r;};
    fresh();auto k=session.kernel();
    check("New process has explicit OSD2 defaults and zero extended bank",k->osd_config()==0x12018&&k->osd_reads()==0&&k->osd_writes()==0&&k->osd_extended_reads()==0&&k->osd_extended_writes()==0&&k->osd_extended()==std::array<u8,128>{});
    c.write(buffer-4,4,0xabcdef01);c.write(buffer+4,4,0x87654321);
    check("Basic get writes exactly four little-endian bytes",service(75,buffer)&&word(c,buffer)==0x12018&&word(c,buffer-4)==0xabcdef01&&word(c,buffer+4)==0x87654321&&bytes(buffer,4)==std::vector<u8>({0x18,0x20,1,0}));
    bool ok=true;for(u32 value:{0u,0xffffffffu,0x89abcdefu,0xa5a55a5au}){
        c.write(buffer,4,value);ok &= service(74,buffer)&&service(75,output)&&word(c,output)==value&&k->osd_config()==value;
    }
    check("All fields including signed timezone/version bits round trip",ok&&k->osd_writes()==4&&k->osd_reads()==5);
    // Equivalent to the SDK's original PatchIsNeeded probe, with its initial word restored.
    c.write(buffer,4,0x81234567);service(74,buffer);service(75,output);u32 original=word(c,output);
    c.write(output,4,(original&~0xe000u)|0x2000);service(74,output);service(75,output+4);service(74,buffer);
    check("SDK OSD version probe observes retained bit and restores original",(word(c,output+4)&0xe000)==0x2000&&k->osd_config()==original);
    c.write(buffer,4,0x76543210);ok=service(74,buffer|0x80000000u)&&service(75,output|0xa0000000u);
    check("Basic API shares physical RAM across KSEG aliases",ok&&word(c,output)==0x76543210);
    c.write(Cpu::ram_size-4,4,0x11223344);ok=service(74,Cpu::ram_size-4)&&service(75,(Cpu::ram_size-4)|0xa0000000u);
    check("Last complete RAM word is valid",ok&&k->osd_config()==0x11223344);
    for(unsigned n=0;n<32;++n){c.GPR.r[n].UD[0]=0x1234567800000000ULL+n;c.GPR.r[n].UD[1]=0x8877665500000000ULL+n;}
    c.GPR.r[0]={};c.write(buffer,4,0x10203040);
    c.GPR.r[3].UD[0]=74;c.GPR.r[4].UD[0]=buffer;c.GPR.r[5].UD[0]=0;c.GPR.r[6].UD[0]=0;auto before=registers(c);
    ok=service(74,buffer)&&before==registers(c);c.GPR.r[3].UD[0]=75;before=registers(c);
    check("Void basic calls preserve all 128-bit registers and CPU control",ok&&service(75,buffer)&&before==registers(c));
    fresh();for(unsigned n=0;n<128;++n)c.write(buffer+n,1,u8(n*37+11));
    auto pattern=bytes(buffer,128);ok=service(110,buffer,128)&&service(111,output,128);
    check("Extended bank copies all 128 independent byte values",ok&&bytes(output,128)==pattern&&k!=session.kernel()&&session.kernel()->osd_extended_reads()==1&&session.kernel()->osd_extended_writes()==1);
    k=session.kernel();c.write(buffer+1,4,0x1234fedc);ok=service(110,buffer+1,4,63)&&service(111,output+1,4,63);
    check("Extended byte buffers allow unaligned address and offset",ok&&word(c,output+1)==0x1234fedc&&k->osd_extended()[62]==pattern[62]&&k->osd_extended()[67]==pattern[67]);
    c.write(Cpu::ram_size-1,1,0xb7);c.write(output,4,0x11111111);
    ok=service(110,Cpu::ram_size-1,0x7fffffff,127)&&service(111,output,0x7fffffff,127);
    check("Tail clipping preflights effective bytes and preserves surrounding RAM",ok&&word(c,output)==0x111111b7&&k->osd_extended()[127]==0xb7);
    ok=service(110,(Cpu::ram_size-1)|0xa0000000u,1,0)&&service(111,output|0x80000000u,1,0);
    check("Extended API supports RAM aliases and final byte",ok&&(word(c,output)&255)==0xb7);
    auto bank=k->osd_extended();ok=true;
    for(u32 offset:{0u,127u,128u,129u,0x7fffffffu})ok &= service(110,0,0,offset)&&service(111,0xffffffffu,0,offset);
    for(u32 offset:{128u,129u,0x7fffffffu})ok &= service(110,0xffffffffu,0x7fffffff,offset)&&service(111,0,0x7fffffff,offset);
    check("Zero and beyond-bank transfers access no guest bytes",ok&&k->osd_extended()==bank);
    c.GPR.r[2].UD[0]=0x123456789abcdef0ULL;c.GPR.r[2].UD[1]=0xfedcba9876543210ULL;
    ok=service(110,buffer,4)&&c.GPR.r[2].UD[0]==0x123456789abcdef0ULL;
    check("Extended set is void; get returns selected system-config result zero",ok&&service(111,output,4)&&c.GPR.r[2].UD[0]==0&&c.GPR.r[2].UD[1]==0xfedcba9876543210ULL);
    auto reject=[&](u32 id,u32 address,u32 size=0,u32 offset=0,bool root=true){
        if(!fresh(root))return false;
        c.GPR.r[3].UD[0]=id;c.GPR.r[4].UD[0]=address;c.GPR.r[5].UD[0]=size;c.GPR.r[6].UD[0]=offset;c.code=12;
        const auto saved=state(c);if(k=session.kernel();k->call(c,entry,false)||state(c)!=saved)return false;
        return !service(id,address,size,offset)&&c.stop==Stop::Exception&&c.cp0.cause==0x20&&c.cp0.epc==entry&&c.exception_count==1&&!k->osd_reads()&&!k->osd_writes()&&!k->osd_extended_reads()&&!k->osd_extended_writes();
    };
    ok=true;for(u32 id:{74u,75u})for(u32 address:{0u,1u,buffer+1,buffer+2,Cpu::ram_size-3,Cpu::ram_size,0xfffffffcu,0x10000000u,0x70000000u,Cpu::rom_base})ok &= reject(id,address);
    check("Invalid basic pointers reject transactionally with native syscall exception",ok);
    ok=true;for(u32 id:{110u,111u})for(u32 address:{0u,Cpu::ram_size-1,Cpu::ram_size,0x10000000u,0x70000000u,0xfffffff0u})ok &= reject(id,address,128);
    check("Extended range faults cannot copy a prefix or change the bank",ok);
    ok=true;for(u32 id:{110u,111u})for(u32 value:{0x80000000u,0xffffffffu})ok &= reject(id,buffer,value,0)&&reject(id,buffer,0,value);
    check("Negative sizes/offsets reject even for empty transfers",ok);
    ok=true;for(u32 id:{74u,75u,110u,111u})ok &= reject(id,buffer,4,0,false);
    check("All OSD services require an established bootstrap root",ok);
    ok=true;for(u32 id:{u32(-74),u32(-75),u32(-110),u32(-111),0x14au,0x16fu})ok &= reject(id,buffer,4);
    check("Unsupported IDs cannot alias the selected OSD services",ok);
    fresh();k=session.kernel();program(c,entry,{0x10000001,12,13});c.GPR.r[3].UD[0]=75;c.GPR.r[4].UD[0]=buffer;c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;c.run(3);
    check("Delay-slot request preserves BD/EPC without OSD effects",c.stop==Stop::Exception&&c.cp0.cause==0x80000020&&c.cp0.epc==entry&&!k->osd_reads());
    ok=true;for(u32 status:{Cpu::status_exl,Cpu::status_erl}){fresh();k=session.kernel();c.cp0.status=status;ok &= !service(75,buffer)&&!k->osd_reads();}
    check("EXL/ERL keep normal CPU exception handling",ok);
    fresh();k=session.kernel();program(c,handler,{0x24021234,0x03e00008,0});service(116,75,handler);auto reads=k->osd_reads();service(75,0);c.run(4);
    check("Registered guest handler overrides native OSD before pointer validation",c.stop==Stop::Budget&&c.GPR.r[2].UD[0]==0x1234&&k->osd_reads()==reads&&k->returns()==1);
    fresh();k=session.kernel();c.write(buffer,4,0x7654abcd);
    program(c,handler,{0x3c040030,0x2403004a,12,0x03e00008,0});
    service(116,8,handler);service(8,0);c.run(6);
    check("Ordinary syscall capsule can update the shared process OSD bank",c.stop==Stop::Budget&&k->osd_config()==0x7654abcd&&k->osd_writes()==1&&k->depth()==0&&k->returns()==1);
    fresh();k=session.kernel();program(c,handler,{0x3c040030,0x2403004b,12,0x03e00008,0});
    c.GPR.r[7].UD[0]=0;service(16,11,handler,0xffffffffu);service(20,11);c.request_intc(11);
    c.cp0.status=0x10401;c.stop=Stop::Running;c.pc=entry+0x80;c.next_pc=c.pc+4;c.run(4);
    check("Interrupt callback cannot invoke a non-interrupt OSD service",c.stop==Stop::Exception&&c.cp0.epc==handler+8&&!k->osd_reads()&&k->interrupt_active());
    fresh();k=session.kernel();c.write(buffer,4,0xabcdef01);service(74,buffer);service(110,buffer,4);
    auto held=k;auto saved=state(c);
    check("Rejected reload preserves existing OSD state",!session.load_file("",ExceptionMode::Stop,error,true)&&session.kernel()==held&&state(c)==saved);
    check("Accepted reload creates independent defaults",fresh()&&session.kernel()!=held&&session.kernel()->osd_config()==0x12018&&session.kernel()->osd_extended()==std::array<u8,128>{}&&held->osd_config()==0xabcdef01);
    c.reset();check("Reset detaches OSD with its owning process",!c.bootstrap()&&held->osd_config()==0xabcdef01);
    session.load_file(argv[1],ExceptionMode::Stop,error);ok=!service(75,buffer)&&!c.bootstrap()&&c.cp0.cause==0x20;
    check("Raw ELF mode keeps the original syscall exception",ok);
    // Actual guest instructions cross all four service boundaries. Observe a
    // loaded value, a clipped byte and retained return lanes across run budgets.
    auto run=[&](u64 budget,bool step){
        fresh();c.write(buffer,4,0x89abcdef);program(c,entry,{0x3c040030,0x2403004a,12,0x24840200,0x2403004b,12,0x8c890000,0x24050004,0x2406007e,0x2403006e,12,0x24840004,0x2403006f,12,0x948a0000,13});
        c.pc=entry;c.next_pc=entry+4;c.stop=Stop::Running;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);
        auto r=state(c);for(u64 v:{u64(c.stop),c.instructions,u64(c.pc),u64(c.next_pc)})r.push_back(v);return r;
    };
    auto expected=run(100,false);ok=c.stop==Stop::Break&&c.GPR.r[9].UD[0]==0xffffffff89abcdefULL&&c.GPR.r[10].UD[0]==0xcdef;
    for(u64 budget:{1u,2u,3u,7u})ok &= run(budget,false)==expected;
    check("Executed guest values and effects agree across step and run budgets",ok&&run(1,true)==expected);
    std::printf("OSD CONFIG %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

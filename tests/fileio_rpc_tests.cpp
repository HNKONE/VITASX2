// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/iop_rpc_peer.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/qualification.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstdio>
#include <cstring>
using namespace vitasx2;
namespace {
u32 word(const IopCpu& i,u32 a){u32 v=0;i.read(a,4,v);return v;}
u32 word(const Cpu& c,u32 a){u64 v=0;c.read(a,4,v);return u32(v);}
int unit(){
    IopCpu i;auto bridge=std::make_shared<SifRegisters>();unsigned total=0,passed=0;
    auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s IOP FILEIO %02u %s\n",ok?"PASS":"FAIL",total,name);};
    auto memory=[&](u32 at,unsigned bytes){std::vector<u32> out;for(unsigned n=0;n<bytes;n+=4)out.push_back(word(i,at+n));return out;};
    auto request=[&](const std::vector<u32>& p){for(unsigned n=0;n<p.size();++n)i.write(iop_rpc::request+n*4,4,p[n]);};
    auto fresh=[&](){i.reset();i.attach_sif(bridge);if(!iop_rpc::install(i,iop_rpc::Mode::EmptyRomFileIo)||!iop_rpc::resume(i))return false;request({20,0,0x80000002,0,0x20125200});if(!iop_rpc::resume(i))return false;request({16,0,0x80000002,1});if(!iop_rpc::resume(i))return false;request({64,0,0x80000009,0,5,0x20123f00,2,0x125b40,0x80000001});return iop_rpc::resume(i)&&!i.r[2]&&word(i,iop_rpc::state+4)==3;};
    auto args=[&](const std::string& name="rom0:MISSING",u32 mode=1){for(unsigned n=0;n<272;++n)i.write(iop_rpc::arguments+n,1,0xa5);i.write(iop_rpc::arguments,4,mode);for(unsigned n=0;n<=name.size();++n)i.write(iop_rpc::arguments+4+n,1,n==name.size()?0:u8(name[n]));};
    auto call=[&](u32 fn,u32 bytes,u32 result=0x125340){return std::vector<u32>{(bytes<<8)|64,iop_rpc::arguments,0x8000000a,0,5,0x20123f00,3,0x125b40,fn,bytes,result,4,1,iop_rpc::server,0,0};};
    auto invoke=[&](const std::vector<u32>& p){request(p);return iop_rpc::resume(i)&&i.r[2]==0;};
    auto rejected=[&](const std::vector<u32>& p){const auto reply=memory(iop_rpc::reply,176),state=memory(iop_rpc::state,32),server=memory(iop_rpc::server,16);request(p);return iop_rpc::resume(i)&&i.r[2]==0xffffffff&&!i.exception_count&&memory(iop_rpc::reply,176)==reply&&memory(iop_rpc::state,32)==state&&memory(iop_rpc::server,16)==server;};
    check("Fresh decoded peer posts real SIF mailbox and binds the empty endpoint",fresh()&&bridge->smcom()==iop_rpc::request&&bridge->smflg()==0x20000&&word(i,iop_rpc::server)==0x80000001&&word(i,iop_rpc::server+8)==iop_rpc::arguments&&word(i,iop_rpc::reply+52)==iop_rpc::server&&word(i,iop_rpc::reply+56)==iop_rpc::arguments&&!word(i,iop_rpc::state+8));
    std::vector<Sif0Dma::Qword> out;
    check("Bound server reply is observable without fabricating payload",iop_rpc::read_reply(i,5,out)&&out.size()==5&&u32(out[3].low>>32)==iop_rpc::server&&u32(out[3].high)==iop_rpc::arguments);
    const u32 parked_pc=i.pc;const u64 parked_count=i.instructions;
    check("Zero resume budget preserves the completed yield and reply",!iop_rpc::resume(i,0)&&i.stop==Stop::Break&&i.pc==parked_pc&&i.instructions==parked_count&&iop_rpc::read_reply(i,5,out));
    args();check("Readonly missing rom0 file returns ENOENT through result plus END",invoke(call(0,272))&&word(i,iop_rpc::reply+16)==u32(-2)&&word(i,iop_rpc::reply)==0x10000001&&word(i,iop_rpc::reply+4)==0x125340&&word(i,iop_rpc::reply+32)==0x70000004&&word(i,iop_rpc::reply+48)==0x440&&word(i,iop_rpc::reply+80)==0x8000000a&&word(i,iop_rpc::state+8)==1&&word(i,iop_rpc::state+16)==7&&iop_rpc::read_reply(i,7,out));
    i.write(iop_rpc::arguments,4,u32(-2));i.write(iop_rpc::arguments+4,4,0x150005);i.write(iop_rpc::arguments+8,4,14);i.write(iop_rpc::arguments+12,4,0x1252c0);
    check("Small invalid-descriptor READ follows pinned zero-byte behavior",invoke(call(2,16))&&!word(i,iop_rpc::reply+80)&&word(i,iop_rpc::reply)==0x10000003&&word(i,iop_rpc::reply+4)==0x1252c0&&!word(i,iop_rpc::reply+16)&&!word(i,iop_rpc::reply+20)&&word(i,iop_rpc::reply+24)==0x150005&&!word(i,iop_rpc::reply+28)&&word(i,iop_rpc::state+8)==2&&word(i,iop_rpc::state+16)==11&&iop_rpc::read_reply(i,11,out));
    i.write(iop_rpc::arguments,4,u32(-2));check("CLOSE of failed descriptor returns EBADF without a handle",invoke(call(1,4))&&word(i,iop_rpc::reply+16)==u32(-9)&&word(i,iop_rpc::state+8)==3&&word(i,iop_rpc::state+16)==7);
    args("rom0:OTHER");check("Natural IOP loop services another OPEN after READ/CLOSE",invoke(call(0,272))&&word(i,iop_rpc::reply+16)==u32(-2)&&word(i,iop_rpc::state+8)==4);
    bool ok=fresh();args("rom0:"+std::string(250,'x'));ok &= invoke(call(0,272));
    check("Last allowed path terminator is read within the bounded buffer",ok&&word(i,iop_rpc::reply+16)==u32(-2));
    ok=true;for(unsigned n=0;n<4;++n){ok &= fresh();args();auto bad=call(0,272);bad[n]^=1;ok &= rejected(bad);}
    check("Malformed CALL headers preserve prior response and service state",ok);
    ok=true;for(unsigned n:{4u,5u,6u,7u,11u,12u,13u}){ok &= fresh();args();auto bad=call(0,272);bad[n]=n==4?4:0;ok &= rejected(bad);}
    check("Busy ID, pointers, bound client, result mode and endpoint validate",ok);
    ok=true;for(u32 fn:{3u,4u,0xffffffffu}){ok &= fresh();args();ok &= rejected(call(fn,272));}
    check("Unimplemented operations cannot manufacture success or errors",ok);
    ok=true;for(u32 mode:{0u,2u,3u,0x4001u}){ok &= fresh();args("rom0:MISSING",mode);ok &= rejected(call(0,272));}
    check("Write/create and unselected open flags reject before response writes",ok);
    ok=true;for(const std::string name:{"host:MISSING","rom1:MISSING","rom0:","ROM0:MISSING"}){ok &= fresh();args(name);ok &= rejected(call(0,272));}
    check("Namespace and nonempty rom0 filename are explicit",ok);
    ok=fresh();args("rom0:"+std::string(251,'x')); // Deliberately no NUL within256 name bytes.
    check("Unterminated full path rejects without partial packet changes",ok&&rejected(call(0,272)));
    ok=true;for(u32 bytes:{0u,4u,260u,288u}){ok &= fresh();args();ok &= rejected(call(0,bytes));}
    check("OPEN requires the aligned272-byte argument ABI",ok);
    ok=true;for(u32 dest:{0u,0x125341u,0x1fffff8u,0x20125340u,0x1000e020u,0x125200u,0x125230u}){ok &= fresh();args();ok &= rejected(call(0,272,dest));}
    check("Result writes require bounded physical aligned disjoint EE RAM",ok);
    ok=true;for(u32 fd:{0u,1u,0x7fffffffu})for(u32 fn:{1u,2u}){ok &= fresh();i.write(iop_rpc::arguments,4,fd);i.write(iop_rpc::arguments+4,4,0x150000);i.write(iop_rpc::arguments+8,4,14);i.write(iop_rpc::arguments+12,4,0x1252c0);ok &= rejected(call(fn,fn==1?4:16));}
    check("Empty endpoint never accepts a fabricated successful descriptor",ok);
    ok=true;for(u32 size:{16u,32u,0xffffffffu}){ok &= fresh();i.write(iop_rpc::arguments,4,u32(-2));i.write(iop_rpc::arguments+4,4,0x150000);i.write(iop_rpc::arguments+8,4,size);i.write(iop_rpc::arguments+12,4,0x1252c0);ok &= rejected(call(2,16));}
    check("Larger reads stay outside the selected small-read profile",ok);
    ok=true;for(u32 pointer:{0u,0x1252c1u,0x1ffffe0u,0x125200u,0x125230u,0x125340u,0x125330u,0x14ffe0u,0x150000u}){ok &= fresh();i.write(iop_rpc::arguments,4,u32(-2));i.write(iop_rpc::arguments+4,4,0x150000);i.write(iop_rpc::arguments+8,4,14);i.write(iop_rpc::arguments+12,4,pointer);ok &= rejected(call(2,16));}
    check("READ metadata destinations validate size/alignment and all overlaps",ok);
    ok=fresh();i.write(iop_rpc::arguments,4,u32(-2));i.write(iop_rpc::arguments+4,4,Cpu::ram_size-14);i.write(iop_rpc::arguments+8,4,14);i.write(iop_rpc::arguments+12,4,0x1252c0);ok &= invoke(call(2,16))&&word(i,iop_rpc::reply+24)==Cpu::ram_size-14;
    ok &= fresh();i.write(iop_rpc::arguments,4,u32(-2));i.write(iop_rpc::arguments+4,4,0x150000);i.write(iop_rpc::arguments+8,4,14);i.write(iop_rpc::arguments+12,4,Cpu::ram_size-48);
    check("Exact RAM-end data and metadata spans are accepted",ok&&invoke(call(2,16))&&word(i,iop_rpc::reply+4)==Cpu::ram_size-48);
    ok=fresh();args();check("Result qword may end at the exact RAM boundary",ok&&invoke(call(0,272,Cpu::ram_size-16))&&word(i,iop_rpc::reply+4)==Cpu::ram_size-16);
    fresh();args();invoke(call(0,272));const auto whole=memory(iop_rpc::reply,112);fresh();args();request(call(0,272));const u64 before=i.instructions;ok=!iop_rpc::resume(i,1)&&i.stop==Stop::Budget&&i.instructions==before+1&&!word(i,iop_rpc::state+8);ok &= iop_rpc::resume(i)&&memory(iop_rpc::reply,112)==whole&&word(i,iop_rpc::state+8)==1;
    check("Small IOP budgets preserve the natural PC and commit only once",ok);
    const auto saved=out;ok=!iop_rpc::read_reply(i,11,out)&&out.size()==saved.size();i.stop=Stop::Running;ok &= !iop_rpc::read_reply(i,7,out)&&out.size()==saved.size();
    check("Reply observation rejects wrong length or incomplete execution",ok);
    i.reset();i.write(IopCpu::lab_entry,4,0x12345678);const auto initial=i.instructions;ok=!iop_rpc::install(i,static_cast<iop_rpc::Mode>(99))&&word(i,IopCpu::lab_entry)==0x12345678&&i.instructions==initial;
    check("Invalid program modes reject without editing the CPU or code",ok);
    check("A running peer cannot be reinstalled over live state",fresh()&&!iop_rpc::install(i,iop_rpc::Mode::EmptyRomFileIo));
    std::printf("IOP FILEIO SELFTEST %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}
int sdk(const char* file,const char* output,bool gs_control=false,bool kernel_imr=false,bool kernel_crt=false,bool display=false,bool vram=false,bool upload=false){
    Cpu c;GraphicsElfSession s(c);std::string error;
    if(!s.load_file(file,ExceptionMode::Stop,error,true,{},BootstrapProfile::KernelEntry))return 2;
    if(vram)*s.gs()=GifGs(upload?GifGs::Profile::SharedUpload32:GifGs::Profile::Shared32);
    if(gs_control)c.attach_gs_control(std::make_shared<GsControl>(display?GsControl::Profile::KernelDisplay:kernel_crt?GsControl::Profile::KernelCrt:kernel_imr?GsControl::Profile::KernelImr:GsControl::Profile::Registers));
    if(c.run(50000)!=Stop::Budget)return 2;
    IopCpu i;i.attach_sif(c.sif());i.attach_sif1_dma(c.sif1_dma());
    if(!iop_rpc::install(i,iop_rpc::Mode::EmptyRomFileIo)||!iop_rpc::resume(i))return 2;
    auto q=qualify_elf(c,10122);
    auto report=[&](const char* suffix){return write_qualification(c,*s.gs(),*s.dma(),q,(std::string(output)+suffix).c_str(),error);};
    std::unique_ptr<GifGs> before_dma;
    std::vector<u32> printf_memory;
    Sif1Dma::Receipt receipt{};
    for(unsigned n=0;n<2;++n)if(!c.sif1_dma()->receive(c,i,receipt)||!iop_rpc::resume(i)||i.r[2])return 1;
    std::vector<Sif0Dma::Qword> stream;
    if(!iop_rpc::read_reply(i,3,stream)||!c.sif0_dma()->receive(c,stream))return 1;
    q=qualify_elf(c,20000);if(!report(".bind-wait.json"))return 2;
    if(c.stop!=Stop::Blocked||c.instructions!=60519||!c.sif1_dma()->receive(c,i,receipt)||receipt.id!=3||!iop_rpc::resume(i)||i.r[2])return 1;
    std::printf("SDK_FILEIO_BOUND {\"iop_instructions\":%llu,\"words\":[",(unsigned long long)i.instructions);
    for(unsigned n=0;n<20;++n)std::printf("%s\"%08x\"",n?",":"",word(i,iop_rpc::reply+n*4));
    std::puts("]}");
    if(!iop_rpc::read_reply(i,5,stream)||!c.sif0_dma()->receive(c,stream))return 1;
    q=qualify_elf(c,1);
    for(unsigned n=0;n<1024&&s.kernel()->dmac_returns()<2&&c.stop==Stop::Budget;++n)q=qualify_elf(c,1);
    if(s.kernel()->dmac_returns()!=2||s.kernel()->current_thread()!=1||word(c,0x125b40+36)!=iop_rpc::server||word(c,0x125b40+20)!=iop_rpc::arguments||!report(".bound-return.json"))return 1;
    q=qualify_elf(c,50000);if(!report(".open-wait.json"))return 2;
    if(c.stop!=Stop::Blocked||c.instructions!=62884||word(c,0x125284)!=1||c.sif1_dma()->queued()!=1)return 1;
    const std::array<u64,3> waiting={62884,63465,64009};
    const std::array<u32,3> functions={0,2,1},bytes={272,16,4},lengths={7,11,7};
    const std::array<s32,3> results={-2,0,-9};
    for(unsigned call=0;call<3;++call){
        if(c.stop!=Stop::Blocked||c.instructions!=waiting[call]||c.sif1_dma()->queued()!=1||c.sif1_dma()->summary(0).id!=call+4)return 1;
        if(!c.sif1_dma()->receive(c,i,receipt)||receipt.transfers!=2||!iop_rpc::resume(i)||i.r[2])return 1;
        const u32 count=word(i,iop_rpc::state+16),fn=word(i,iop_rpc::request+32),logical=word(i,iop_rpc::request+36),recv=word(i,iop_rpc::request+40);
        if(count!=lengths[call]||fn!=functions[call]||logical!=bytes[call]||word(i,iop_rpc::state+8)!=call+1)return 1;
        const u32 result_at=iop_rpc::reply+(call==1?80:16);
        if(word(i,result_at)!=u32(results[call]))return 1;
        std::printf("SDK_FILEIO_CALL {\"operation\":%u,\"id\":%u,\"iop_instructions\":%llu,\"qwords\":%u,\"result\":%d,\"packet\":[",fn,receipt.id,(unsigned long long)i.instructions,count,int(results[call]));
        for(unsigned n=0;n<16;++n)std::printf("%s\"%08x\"",n?",":"",word(i,iop_rpc::request+n*4));
        std::printf("],\"arguments\":[");for(unsigned n=0;n<logical/4;++n)std::printf("%s\"%08x\"",n?",":"",word(i,iop_rpc::arguments+n*4));
        std::printf("],\"reply\":[");for(unsigned n=0;n<count*4;++n)std::printf("%s\"%08x\"",n?",":"",word(i,iop_rpc::reply+n*4));std::puts("]}");
        std::vector<u8> read_before;
        if(call==1)for(unsigned n=0;n<14;++n){u64 v=0;if(!c.read(word(i,iop_rpc::arguments+4)+n,1,v))return 1;read_before.push_back(u8(v));}
        if(!iop_rpc::read_reply(i,count,stream)||!c.sif0_dma()->receive(c,stream)||c.stop!=Stop::Blocked||c.instructions!=waiting[call]||word(c,recv)!=u32(results[call]))return 1;
        if(call==1)for(unsigned n=0;n<14;++n){u64 v=0;c.read(word(i,iop_rpc::arguments+4)+n,1,v);if(u8(v)!=read_before[n])return 1;}
        const std::string delivered=".delivered-"+std::to_string(call)+".json";if(!report(delivered.c_str()))return 2;
        q=qualify_elf(c,1);
        if(c.instructions!=waiting[call]||!s.kernel()->dmac_active()||s.kernel()->current_thread())return 1;
        for(unsigned n=0;n<1024&&s.kernel()->dmac_returns()<call+3&&c.stop==Stop::Budget;++n)q=qualify_elf(c,1);
        if(s.kernel()->dmac_returns()!=call+3||s.kernel()->current_thread()!=1||s.kernel()->thread_wakes()!=call+2||s.kernel()->semaphore(20)->count!=1||s.kernel()->semaphore(21)->count!=0||word(c,0x125b40))return 1;
        if(call==1)for(unsigned n=0;n<14;++n){u64 v=0;c.read(word(i,iop_rpc::arguments+4)+n,1,v);if(u8(v)!=read_before[n])return 1;}
        const std::string returned=".returned-"+std::to_string(call)+".json";if(!report(returned.c_str()))return 2;
        if(kernel_imr&&call==2){
            if(c.instructions>=64210)return 1;
            q=qualify_elf(c,64210-c.instructions);
            if(c.pc!=0x1058d4||c.instructions!=64210||c.exception_count||c.gs_control()->imr_puts()||!report(".imr-before.json"))return 1;
            q=qualify_elf(c,1);
            if(c.pc!=0x1058d8||c.instructions!=64211||c.exception_count||c.GPR.r[2].UD[0]!=0x7f00||c.gs_control()->imr_puts()!=1||!report(".imr-after.json"))return 1;
            q=qualify_elf(c,2);
            if(c.pc!=0x100fe4||c.instructions!=64213||c.exception_count||!report(".imr-return.json"))return 1;
        }
        if(kernel_crt&&call==2){
            q=qualify_elf(c,5);
            if(c.pc!=0x105834||c.instructions!=64218||c.exception_count||c.gs_control()->crt_sets()||!report(".crt-before.json"))return 1;
            q=qualify_elf(c,1);
            if(c.pc!=0x105838||c.instructions!=64219||c.exception_count||c.GPR.r[2].UD[0]!=0x7f00||c.gs_control()->crt_sets()!=1||!report(".crt-after.json"))return 1;
            q=qualify_elf(c,2);
            if(c.pc!=0x100ff4||c.instructions!=64221||c.exception_count||!report(".crt-return.json"))return 1;
        }
        if(display&&call==2){
            q=qualify_elf(c,4);if(c.pc!=0x101004||c.instructions!=64225||!report(".display-before.json"))return 1;
            q=qualify_elf(c,1);if(c.pc!=0x101008||c.instructions!=64226||c.gs_control()->display_writes()!=1||!report(".pmode.json"))return 1;
            q=qualify_elf(c,5);if(c.pc!=0x10101c||c.instructions!=64231||c.gs_control()->display_writes()!=2||!report(".dispfb.json"))return 1;
            q=qualify_elf(c,2);if(c.pc!=0x101024||c.instructions!=64233||c.gs_control()->display_writes()!=3||!report(".display-after.json"))return 1;
            q=qualify_elf(c,13);
            if(c.pc!=0x101058||c.instructions!=64246||s.dma()->qwc()!=15||s.dma()->madr()!=0x11ed00||!report(".dma-before.json"))return 1;
            before_dma=std::make_unique<GifGs>(*s.gs());
            if(vram){
                std::printf("SDK_VRAM_SETUP {\"source\":\"%08x\",\"qwc\":%u,\"qwords\":[",s.dma()->madr(),s.dma()->qwc());
                for(unsigned n=0;n<s.dma()->qwc();++n){u64 lo=0,hi=0;if(!c.read(s.dma()->madr()+n*16,8,lo)||!c.read(s.dma()->madr()+n*16+8,8,hi))return 1;
                    std::printf("%s[\"%016llx\",\"%016llx\"]",n?",":"",(unsigned long long)lo,(unsigned long long)hi);}
                std::puts("]}");
                q=qualify_elf(c,1);
                if(c.pc!=0x10105c||c.instructions!=64247||s.dma()->transfers()!=1||s.gs()->packets()!=1||!report(".setup-after.json"))return 1;
                before_dma=std::make_unique<GifGs>(*s.gs());
                q=qualify_elf(c,9);
                if(c.pc!=0x11e310||c.instructions!=64256||c.exception_count||!report(".init-return.json"))return 1;
            }
        }
        if(upload&&call==2){
            unsigned glyphs=0,current_char=0;bool first_setup=false;
            while(c.pc!=0x11e31c&&(c.stop==Stop::Budget||c.stop==Stop::Running)&&c.instructions<1000000){
                if(c.pc==0x100054)current_char=c.GPR.r[7].UL[0]>>3;
                if(c.pc==0x100054&&!first_setup){
                    if(!report(".font-before.json"))return 1;
                    q=qualify_elf(c,1);first_setup=true;
                    if(!report(".font-setup.json"))return 1;
                    continue;
                }
                if(c.pc==0x1000e0){
                    const u32 pos=word(c,0x11eca0+36),ch=current_char,source=c.GPR.r[15].UL[0];
                    if(s.dma()->madr()!=source||s.dma()->qwc()!=16)return 1;
                    std::printf("SDK_GLYPH {\"index\":%u,\"x\":%u,\"y\":%u,\"char\":%u,\"color\":%u,\"instructions\":%llu,\"source\":\"%08x\",\"qwc\":%u,\"pixels\":[",glyphs,pos&65535,pos>>16,ch,c.GPR.r[6].UL[0],(unsigned long long)c.instructions,source,s.dma()->qwc());
                    for(unsigned n=0;n<64;++n)std::printf("%s%u",n?",":"",word(c,source+n*4));
                    std::puts("]}");
                    if(!glyphs&&!report(".glyph-before.json"))return 1;
                    q=qualify_elf(c,1);if(!glyphs&&!report(".glyph-after.json"))return 1;
                    ++glyphs;continue;
                }
                q=qualify_elf(c,1);
            }
            if(c.pc!=0x11e31c||!report(".printf-return.json"))return 1;
            const auto& words=s.gs()->local_memory()->words();printf_memory=words;FILE* snapshot=std::fopen((std::string(output)+".vram.bin").c_str(),"wb");
            if(!snapshot)return 2;
            bool written=true;for(u32 w:words){const u8 bytes[]={u8(w),u8(w>>8),u8(w>>16),u8(w>>24)};if(std::fwrite(bytes,1,4,snapshot)!=4){written=false;break;}}
            const bool closed=std::fclose(snapshot)==0;if(!written||!closed)return 2;
            std::printf("SDK_PRINTF_RETURN {\"pc\":\"%08x\",\"instructions\":%llu,\"glyphs\":%u}\n",c.pc,(unsigned long long)c.instructions,glyphs);
        }
        q=qualify_elf(c,50000);
        const std::string suffix=".after-"+std::to_string(call)+".json";if(!report(suffix.c_str()))return 2;
    }
    if(!gs_control&&(c.stop!=Stop::AddressError||c.fault_pc!=0x100fe0||c.code!=0xfe021000||c.fault_address!=0x12001000||!q.count||!q.trace[q.count-1].delay||c.instructions!=64209||c.exception_count||c.sif1_dma()->queued()||s.kernel()->dmac_returns()!=5||word(c,0x125284)!=1))return 1;
    if(gs_control&&!kernel_imr&&(c.stop!=Stop::Exception||c.fault_pc!=0x1058d4||c.code!=12||c.GPR.r[3].UL[0]!=113
        ||c.instructions!=64211||c.exception_count!=1||c.cp0.cause!=0x20||c.cp0.epc!=0x1058d4
        ||c.gs_control()->writes()!=1||c.gs_control()->soft_resets()!=1||c.gs_control()->imr()!=0x7f00
        ||c.sif1_dma()->queued()||s.kernel()->dmac_returns()!=5||word(c,0x125284)!=1))return 1;
    if(kernel_imr&&!kernel_crt&&(c.stop!=Stop::Exception||c.fault_pc!=0x105834||c.code!=12||c.GPR.r[3].UL[0]!=2
        ||c.instructions!=64219||c.exception_count!=1||c.cp0.cause!=0x20||c.cp0.epc!=0x105834
        ||c.gs_control()->writes()!=2||c.gs_control()->soft_resets()!=1||c.gs_control()->imr()!=0x7f00
        ||c.gs_control()->imr_gets()||c.gs_control()->imr_puts()!=1||s.kernel()->last_service()!=113
        ||c.sif1_dma()->queued()||s.kernel()->dmac_returns()!=5||word(c,0x125284)!=1))return 1;
    if(kernel_crt&&!display&&(c.stop!=Stop::AddressError||c.fault_pc!=0x101004||c.code!=0xfe030000||c.fault_address!=0x12000000
        ||c.instructions!=64226||c.exception_count||!c.gs_control()->crt().configured||c.gs_control()->crt_sets()!=1||c.gs_control()->crt_writes()
        ||c.gs_control()->writes()!=2||c.gs_control()->soft_resets()!=1||c.gs_control()->imr()!=0x7f00
        ||s.kernel()->last_service()!=2||c.sif1_dma()->queued()||s.kernel()->dmac_returns()!=5||word(c,0x125284)!=1))return 1;
    if(display&&!vram){
        if(c.stop!=Stop::AddressError||c.fault_pc!=0x101058||c.code!=0xac620000||c.fault_address!=GifDma::chcr_address
            ||c.instructions!=64247||c.exception_count||c.gs_control()->display_writes()!=3
            ||c.gs_control()->display().registers!=std::array<u64,6>{0xff62,0,0,0x1400,0x001bf9ff0983227cULL,0}
            ||!c.gs_control()->crt().configured||c.gs_control()->crt_sets()!=1||c.gs_control()->crt_writes()
            ||c.gs_control()->writes()!=2||c.gs_control()->soft_resets()!=1||c.gs_control()->imr()!=0x7f00
            ||s.kernel()->last_service()!=2||c.sif1_dma()->queued()||s.kernel()->dmac_returns()!=5||word(c,0x125284)!=1
            ||s.dma()->chcr()||s.dma()->madr()!=0x11ed00||s.dma()->qwc()!=15||s.dma()->transfers()||s.dma()->qwords()
            ||s.gs()->qwords()||s.gs()->pixel_writes()||s.gs()->packet_open()||!before_dma
            ||s.gs()->registers()!=before_dma->registers()||s.gs()->pixels()!=before_dma->pixels()
            ||s.gs()->depth()!=before_dma->depth()||s.gs()->texture()!=before_dma->texture())return 1;
        // Observe a copy of the existing decoder. Never feed or patch the live
        // stream to bypass the original DMA transaction's rejected FRAME_1.
        GifGs decoder=*s.gs();unsigned accepted=0;bool rejected=false;
        std::printf("SDK_GIF_SETUP {\"source\":\"%08x\",\"qwc\":%u,\"qwords\":[",s.dma()->madr(),s.dma()->qwc());
        for(unsigned n=0;n<s.dma()->qwc();++n){
            u64 low=0,high=0;if(!c.read(s.dma()->madr()+n*16,8,low)||!c.read(s.dma()->madr()+n*16+8,8,high))return 1;
            std::printf("%s[\"%016llx\",\"%016llx\"]",n?",":"",(unsigned long long)low,(unsigned long long)high);
            if(!rejected){if(decoder.push(low,high))++accepted;else rejected=true;}
        }
        std::printf("],\"accepted_qwords\":%u}\n",accepted);
        if(!rejected||accepted!=1)return 1;
    }
    if(vram&&!upload){
        if(c.stop!=Stop::AddressError||c.fault_pc!=0x100054||c.code!=0xac43ffe0||c.fault_address!=GifDma::chcr_address
            ||c.instructions!=64758||c.exception_count||!before_dma||!s.gs()->local_memory()
            ||s.dma()->transfers()!=1||s.dma()->qwords()!=15||s.dma()->madr()!=0x11eca0||s.dma()->qwc()!=6||s.dma()->chcr()!=1
            ||s.gs()->qwords()!=15||s.gs()->writes()!=14||s.gs()->packets()!=1||s.gs()->pixel_writes()!=640*224||s.gs()->depth_writes()!=640*224
            ||s.gs()->local_memory()->words()!=before_dma->local_memory()->words()||s.gs()->registers()!=before_dma->registers()
            ||s.kernel()->dmac_returns()!=5||c.sif1_dma()->queued()||s.kernel()->last_service()!=2)return 1;
        // Observe the rejected upload setup without submitting it to live GS.
        GifGs decoder=*s.gs();unsigned accepted=0;bool rejected=false;
        std::printf("SDK_VRAM_UPLOAD {\"source\":\"%08x\",\"qwc\":%u,\"qwords\":[",s.dma()->madr(),s.dma()->qwc());
        for(unsigned n=0;n<s.dma()->qwc();++n){u64 low=0,high=0;
            if(!c.read(s.dma()->madr()+n*16,8,low)||!c.read(s.dma()->madr()+n*16+8,8,high))return 1;
            std::printf("%s[\"%016llx\",\"%016llx\"]",n?",":"",(unsigned long long)low,(unsigned long long)high);
            if(!rejected){if(decoder.push(low,high))++accepted;else rejected=true;}
        }
        std::printf("],\"accepted_qwords\":%u}\n",accepted);if(!rejected||accepted!=1)return 1;
    }
    if(upload&&(c.stop!=Stop::Blocked||c.pc!=0x1058b8||c.instructions!=135384||c.exception_count||s.kernel()->current_thread()
        ||s.dma()->transfers()!=189||s.dma()->qwords()!=2083||s.gs()->packets()!=95||s.gs()->image_qwords()!=1504
        ||s.gs()->uploaded_pixels()!=6016||s.gs()->vram_uploads()!=94||s.gs()->texture_uploads()||s.gs()->upload_active()
        ||s.gs()->pixel_writes()!=640*224||s.gs()->depth_writes()!=640*224||s.gs()->local_memory()->words()!=printf_memory
        ||c.sif1_dma()->queued()||s.kernel()->dmac_returns()!=5))return 1;
    std::printf("SDK_FILEIO_RESULT {\"stop\":\"%s\",\"pc\":\"%08x\",\"instructions\":%llu,\"fault_address\":\"%08x\",\"irqs\":%llu,\"returns\":%llu,\"wakes\":%llu}\n",qualification_stop(c),c.fault_pc,(unsigned long long)c.instructions,c.fault_address,(unsigned long long)s.kernel()->dmac_interrupts(),(unsigned long long)s.kernel()->dmac_returns(),(unsigned long long)s.kernel()->thread_wakes());
    if(!report(""))return 2;
    return 0;
}
}
int main(int argc,char** argv){if(argc==4&&!std::strcmp(argv[1],"--sdk-fileio"))return sdk(argv[2],argv[3]);if(argc==4&&!std::strcmp(argv[1],"--sdk-gs-control"))return sdk(argv[2],argv[3],true);if(argc==4&&!std::strcmp(argv[1],"--sdk-gs-imr"))return sdk(argv[2],argv[3],true,true);if(argc==4&&!std::strcmp(argv[1],"--sdk-gs-crt"))return sdk(argv[2],argv[3],true,true,true);if(argc==4&&!std::strcmp(argv[1],"--sdk-gs-display"))return sdk(argv[2],argv[3],true,true,true,true);if(argc==4&&!std::strcmp(argv[1],"--sdk-gs-vram"))return sdk(argv[2],argv[3],true,true,true,true,true);if(argc==4&&!std::strcmp(argv[1],"--sdk-gs-upload"))return sdk(argv[2],argv[3],true,true,true,true,true,true);if(argc==1)return unit();return 2;}

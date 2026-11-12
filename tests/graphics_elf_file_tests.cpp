// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

using namespace vitasx2;
namespace {
std::vector<u64> state(const Cpu& c,const GifGs& g,const GifDma& d) {
    std::vector<u64> v={c.pc,c.next_pc,c.instructions,u64(c.stop),c.fault_pc,c.fault_address,c.code,c.delay_slot,c.exception_count,c.cp0.status,c.cp0.cause,c.cp0.epc,
        d.control(),d.status(),d.chcr(),d.madr(),d.qwc(),d.transfers(),d.qwords(),d.tags(),d.chains(),d.tadr(),d.asr0(),d.asr1(),d.stack_depth(),
        g.qwords(),g.tags(),g.packets(),g.writes(),g.ad_writes(),g.vertices(),g.primitives(),g.pixel_writes(),g.depth_writes(),g.remaining(),g.pending_vertices()};
    for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}
    for(auto x:g.registers())v.push_back(x);
    for(auto x:g.pixels())v.push_back(x);
    for(auto x:g.depth())v.push_back(x);
    for(auto x:g.texture())v.push_back(x);
    for(unsigned n=0;n<4;++n){u64 x=0;c.read(0x200000+n*4,4,x);v.push_back(x);}
    return v;
}
std::vector<u8> read_file(const char* p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
bool write_file(const std::string& p,const std::vector<u8>& b){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());return bool(f);}
u32 le32(const std::vector<u8>& b,unsigned at){return b[at]|(u32(b[at+1])<<8)|(u32(b[at+2])<<16)|(u32(b[at+3])<<24);}
void word(std::vector<u8>& b,unsigned at,u32 x){for(unsigned n=0;n<4;++n)b[at+n]=u8(x>>(8*n));}
}
int main(int argc,char** argv) {
    if(argc!=3)return 2;
    Cpu c;if(!c.ready())return 2;
    auto prior=std::make_shared<GifGs>();auto prior_dma=std::make_shared<GifDma>();c.attach_gif(prior);c.attach_gif_dma(prior_dma);
    c.GPR.r[8].UD[0]=0x1234;c.write(0x200000,4,0x5678);
    const auto original=state(c,*prior,*prior_dma);const std::string temporary=std::string(argv[2])+".elf",ppm=std::string(argv[2])+".ppm";
    const auto elf=read_file(argv[1]);if(elf.size()<52)return 2;
    unsigned tests=0,passed=0;auto check=[&](const char* name,bool ok){++tests;passed+=ok;std::printf("%s GRAPHICS-ELF %02u %s\n",ok?"PASS":"FAIL",tests,name);};
    {
        GraphicsElfSession s(c);std::string error;
        check("Missing file retains CPU, RAM and caller devices",!s.load_file((temporary+".missing").c_str(),ExceptionMode::Stop,error)&&!error.empty()&&!s.loaded()&&state(c,*prior,*prior_dma)==original);
        write_file(temporary,{0x7f,'E','L','F'});
        check("Truncated file is rejected transactionally",!s.load_file(temporary.c_str(),ExceptionMode::Vector,error)&&!s.loaded()&&state(c,*prior,*prior_dma)==original);
        check("Compiled ELF attaches fresh graphics and DMA without changing old targets",s.load_file(argv[1],ExceptionMode::Stop,error)&&s.loaded()&&s.gs()!=prior&&s.dma()!=prior_dma&&c.gif()==s.gs()&&c.gif_dma()==s.dma()&&!s.gs()->qwords()&&!s.dma()->transfers()&&prior->qwords()==0);
        auto cold=state(c,*s.gs(),*s.dma());c.run(0);cold[3]=u64(Stop::Budget);cold[4]=c.pc;
        check("Zero budget reports its boundary without executing or changing loaded devices",state(c,*s.gs(),*s.dma())==cold);
        c.run(1000000);check("Compiled C performs 26 DMA transfers and matches every reference surface word",verify_compiled_homebrew(c,*s.gs(),*s.dma()));
        const auto expected=state(c,*s.gs(),*s.dma());bool budgets=true;
        for(unsigned budget:{1u,2u,3u,7u,31u,64u,257u,4096u}){budgets &= s.load_file(argv[1],ExceptionMode::Stop,error);for(unsigned n=0;n<1000000&&(c.stop==Stop::Running||c.stop==Stop::Budget);++n)c.run(budget);budgets &= state(c,*s.gs(),*s.dma())==expected;}
        check("Execution budgets 1..4096 agree in CPU lanes, mailbox, parser and complete surfaces",budgets);
        s.load_file(argv[1],ExceptionMode::Stop,error);while(c.step()){};
        check("Public step agrees with full execution",state(c,*s.gs(),*s.dma())==expected);
        s.load_file(argv[1],ExceptionMode::Stop,error);bool stages=true;unsigned observed=0;
        while(c.step()){
            u64 rows=0;c.read(0x200008,4,rows);if(rows==observed)continue;
            stages &= rows==observed+1;observed=unsigned(rows);
            for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){const unsigned tile_row=y/8,col=x/8;const int frame=observed>tile_row ? int((observed-1-tile_row)/8):-1;
                u32 rgb=0xff000000,z=0;if(frame>=0){rgb=0x80000000u|(16+col*29+unsigned(frame)*7)|((16+tile_row*29+unsigned(frame)*5)<<8)|((((tile_row^col^unsigned(frame))&1)?224u:32u)<<16);z=unsigned(frame)+1;}
                stages &= s.gs()->pixels()[y*64+x]==rgb&&s.gs()->depth()[y*64+x]==z;
            }
        }
        check("All 24 row checkpoints independently verify intermediate frames before completion",stages&&observed==24&&verify_compiled_homebrew(c,*s.gs(),*s.dma()));
        const auto finished=state(c,*s.gs(),*s.dma());auto held=s.gs();auto held_dma=s.dma();
        write_file(temporary,{0x7f,'E','L','F'});bool retry=!s.load_file(temporary.c_str(),ExceptionMode::Vector,error)&&s.gs()==held&&s.dma()==held_dma&&state(c,*held,*held_dma)==finished;
        check("Rejected reload retains a completed frame, mailbox and device ownership",retry);
        retry=s.load_file(argv[1],ExceptionMode::Stop,error)&&!s.gs()->qwords()&&!s.dma()->transfers()&&!c.instructions;u64 zero=1;c.read(0x200000,4,zero);
        check("Successful reload resets CPU, BSS and session devices",retry&&zero==0);
        c.run(100);c.stop=Stop::Cancelled;auto stopped=state(c,*s.gs(),*s.dma());
        check("Cancellation and stopped work cannot publish additional frames",!c.step()&&c.run(1000)==Stop::Cancelled&&state(c,*s.gs(),*s.dma())==stopped);
        s.load_file(argv[1],ExceptionMode::Stop,error);c.run(1000000);bool output=write_graphics_ppm(*s.gs(),ppm.c_str(),error);auto image=read_file(ppm.c_str());
        const std::string header="P6\n64 64\n255\n";output &= image.size()==header.size()+12288&&std::equal(header.begin(),header.end(),image.begin());
        if(output)for(unsigned n=0;n<4096;++n)for(unsigned k=0;k<3;++k)output &= image[header.size()+n*3+k]==u8(s.gs()->pixels()[n]>>(k*8));
        check("Image export contains the complete native RGB frame",output);
        auto before=state(c,*s.gs(),*s.dma());
        check("Image output error is reported without changing execution or surfaces",!write_graphics_ppm(*s.gs(),(ppm+"/missing").c_str(),error)&&!error.empty()&&state(c,*s.gs(),*s.dma())==before);
        auto& pixels=const_cast<std::array<u32,4096>&>(s.gs()->pixels());pixels[0]^=1;bool negative=!verify_compiled_homebrew(c,*s.gs(),*s.dma());pixels[0]^=1;
        auto& depth=const_cast<std::array<u32,4096>&>(s.gs()->depth());depth[1]^=1;negative &= !verify_compiled_homebrew(c,*s.gs(),*s.dma());depth[1]^=1;
        c.write(0x200004,4,2);negative &= !verify_compiled_homebrew(c,*s.gs(),*s.dma());c.write(0x200004,4,3);
        c.attach_gif(prior);negative &= !verify_compiled_homebrew(c,*s.gs(),*s.dma());c.attach_gif(s.gs());
        check("Reference rejects damaged color, depth, mailbox or attachment",negative&&verify_compiled_homebrew(c,*s.gs(),*s.dma()));
        // Locate the actual executable entry in program headers, independently
        // of compiler/linker layout, then exercise unsupported code and budgets.
        unsigned code=0;const u32 entry=le32(elf,24),ph=le32(elf,28),count=elf[44]|unsigned(elf[45])<<8;
        for(unsigned n=0;n<count;++n){const unsigned at=ph+32*n;if(le32(elf,at)==1&&entry>=le32(elf,at+8)&&entry-le32(elf,at+8)<le32(elf,at+16))code=le32(elf,at+4)+entry-le32(elf,at+8);}
        if(!code||code+8>elf.size())return 2;
        auto bad=elf;word(bad,code,0x48000000);write_file(temporary,bad);s.load_file(temporary.c_str(),ExceptionMode::Stop,error);c.run(100);
        check("Unsupported guest COP2 stops at the original PC without pretending success",c.stop==Stop::Unsupported&&c.fault_pc==entry&&!s.gs()->qwords()&&!s.dma()->transfers());
        bad=elf;word(bad,code,12);write_file(temporary,bad);s.load_file(temporary.c_str(),ExceptionMode::Stop,error);c.run(100);
        check("Unimplemented kernel syscall is reported instead of emulated as a successful service",c.stop==Stop::Exception&&c.cp0.cause==0x20&&c.fault_pc==entry&&!s.gs()->qwords());
        bad=elf;word(bad,code,0x1000ffff);word(bad,code+4,0);write_file(temporary,bad);s.load_file(temporary.c_str(),ExceptionMode::Stop,error);c.run(501);
        check("A spinning external ELF is instruction-bounded without graphics side effects",c.stop==Stop::Budget&&c.instructions==501&&!s.gs()->qwords());
    }
    check("Session exit restores the caller's original GIF/DMA attachments",c.gif()==prior&&c.gif_dma()==prior_dma&&!prior->qwords()&&!prior_dma->transfers());
    std::remove(temporary.c_str());std::remove(ppm.c_str());
    std::printf("GRAPHICS ELF SELFTEST %u/%u %s\n",passed,tests,passed==tests?"PASS":"FAIL");return passed==tests?0:1;
}

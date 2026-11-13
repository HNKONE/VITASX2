// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
// Independent literal reference: PCSX2 GSTables.cpp at the documented commit.
constexpr unsigned blocks[4][8]={{0,1,4,5,16,17,20,21},{2,3,6,7,18,19,22,23},{8,9,12,13,24,25,28,29},{10,11,14,15,26,27,30,31}};
constexpr unsigned columns[8][8]={{0,1,4,5,8,9,12,13},{2,3,6,7,10,11,14,15},{16,17,20,21,24,25,28,29},{18,19,22,23,26,27,30,31},{32,33,36,37,40,41,44,45},{34,35,38,39,42,43,46,47},{48,49,52,53,56,57,60,61},{50,51,54,55,58,59,62,63}};
u32 reference(u32 bp,u32 bw,u32 x,u32 y,bool depth=false){
    bp%=16384;bw%=64;x%=2048;y%=2048;
    const u64 p=u64(bp)*64+(u64(y/32)*bw+x/64)*2048+blocks[y%32/8][x%64/8]*64+columns[y%8][x%8];
    return u32((p^(depth?1536:0))%GsVram32::word_count);
}
bool ad(GifGs& g,u64 value,unsigned address){return g.push(0x1000000000008001ULL,0xe)&&g.push(value,address);}
u64 xyz(unsigned x,unsigned y,u32 z=0){return u64(x*16)|(u64(y*16)<<16)|(u64(z)<<32);}
bool setup(GifGs& g){return ad(g,10u<<16,0x4c)&&ad(g,140,0x4e)&&ad(g,(u64(639)<<16)|(u64(223)<<48),0x40)&&ad(g,0x30000,0x47)&&ad(g,0,0x45);}
}
int main(){
    unsigned passed=0,total=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s GS VRAM32 %02u %s\n",ok?"PASS":"FAIL",total,name);};
    bool ok=true;
    for(u32 bp:{0u,1u,23u,24u,31u,32u,4480u,16383u})for(u32 bw:{0u,1u,10u,63u})for(u32 y=0;y<64;++y)for(u32 x=0;x<128;++x)for(bool z:{false,true})ok &= GsVram32::address(bp,bw,x,y,z)==reference(bp,bw,x,y,z);
    check("Bit addressing matches independent tables across blocks/pages/unaligned bases/Z XOR",ok);
    ok=true;for(u32 bp:{0u,1u,16383u,0xffffffffu})for(u32 bw:{0u,10u,63u,0xffffffffu})for(u32 x:{0u,63u,64u,2047u,2048u,0xffffffffu})for(u32 y:{0u,31u,32u,2047u,2048u,0xffffffffu})for(bool z:{false,true})ok &= GsVram32::address(bp,bw,x,y,z)==reference(bp,bw,x,y,z);
    check("Bus field masks, zero stride and full 4 MiB wrap use defined unsigned arithmetic",ok);
    std::vector<bool> seen(GsVram32::word_count);ok=true;
    for(u32 page=0;page<512;++page)for(u32 y=0;y<32;++y)for(u32 x=0;x<64;++x){const auto a=GsVram32::address(0,10,page%10*64+x,page/10*32+y);ok &= !seen[a];seen[a]=true;}
    for(bool b:seen)ok &= b;
    check("512 pages form a bijection over every physical VRAM word",ok);
    GsVram32 m;ok=m.words().size()==1048576;m.write(1,10,0,0,0xabcdef01);ok &= m.read(0,10,8,0)==0xabcdef01;m.write24(0,10,8,0,0x12345678);ok &= m.read(1,10,0,0)==0xab345678;m.write(0,10,0,0,0x98765432,true);ok &= m.read(24,10,0,0)==0x98765432;
    check("32/24-bit and Z access share physical words with correct base units/high-byte preservation",ok);
    auto copy=m;copy.write(1,10,0,0,7);ok=m.read(1,10,0,0)==0xab345678&&copy.read(1,10,0,0)==7;m.clear();for(u32 p:m.words())ok &= p==0;
    check("Memory copies are independent and explicit clear reaches every word",ok);
    GifGs g(GifGs::Profile::Shared32);ok=g.shared_vram()&&g.local_memory()&&setup(g)&&ad(g,0,0)&&ad(g,0x80abcdef,1)&&ad(g,xyz(639,223,7),5);
    check("640-stride FRAME and independent ZBUF draw beyond the former 64x64 limit",ok&&g.frame_pixel(639,223)==0x80abcdef&&g.depth_pixel(639,223)==7&&g.local_memory()->words()[reference(0,10,639,223)]==0x80abcdef&&g.local_memory()->words()[reference(4480,10,639,223,true)]==7);
    g.reset();setup(g);ad(g,6,0);ad(g,0x12345678,1);ad(g,xyz(0,0,3),5);ad(g,xyz(640,224,3),5);ok=g.pixel_writes()==143360&&g.depth_writes()==143360;
    std::vector<u32> expected(GsVram32::word_count,0);
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<640;++x){expected[reference(0,10,x,y)]=0x12345678;expected[reference(4480,10,x,y,true)]=3;}
    check("Full 640x224 sprite writes exactly the reference color/Z addresses",ok&&g.local_memory()->words()==expected);
    ad(g,0,0);ad(g,0xdeadbeef,1);ad(g,xyz(640,223,99),5);ad(g,xyz(639,224,99),5);
    check("Scissor excludes right/bottom boundaries with no hidden VRAM writes",g.local_memory()->words()==expected&&g.pixel_writes()==143360);
    g.reset();setup(g);ad(g,0,0);ad(g,0xaa112232,1);ad(g,xyz(70,40,4),5);ad(g,0x00000001010a0000ULL,0x4c); // PSMCT24, FBMSK bit0.
    ad(g,0xffabcdef,1);ad(g,xyz(70,40,5),5);
    check("PSMCT24 plus FBMSK preserves stored alpha and masked color bits",g.frame_pixel(70,40)==0xaaabcdee&&g.depth_pixel(70,40)==5);
    // Color at (32,16) and Z at (0,0) alias the same physical word.
    g.reset();ad(g,1u<<16,0x4c);ad(g,0,0x4e);ad(g,(u64(63)<<16)|(u64(63)<<48),0x40);ad(g,0x30000,0x47);ad(g,0,0);ad(g,0x11223344,1);ad(g,xyz(32,16,1),5);ad(g,0x55667788,1);ad(g,xyz(0,0,9),5);
    check("A Z write is visible through a differently addressed framebuffer alias",g.frame_pixel(32,16)==9&&g.frame_pixel(0,0)==0x55667788);
    const auto held_regs=g.registers();const auto held_memory=g.local_memory()->words();const auto held_writes=g.pixel_writes();ok=true;
    for(auto pair:std::vector<std::pair<u32,u64>>{{0,0x110},{0x1b,0x110},{0x4c,0},{0x4c,2u<<24},{0x4c,1u<<22},{0x4e,1u<<24},{0x45,1},{0x50,0x000a000000000000ULL},{0x51,0},{0x52,8|(u64(8)<<32)},{0x53,0}}){
        // A rejected payload leaves its already accepted header open.
        GifGs trial=g;ok &= trial.push(0x1000000000008001ULL,0xe)&&!trial.push(pair.second,pair.first)&&trial.registers()==held_regs&&trial.local_memory()->words()==held_memory&&trial.pixel_writes()==held_writes&&trial.remaining()==1;
    }
    check("Unselected formats/dither/texturing/transfers reject without state or target changes",ok);
    auto memory=g.local_memory()->words();const auto count=g.pixel_writes();g.soft_reset();ok=g.local_memory()->words()==memory&&g.pixel_writes()==count&&!g.packet_open();g.reset();for(u32 p:g.local_memory()->words())ok &= p==0;
    check("Soft reset preserves shared memory/counters; full reset clears them",ok&&!g.pixel_writes());
    Cpu c;c.attach_gif(std::make_shared<GifGs>(GifGs::Profile::Shared32));auto dma=std::make_shared<GifDma>();c.attach_gif_dma(dma);setup(*c.gif());const auto initial=*c.gif();
    const u32 source=0x300000;auto packet=[&](bool invalid){std::vector<std::pair<u64,u64>> q{{0x1000000000008000ULL|(invalid?4:3),0xe},{0x80776655,1},{0,0},{xyz(639,223,5),5}};if(invalid)q.push_back({1,0x45});for(unsigned n=0;n<q.size();++n){c.write(source+n*16,8,q[n].first);c.write(source+n*16+8,8,q[n].second);}dma->write(GifDma::ctrl_address,4,1,c);dma->write(GifDma::madr_address,4,source,c);dma->write(GifDma::qwc_address,4,u32(q.size()),c);return dma->write(GifDma::chcr_address,4,0x101,c);};
    ok=!packet(true)&&!dma->transfers()&&!dma->chcr()&&dma->qwc()==5&&dma->madr()==source&&c.gif()->local_memory()->words()==initial.local_memory()->words()&&c.gif()->registers()==initial.registers()&&c.gif()->qwords()==initial.qwords();
    check("Late DMA rejection rolls back staged color, depth, parser and registers",ok);
    check("Successful DMA commits the shared-memory image once with normal completion",packet(false)&&dma->transfers()==1&&dma->qwc()==0&&dma->chcr()==1&&dma->status()==4&&c.gif()->frame_pixel(639,223)==0x80776655&&c.gif()->depth_pixel(639,223)==5);
    const auto before_reset=c.gif()->local_memory()->words();auto control=std::make_shared<GsControl>();c.attach_gs_control(control);c.write(GsControl::csr_address,8,0x200);
    check("CPU CSR RESET preserves shared VRAM while resetting the selected parser",c.gif()->local_memory()->words()==before_reset&&!c.gif()->packet_open()&&control->soft_resets()==1);
    auto execute=[&](u64 chunk,bool step,bool timed){
        c.reset();c.attach_gif(std::make_shared<GifGs>(GifGs::Profile::Shared32));dma=std::make_shared<GifDma>();c.attach_gif_dma(dma);setup(*c.gif());
        if(timed)c.attach_timers(std::make_shared<EeTimers>());
        const std::vector<std::pair<u64,u64>> q{{0x1000000000008003ULL,0xe},{0x80abcdef,1},{0,0},{xyz(639,223,9),5}};
        for(unsigned n=0;n<q.size();++n){c.write(source+n*16,8,q[n].first);c.write(source+n*16+8,8,q[n].second);}
        dma->write(GifDma::ctrl_address,4,1,c);c.GPR.r[8].UD[0]=GifDma::chcr_address;c.GPR.r[9].UD[0]=4;c.GPR.r[10].UD[0]=source;c.GPR.r[11].UD[0]=0x101;
        u32 at=0x100000;for(u32 w:{0xad090020u,0xad0a0010u,0xad0b0000u,13u}){c.write(at,4,w);at+=4;}c.pc=0x100000;c.next_pc=c.pc+4;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);
        auto state=c.gif()->local_memory()->words();for(const auto& reg:c.GPR.r){state.push_back(reg.UL[0]);state.push_back(reg.UL[1]);state.push_back(reg.UL[2]);state.push_back(reg.UL[3]);}
        for(u32 v:{c.pc,c.next_pc,u32(c.stop),u32(c.instructions),u32(c.exception_count),dma->madr(),dma->qwc(),dma->chcr(),dma->status(),u32(c.gif()->pixel_writes()),u32(c.timers()?c.timers()->cycles():0)})state.push_back(v);
        return state;
    };
    ok=true;for(bool timed:{false,true}){const auto expected_state=execute(100,false,timed);ok &= c.stop==Stop::Break&&c.gif()->frame_pixel(639,223)==0x80abcdef;for(u64 budget:{1u,2u,3u})ok &= execute(budget,false,timed)==expected_state;ok &= execute(1,true,timed)==expected_state;}
    check("Real EE DMA stores are identical across step/timed/fast and split budgets",ok);
    GifGs legacy;ok=!legacy.shared_vram()&&!legacy.local_memory();legacy.push(0x1000000000008001ULL,0xe);ok &= !legacy.push(10u<<16,0x4c);
    check("Default renderer remains isolated and retains the old FRAME width rejection",ok);
    std::printf("GS VRAM32 %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

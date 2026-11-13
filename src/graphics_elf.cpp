// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>

namespace vitasx2 {
GraphicsElfSession::GraphicsElfSession(Cpu& cpu)
    :cpu_(cpu),prior_gs_(cpu.gif()),prior_dma_(cpu.gif_dma()),prior_sif0_(cpu.sif0_dma()),prior_sif_(cpu.sif()),prior_sif1_(cpu.sif1_dma()) {}
GraphicsElfSession::~GraphicsElfSession() {
    if(loaded()){cpu_.attach_bootstrap({});cpu_.attach_timers({});cpu_.attach_gif(prior_gs_);cpu_.attach_gif_dma(prior_dma_);cpu_.attach_sif0_dma(prior_sif0_);cpu_.attach_sif(prior_sif_);cpu_.attach_sif1_dma(prior_sif1_);}
}
bool GraphicsElfSession::load_file(const char* path,ExceptionMode mode,std::string& error,bool bootstrap,const std::vector<std::string>& args,BootstrapProfile profile) {
    error.clear();
    if(profile!=BootstrapProfile::Diagnostic&&profile!=BootstrapProfile::KernelEntry){error="Unknown bootstrap profile";return false;}
    if(profile==BootstrapProfile::KernelEntry&&!bootstrap){error="Kernel entry requires bootstrap";return false;}
    if((bootstrap&&mode!=ExceptionMode::Stop)||(!bootstrap&&!args.empty())){error="Bootstrap requires diagnostic exception mode; arguments require bootstrap";return false;}
    auto kernel=bootstrap?std::make_shared<BootstrapKernel>():nullptr;
    auto timers=bootstrap?std::make_shared<EeTimers>():nullptr;
    if(kernel&&!kernel->set_arguments(args,error))return false;
    ElfImage image;
    auto gs=std::make_shared<GifGs>();auto dma=std::make_shared<GifDma>(std::make_shared<DmacRegisters>(bootstrap));
    auto sif0=bootstrap?std::make_shared<Sif0Dma>(dma->dmac()):nullptr;
    auto sif=bootstrap?std::make_shared<SifRegisters>():prior_sif_;
    auto sif1=bootstrap?std::make_shared<Sif1Dma>(sif):nullptr;
    // The file loader validates every segment before mutating the CPU.
    if(!load_elf_file(cpu_,path,error,kernel?&image:nullptr))return false;
    if(kernel){kernel->set_image(std::move(image));kernel->sif_bridge_=sif;
        kernel->kernel_entry_=profile==BootstrapProfile::KernelEntry;
        if(kernel->kernel_entry_){cpu_.cp0.status=BootstrapKernel::entry_status;dma->dmac()->write_control(1);}
    }
    kernel_=std::move(kernel);cpu_.attach_bootstrap(kernel_);
    cpu_.attach_timers(timers);
    gs_=std::move(gs);dma_=std::move(dma);
    cpu_.attach_gif(gs_);cpu_.attach_gif_dma(dma_);cpu_.exception_mode=mode;
    sif0_=std::move(sif0);cpu_.attach_sif0_dma(sif0_);
    sif_=std::move(sif);cpu_.attach_sif(sif_);
    sif1_=std::move(sif1);cpu_.attach_sif1_dma(sif1_);
    return true;
}
bool write_graphics_ppm(const GifGs& gs,const char* path,std::string& error) {
    error.clear();if(gs.shared_vram()){error="Shared VRAM capture requires explicit framebuffer geometry";return false;}
    FILE* file=std::fopen(path,"wb");
    if(!file){error="Cannot open image output";return false;}
    bool ok=std::fprintf(file,"P6\n64 64\n255\n")>0;
    for(u32 p:gs.pixels()){const u8 rgb[]={u8(p),u8(p>>8),u8(p>>16)};ok &= std::fwrite(rgb,1,3,file)==3;}
    ok &= std::fclose(file)==0;if(!ok)error="Could not write complete image";
    return ok;
}
bool verify_compiled_homebrew(const Cpu& c,const GifGs& g,const GifDma& d) {
    if(c.gif().get()!=&g||c.gif_dma().get()!=&d||c.stop!=Stop::Break||c.code!=13||c.exception_count||c.fault_address||c.instructions<1000||c.instructions>1000000
        ||d.transfers()!=26||d.qwords()!=610||d.chains()||d.tags()||d.qwc()||d.status()!=4||d.chcr()!=1||d.control()!=1||d.stack_depth()
        ||g.qwords()!=610||g.tags()!=26||g.packets()!=26||g.writes()!=584||g.ad_writes()!=584||g.reglist_writes()||g.pre_updates()
        ||g.vertices()!=385||g.primitives()!=193||g.pixel_writes()!=12289||g.depth_writes()!=12289||g.texture_samples()||g.blended_pixels()
        ||g.remaining()||g.packet_open()||g.pending_vertices()||g.upload_active()||g.image_qwords()||g.texture_copies())return false;
    for(unsigned n=0;n<4;++n){u64 value=0;if(!c.read(0x200000+n*4,4,value)||value!=std::array<u32,4>{0x48423633,3,24,0}[n])return false;}
    GifGs cold;auto regs=cold.registers();regs[0]=0;regs[1]=(u64(0x3f800000)<<32)|0xffe0f050;regs[5]=u64(60*16)|(u64(60*16)<<16)|(u64(0xffffffff)<<32);regs[0x47]=0x30000;regs[0x4e]=2;
    if(g.registers()!=regs)return false;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
        const unsigned col=x/8,row=y/8;
        const u32 expected=0x80000000|(30+col*29)|((26+row*29)<<8)|((((row^col)&1)?224u:32u)<<16);
        const bool marker=x==60&&y==60;const unsigned at=y*64+x;
        if(g.pixels()[at]!=(marker?0xffe0f050:expected)||g.depth()[at]!=(marker?0xffffffffu:3u)||g.texture()[at])return false;
    }
    return true;
}
} // namespace vitasx2

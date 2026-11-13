// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/qualification.hpp"
#include <charconv>
#include "vitasx2/rom.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/sif_diagnostics.hpp"
#include "vitasx2/gif_diagnostics.hpp"
#include "vitasx2/gif_dma_diagnostics.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <array>

static void print_line(void*, const char* line) { std::puts(line); }

static int benchmark_series(vitasx2::Cpu& cpu) {
    using namespace vitasx2;
    prepare_benchmark(cpu); cpu.run(1500000);
    if (!verify_benchmark(cpu)) { std::puts("BENCHMARK FAIL: warm-up"); return 1; }
    std::array<u64,5> times{};
    for (unsigned n=0;n<times.size();++n) {
        prepare_benchmark(cpu);
        const auto begin=std::chrono::steady_clock::now(); cpu.run(1500000);
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count();
        if (!verify_benchmark(cpu) || elapsed<=0) { std::puts("BENCHMARK FAIL: measured run"); return 1; }
        times[n]=u64(elapsed);
        std::printf("BENCHMARK RUN %u Time=%llu us Guest MIPS=%.3f\n",n+1,
            static_cast<unsigned long long>(times[n]),double(cpu.instructions)/double(times[n]));
    }
    report_cpu(cpu,print_line,nullptr); std::sort(times.begin(),times.end());
    std::printf("BENCHMARK SERIES runs=5 median=%llu us min=%llu us max=%llu us\n",
        static_cast<unsigned long long>(times[2]),static_cast<unsigned long long>(times.front()),
        static_cast<unsigned long long>(times.back()));
    std::printf("Guest MIPS median=%.3f range=%.3f..%.3f (not game FPS)\n",double(cpu.instructions)/double(times[2]),
        double(cpu.instructions)/double(times.back()),double(cpu.instructions)/double(times.front()));
    std::puts("BENCHMARK PASS"); return 0;
}

int main(int argc, char** argv) {
    using namespace vitasx2;
    Cpu cpu;
    if (!cpu.ready()) { std::fputs("EE RAM allocation failed\n", stderr); return 1; }
    if(argc>1&&(!std::strcmp(argv[1],"--qualify-elf")||!std::strcmp(argv[1],"--qualify-bootstrap")||!std::strcmp(argv[1],"--qualify-kernel"))) {
        const bool kernel_entry=!std::strcmp(argv[1],"--qualify-kernel"),bootstrap=std::strcmp(argv[1],"--qualify-elf")!=0;
        if(argc<4||argc>5){std::fputs("Usage: vitasx2_host --qualify-elf|--qualify-bootstrap|--qualify-kernel FILE REPORT.json [BUDGET 0..1000000]\n",stderr);return 1;}
        u64 budget=1000000;
        if(argc==5){const auto* end=argv[4]+std::strlen(argv[4]);const auto value=std::from_chars(argv[4],end,budget);if(value.ec!=std::errc{}||value.ptr!=end||budget>1000000){std::fputs("Invalid qualification budget\n",stderr);return 1;}}
        GraphicsElfSession session(cpu);std::string error;
        if(!session.load_file(argv[2],ExceptionMode::Stop,error,bootstrap,{},kernel_entry?BootstrapProfile::KernelEntry:BootstrapProfile::Diagnostic)){std::fprintf(stderr,"ELF REJECTED: %s\n",error.c_str());return 1;}
        const auto observed=qualify_elf(cpu,budget);report_cpu(cpu,print_line,nullptr);
        if(!write_qualification(cpu,*session.gs(),*session.dma(),observed,argv[3],error)){std::fprintf(stderr,"REPORT ERROR: %s\n",error.c_str());return 1;}
        std::printf("QUALIFICATION stop=%s; compatibility not established; report=%s\n",qualification_stop(cpu),argv[3]);
        return cpu.stop==Stop::Break?0:2;
    }
    if(argc>1 && (!std::strcmp(argv[1],"--graphics-elf") || !std::strcmp(argv[1],"--homebrew-check"))) {
        const bool check=!std::strcmp(argv[1],"--homebrew-check");
        if(argc<3 || argc>4){std::fputs("Usage: vitasx2_host --graphics-elf|--homebrew-check FILE [OUTPUT.ppm]\n",stderr);return 1;}
        GraphicsElfSession session(cpu);std::string error;
        if(!session.load_file(argv[2],ExceptionMode::Stop,error)){std::fprintf(stderr,"GRAPHICS ELF REJECTED: %s\n",error.c_str());return 1;}
        std::printf("GRAPHICS ELF entry=%08x; fixed 64x64 GS, synchronous GIF DMA; no kernel services\n",cpu.pc);
        cpu.run(1000000);report_cpu(cpu,print_line,nullptr);
        const auto& g=*session.gs();const auto& d=*session.dma();
        std::printf("GRAPHICS ELF DMA transfers=%llu qwords=%llu; GS packets=%llu prim=%llu pixels=%llu hash=%08x zhash=%08x\n",(unsigned long long)d.transfers(),(unsigned long long)d.qwords(),(unsigned long long)g.packets(),(unsigned long long)g.primitives(),(unsigned long long)g.pixel_writes(),g.checksum(),g.depth_checksum());
        if(argc==4&&!write_graphics_ppm(g,argv[3],error)){std::fprintf(stderr,"IMAGE ERROR: %s\n",error.c_str());return 1;}
        if(check){const bool ok=verify_compiled_homebrew(cpu,g,d);std::puts(ok?"COMPILED HOMEBREW PASS":"COMPILED HOMEBREW FAIL");return ok?0:1;}
        std::puts("GRAPHICS ELF STOP (no compatibility verdict)");return cpu.stop==Stop::Break?0:1;
    }
    if(argc==2 && !std::strcmp(argv[1],"--gif-frame24-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_frame24_tests(cpu,g,print_line,nullptr,738);return s.total==24 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-copy24-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_copy24_tests(cpu,g,print_line,nullptr,713);return s.total==25 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-image24-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_image24_tests(cpu,g,print_line,nullptr,687);return s.total==26 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-texa-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_texa_tests(cpu,g,print_line,nullptr,661);return s.total==26 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-direction-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_direction_tests(cpu,g,print_line,nullptr,637);return s.total==24 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-copy-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_copy_tests(cpu,g,print_line,nullptr,613);return s.total==24 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-prmode-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_prmode_tests(cpu,g,print_line,nullptr,589);return s.total==24 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-scanmask-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_scanmask_tests(cpu,g,print_line,nullptr,568);return s.total==21 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-xyzf-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_xyzf_tests(cpu,g,print_line,nullptr,545);return s.total==23 && s.passed==s.total ? 0:1;}
    if(argc==2 && !std::strcmp(argv[1],"--gif-fog-selftest")){auto g=std::make_shared<GifGs>();auto s=gif_fog_tests(cpu,g,print_line,nullptr,521);return s.total==24 && s.passed==s.total ? 0:1;}
    if(argc>1 && (!std::strcmp(argv[1],"--gif-dma-selftest") || !std::strcmp(argv[1],"--gif-dma-smoke") || !std::strcmp(argv[1],"--gif-chain-smoke") || !std::strcmp(argv[1],"--gif-callret-smoke"))) {
        if(argc!=2){std::fputs("Usage: vitasx2_host --gif-dma-selftest|--gif-dma-smoke|--gif-chain-smoke|--gif-callret-smoke\n",stderr);return 1;}
        if(!std::strcmp(argv[1],"--gif-dma-selftest"))return gif_dma_self_tests(cpu,print_line,nullptr) ? 0:1;
        if(!std::strcmp(argv[1],"--gif-chain-smoke"))return gif_chain_smoke(cpu,std::make_shared<GifGs>(),print_line,nullptr) ? 0:1;
        if(!std::strcmp(argv[1],"--gif-callret-smoke"))return gif_callret_smoke(cpu,std::make_shared<GifGs>(),print_line,nullptr) ? 0:1;
        return gif_dma_smoke(cpu,std::make_shared<GifGs>(),print_line,nullptr) ? 0:1;
    }
    if(argc>1 && (!std::strcmp(argv[1],"--gif-selftest") || !std::strcmp(argv[1],"--gif-smoke") || !std::strcmp(argv[1],"--gif-ppm") || !std::strcmp(argv[1],"--gif-packed-smoke") || !std::strcmp(argv[1],"--gif-packed-ppm") || !std::strcmp(argv[1],"--gif-reglist-smoke") || !std::strcmp(argv[1],"--gif-reglist-ppm") || !std::strcmp(argv[1],"--gif-triangle-smoke") || !std::strcmp(argv[1],"--gif-triangle-ppm") || !std::strcmp(argv[1],"--gif-gouraud-smoke") || !std::strcmp(argv[1],"--gif-gouraud-ppm") || !std::strcmp(argv[1],"--gif-strip-fan-smoke") || !std::strcmp(argv[1],"--gif-strip-fan-ppm") || !std::strcmp(argv[1],"--gif-adc-smoke") || !std::strcmp(argv[1],"--gif-adc-ppm") || !std::strcmp(argv[1],"--gif-line-smoke") || !std::strcmp(argv[1],"--gif-line-ppm") || !std::strcmp(argv[1],"--gif-blend-smoke") || !std::strcmp(argv[1],"--gif-blend-ppm") || !std::strcmp(argv[1],"--gif-alpha-test-smoke") || !std::strcmp(argv[1],"--gif-alpha-test-ppm") || !std::strcmp(argv[1],"--gif-destination-alpha-smoke") || !std::strcmp(argv[1],"--gif-destination-alpha-ppm") || !std::strcmp(argv[1],"--gif-depth-smoke") || !std::strcmp(argv[1],"--gif-depth-ppm") || !std::strcmp(argv[1],"--gif-texture-smoke") || !std::strcmp(argv[1],"--gif-texture-ppm") || !std::strcmp(argv[1],"--gif-tfx-smoke") || !std::strcmp(argv[1],"--gif-tfx-ppm") || !std::strcmp(argv[1],"--gif-address-smoke") || !std::strcmp(argv[1],"--gif-address-ppm") || !std::strcmp(argv[1],"--gif-uv-smoke") || !std::strcmp(argv[1],"--gif-uv-ppm") || !std::strcmp(argv[1],"--gif-filter-smoke") || !std::strcmp(argv[1],"--gif-filter-ppm") || !std::strcmp(argv[1],"--gif-textured-triangle-smoke") || !std::strcmp(argv[1],"--gif-frame24-smoke") || !std::strcmp(argv[1],"--gif-frame24-ppm") || !std::strcmp(argv[1],"--gif-copy24-smoke") || !std::strcmp(argv[1],"--gif-copy24-ppm") || !std::strcmp(argv[1],"--gif-image24-smoke") || !std::strcmp(argv[1],"--gif-image24-ppm") || !std::strcmp(argv[1],"--gif-texa-smoke") || !std::strcmp(argv[1],"--gif-texa-ppm") || !std::strcmp(argv[1],"--gif-direction-smoke") || !std::strcmp(argv[1],"--gif-direction-ppm") || !std::strcmp(argv[1],"--gif-copy-smoke") || !std::strcmp(argv[1],"--gif-copy-ppm") || !std::strcmp(argv[1],"--gif-prmode-smoke") || !std::strcmp(argv[1],"--gif-prmode-ppm") || !std::strcmp(argv[1],"--gif-scanmask-smoke") || !std::strcmp(argv[1],"--gif-scanmask-ppm") || !std::strcmp(argv[1],"--gif-xyzf-smoke") || !std::strcmp(argv[1],"--gif-xyzf-ppm") || !std::strcmp(argv[1],"--gif-fog-smoke") || !std::strcmp(argv[1],"--gif-fog-ppm") || !std::strcmp(argv[1],"--gif-size-smoke") || !std::strcmp(argv[1],"--gif-size-ppm") || !std::strcmp(argv[1],"--gif-textured-line-smoke") || !std::strcmp(argv[1],"--gif-textured-line-ppm") || !std::strcmp(argv[1],"--gif-textured-triangle-ppm"))) {
        const bool frame24=!std::strcmp(argv[1],"--gif-frame24-smoke") || !std::strcmp(argv[1],"--gif-frame24-ppm");
        const bool copy24=!std::strcmp(argv[1],"--gif-copy24-smoke") || !std::strcmp(argv[1],"--gif-copy24-ppm");
        const bool image24=!std::strcmp(argv[1],"--gif-image24-smoke") || !std::strcmp(argv[1],"--gif-image24-ppm");
        const bool texa=!std::strcmp(argv[1],"--gif-texa-smoke") || !std::strcmp(argv[1],"--gif-texa-ppm");
        const bool directions=!std::strcmp(argv[1],"--gif-direction-smoke") || !std::strcmp(argv[1],"--gif-direction-ppm");
        const bool copies=!std::strcmp(argv[1],"--gif-copy-smoke") || !std::strcmp(argv[1],"--gif-copy-ppm");
        const bool prmode=!std::strcmp(argv[1],"--gif-prmode-smoke") || !std::strcmp(argv[1],"--gif-prmode-ppm");
        const bool scanmask=!std::strcmp(argv[1],"--gif-scanmask-smoke") || !std::strcmp(argv[1],"--gif-scanmask-ppm");
        const bool xyzf=!std::strcmp(argv[1],"--gif-xyzf-smoke") || !std::strcmp(argv[1],"--gif-xyzf-ppm");
        const bool fog=!std::strcmp(argv[1],"--gif-fog-smoke") || !std::strcmp(argv[1],"--gif-fog-ppm");
        const bool sizes=!std::strcmp(argv[1],"--gif-size-smoke") || !std::strcmp(argv[1],"--gif-size-ppm");
        const bool texline=!std::strcmp(argv[1],"--gif-textured-line-smoke") || !std::strcmp(argv[1],"--gif-textured-line-ppm");
        const bool textured=!std::strcmp(argv[1],"--gif-textured-triangle-smoke") || !std::strcmp(argv[1],"--gif-textured-triangle-ppm");
        const bool filter=!std::strcmp(argv[1],"--gif-filter-smoke") || !std::strcmp(argv[1],"--gif-filter-ppm");
        const bool uv=!std::strcmp(argv[1],"--gif-uv-smoke") || !std::strcmp(argv[1],"--gif-uv-ppm");
        const bool address=!std::strcmp(argv[1],"--gif-address-smoke") || !std::strcmp(argv[1],"--gif-address-ppm");
        const bool tfx=!std::strcmp(argv[1],"--gif-tfx-smoke") || !std::strcmp(argv[1],"--gif-tfx-ppm");
        const bool texture=!std::strcmp(argv[1],"--gif-texture-smoke") || !std::strcmp(argv[1],"--gif-texture-ppm");
        const bool depth=!std::strcmp(argv[1],"--gif-depth-smoke") || !std::strcmp(argv[1],"--gif-depth-ppm");
        const bool destination_alpha=!std::strcmp(argv[1],"--gif-destination-alpha-smoke") || !std::strcmp(argv[1],"--gif-destination-alpha-ppm");
        const bool alpha_test=!std::strcmp(argv[1],"--gif-alpha-test-smoke") || !std::strcmp(argv[1],"--gif-alpha-test-ppm");
        const bool blend=!std::strcmp(argv[1],"--gif-blend-smoke") || !std::strcmp(argv[1],"--gif-blend-ppm");
        const bool lines=!std::strcmp(argv[1],"--gif-line-smoke") || !std::strcmp(argv[1],"--gif-line-ppm");
        const bool adc=!std::strcmp(argv[1],"--gif-adc-smoke") || !std::strcmp(argv[1],"--gif-adc-ppm");
        const bool strips=!std::strcmp(argv[1],"--gif-strip-fan-smoke") || !std::strcmp(argv[1],"--gif-strip-fan-ppm");
        const bool dump=!std::strcmp(argv[1],"--gif-frame24-ppm") || !std::strcmp(argv[1],"--gif-copy24-ppm") ||!std::strcmp(argv[1],"--gif-image24-ppm") ||!std::strcmp(argv[1],"--gif-texa-ppm") ||!std::strcmp(argv[1],"--gif-direction-ppm") ||!std::strcmp(argv[1],"--gif-copy-ppm") ||!std::strcmp(argv[1],"--gif-prmode-ppm") ||!std::strcmp(argv[1],"--gif-scanmask-ppm") ||!std::strcmp(argv[1],"--gif-xyzf-ppm") ||!std::strcmp(argv[1],"--gif-fog-ppm") ||!std::strcmp(argv[1],"--gif-size-ppm") ||!std::strcmp(argv[1],"--gif-textured-line-ppm") ||!std::strcmp(argv[1],"--gif-textured-triangle-ppm") || !std::strcmp(argv[1],"--gif-filter-ppm") || !std::strcmp(argv[1],"--gif-uv-ppm") || !std::strcmp(argv[1],"--gif-address-ppm") || !std::strcmp(argv[1],"--gif-tfx-ppm") || !std::strcmp(argv[1],"--gif-texture-ppm") || !std::strcmp(argv[1],"--gif-depth-ppm") || !std::strcmp(argv[1],"--gif-destination-alpha-ppm") || !std::strcmp(argv[1],"--gif-alpha-test-ppm") || !std::strcmp(argv[1],"--gif-ppm") || !std::strcmp(argv[1],"--gif-packed-ppm") || !std::strcmp(argv[1],"--gif-reglist-ppm") || !std::strcmp(argv[1],"--gif-triangle-ppm") || !std::strcmp(argv[1],"--gif-gouraud-ppm") || !std::strcmp(argv[1],"--gif-strip-fan-ppm") || !std::strcmp(argv[1],"--gif-adc-ppm") || !std::strcmp(argv[1],"--gif-line-ppm") || !std::strcmp(argv[1],"--gif-blend-ppm");
        const bool gouraud=!std::strcmp(argv[1],"--gif-gouraud-smoke") || !std::strcmp(argv[1],"--gif-gouraud-ppm");
        const bool triangle=!std::strcmp(argv[1],"--gif-triangle-smoke") || !std::strcmp(argv[1],"--gif-triangle-ppm");
        const bool reglist=!std::strcmp(argv[1],"--gif-reglist-smoke") || !std::strcmp(argv[1],"--gif-reglist-ppm");
        const bool packed=!std::strcmp(argv[1],"--gif-packed-smoke") || !std::strcmp(argv[1],"--gif-packed-ppm");
        if(argc!=(dump ? 3:2)){std::fputs("Usage: vitasx2_host --gif-selftest|--gif-smoke|--gif-ppm FILE|--gif-packed-smoke|--gif-packed-ppm FILE|--gif-reglist-smoke|--gif-reglist-ppm FILE|--gif-triangle-smoke|--gif-triangle-ppm FILE|--gif-gouraud-smoke|--gif-gouraud-ppm FILE|--gif-strip-fan-smoke|--gif-strip-fan-ppm FILE|--gif-adc-smoke|--gif-adc-ppm FILE|--gif-line-smoke|--gif-line-ppm FILE|--gif-blend-smoke|--gif-blend-ppm FILE|--gif-alpha-test-smoke|--gif-alpha-test-ppm FILE|--gif-destination-alpha-smoke|--gif-destination-alpha-ppm FILE|--gif-depth-smoke|--gif-depth-ppm FILE|--gif-texture-smoke|--gif-texture-ppm FILE|--gif-tfx-smoke|--gif-tfx-ppm FILE|--gif-address-smoke|--gif-address-ppm FILE|--gif-uv-smoke|--gif-uv-ppm FILE|--gif-filter-smoke|--gif-filter-ppm FILE|--gif-textured-triangle-smoke|--gif-textured-triangle-ppm FILE|--gif-textured-line-smoke|--gif-textured-line-ppm FILE|--gif-size-smoke|--gif-size-ppm FILE|--gif-fog-smoke|--gif-fog-ppm FILE|--gif-xyzf-smoke|--gif-xyzf-ppm FILE|--gif-scanmask-smoke|--gif-scanmask-ppm FILE|--gif-prmode-smoke|--gif-prmode-ppm FILE|--gif-copy-smoke|--gif-copy-ppm FILE|--gif-direction-smoke|--gif-direction-ppm FILE|--gif-texa-smoke|--gif-texa-ppm FILE|--gif-image24-smoke|--gif-image24-ppm FILE|--gif-copy24-smoke|--gif-copy24-ppm FILE|--gif-frame24-smoke|--gif-frame24-ppm FILE\n",stderr);return 1;}
        if(!std::strcmp(argv[1],"--gif-selftest"))return gif_self_tests(cpu,print_line,nullptr) ? 0:1;
        auto device=std::make_shared<GifGs>();
        const bool ok=frame24 ? gif_frame24_smoke(cpu,device,print_line,nullptr):copy24 ? gif_copy24_smoke(cpu,device,print_line,nullptr):image24 ? gif_image24_smoke(cpu,device,print_line,nullptr):texa ? gif_texa_smoke(cpu,device,print_line,nullptr):directions ? gif_direction_smoke(cpu,device,print_line,nullptr):copies ? gif_copy_smoke(cpu,device,print_line,nullptr):prmode ? gif_prmode_smoke(cpu,device,print_line,nullptr):scanmask ? gif_scanmask_smoke(cpu,device,print_line,nullptr):xyzf ? gif_xyzf_smoke(cpu,device,print_line,nullptr):fog ? gif_fog_smoke(cpu,device,print_line,nullptr):sizes ? gif_size_smoke(cpu,device,print_line,nullptr):texline ? gif_textured_line_smoke(cpu,device,print_line,nullptr):textured ? gif_textured_triangle_smoke(cpu,device,print_line,nullptr):filter ? gif_filter_smoke(cpu,device,print_line,nullptr):uv ? gif_uv_smoke(cpu,device,print_line,nullptr):address ? gif_address_smoke(cpu,device,print_line,nullptr):tfx ? gif_tfx_smoke(cpu,device,print_line,nullptr):texture ? gif_texture_smoke(cpu,device,print_line,nullptr):depth ? gif_depth_smoke(cpu,device,print_line,nullptr):destination_alpha ? gif_destination_alpha_smoke(cpu,device,print_line,nullptr):alpha_test ? gif_alpha_test_smoke(cpu,device,print_line,nullptr):blend ? gif_blend_smoke(cpu,device,print_line,nullptr):lines ? gif_line_smoke(cpu,device,print_line,nullptr):adc ? gif_adc_smoke(cpu,device,print_line,nullptr):strips ? gif_strip_fan_smoke(cpu,device,print_line,nullptr):gouraud ? gif_gouraud_smoke(cpu,device,print_line,nullptr):triangle ? gif_triangle_smoke(cpu,device,print_line,nullptr):reglist ? gif_reglist_smoke(cpu,device,print_line,nullptr):packed ? gif_packed_smoke(cpu,device,print_line,nullptr):gif_smoke(cpu,device,print_line,nullptr);
        if(!ok)return 1;
        if(dump){FILE* fp=std::fopen(argv[2],"wb");if(!fp)return 1;
            bool ok=std::fprintf(fp,"P6\n64 64\n255\n")>0;
            for(u32 p:device->pixels()){const u8 rgb[]={u8(p),u8(p>>8),u8(p>>16)};ok &= std::fwrite(rgb,1,3,fp)==3;}
            ok &= std::fclose(fp)==0;if(!ok)return 1;
        }
        return 0;
    }
    if(argc>1 && (!std::strcmp(argv[1],"--sif-selftest") || !std::strcmp(argv[1],"--sif-smoke") || !std::strcmp(argv[1],"--sif-irq-smoke") || !std::strcmp(argv[1],"--sif-runner-smoke"))) {
        if(argc!=2){std::fputs("Usage: vitasx2_host --sif-selftest|--sif-smoke|--sif-irq-smoke|--sif-runner-smoke\n",stderr);return 1;}
        if(!std::strcmp(argv[1],"--sif-selftest"))return sif_self_tests(cpu,print_line,nullptr) ? 0 : 1;
        IopCpu iop;if(!iop.ready())return 1;
        if(!std::strcmp(argv[1],"--sif-runner-smoke"))return sif_runner_smoke(cpu,iop,print_line,nullptr) ? 0:1;
        return (!std::strcmp(argv[1],"--sif-irq-smoke") ? sif_irq_smoke(cpu,iop,print_line,nullptr) : sif_smoke(cpu,iop,print_line,nullptr)) ? 0 : 1;
    }
    if(argc>1 && (!std::strcmp(argv[1],"--iop-elf") || !std::strcmp(argv[1],"--iop-elf-check"))) {
        const bool check=!std::strcmp(argv[1],"--iop-elf-check");
        if(argc!=3){std::fputs("Usage: vitasx2_host --iop-elf|--iop-elf-check FILE\n",stderr);return 1;}
        IopCpu iop;std::string error;
        if(!load_elf_file(iop,argv[2],error)){std::fprintf(stderr,"IOP ELF REJECTED: %s\n",error.c_str());return 1;}
        std::printf("IOP ELF loaded entry=%08x; static MIPS-I lab, no IRX/BIOS\n",iop.pc);
        iop.run(1000000);report_iop(iop,print_line,nullptr);
        if(check){const bool ok=verify_iop_elf_smoke(iop);std::puts(ok ? "IOP ELF SMOKE PASS":"IOP ELF SMOKE FAIL");return ok ? 0:1;}
        std::puts("IOP ELF STOP");return iop.stop==Stop::Break ? 0:1;
    }
    if(argc>1 && !std::strcmp(argv[1],"--iop-local-smoke")) {
        if(argc!=2){std::fputs("Usage: vitasx2_host --iop-local-smoke\n",stderr);return 1;}
        IopCpu iop;if(!iop.ready())return 1;
        prepare_iop_local_smoke(iop);iop.run(1000);report_iop(iop,print_line,nullptr);
        const bool ok=verify_iop_local_smoke(iop);std::puts(ok ? "IOP LOCAL SMOKE PASS" : "IOP LOCAL SMOKE FAIL");return ok ? 0:1;
    }
    if(argc>1 && !std::strcmp(argv[1],"--iop-merge-smoke")) {
        if(argc!=2){std::fputs("Usage: vitasx2_host --iop-merge-smoke\n",stderr);return 1;}
        IopCpu iop;if(!iop.ready())return 1;
        prepare_iop_merge_smoke(iop);iop.run(1000);report_iop(iop,print_line,nullptr);
        const bool ok=verify_iop_merge_smoke(iop);std::puts(ok ? "IOP MERGE SMOKE PASS" : "IOP MERGE SMOKE FAIL");return ok ? 0 : 1;
    }
    if(argc>1 && (!std::strcmp(argv[1],"--iop-boot-smoke") || !std::strcmp(argv[1],"--iop-boot-file-check"))) {
        const bool file=!std::strcmp(argv[1],"--iop-boot-file-check");
        if(argc!=(file ? 3 : 2)){std::fputs("Usage: vitasx2_host --iop-boot-smoke | --iop-boot-file-check FILE\n",stderr);return 1;}
        IopCpu iop;std::string error;
        const bool ready=file ? load_rom_file(iop,argv[2],error) && iop.reset_boot() : prepare_iop_boot_smoke(iop);
        if(!ready){std::fprintf(stderr,"IOP ROM REJECTED: %s\n",error.c_str());return 1;}
        std::printf("IOP BOOT entry=%08x Status=%08x PRId=%08x (limited reset profile)\n",iop.pc,iop.cp0.status,IopCpu::prid);
        iop.run(1000000);report_iop(iop,print_line,nullptr);
        const bool ok=verify_iop_boot_smoke(iop);std::puts(ok ? "IOP BOOT ROM PASS" : "IOP BOOT ROM FAIL");return ok ? 0 : 1;
    }
    if(argc>1 && (!std::strcmp(argv[1],"--iop-selftest") || !std::strcmp(argv[1],"--iop-smoke") || !std::strcmp(argv[1],"--iop-system-smoke") || !std::strcmp(argv[1],"--iop-interrupt-smoke"))) {
        if(argc!=2){std::fputs("Usage: vitasx2_host --iop-selftest|--iop-smoke|--iop-system-smoke|--iop-interrupt-smoke\n",stderr);return 1;}
        if(!std::strcmp(argv[1],"--iop-selftest"))return iop_self_tests(cpu,print_line,nullptr) ? 0 : 1;
        IopCpu iop;if(!iop.ready()){std::fputs("IOP RAM allocation failed\n",stderr);return 1;}
        if(!std::strcmp(argv[1],"--iop-interrupt-smoke")) {
            prepare_iop_interrupt_smoke(iop);iop.run(10000);report_iop(iop,print_line,nullptr);
            const bool ok=verify_iop_interrupt_smoke(iop);std::puts(ok ? "IOP IRQ SMOKE PASS" : "IOP IRQ SMOKE FAIL");return ok ? 0 : 1;
        }
        const bool system_smoke=!std::strcmp(argv[1],"--iop-system-smoke");
        if(system_smoke)prepare_iop_system_smoke(iop);else prepare_iop_smoke(iop);
        iop.run(10000);report_iop(iop,print_line,nullptr);
        const bool ok=system_smoke ? verify_iop_system_smoke(iop) : verify_iop_smoke(iop);
        std::puts(system_smoke ? (ok ? "IOP SYSTEM SMOKE PASS" : "IOP SYSTEM SMOKE FAIL") : (ok ? "IOP SMOKE PASS" : "IOP SMOKE FAIL"));return ok ? 0 : 1;
    }
    if (argc < 2 || !std::strcmp(argv[1], "--selftest")) return self_tests(cpu, print_line, nullptr) ? 0 : 1;
    const bool benchmark = !std::strcmp(argv[1], "--benchmark");
    const bool smoke = !std::strcmp(argv[1], "--smoke-check");
    const bool extended = !std::strcmp(argv[1], "--extended-check");
    const bool system = !std::strcmp(argv[1], "--system-check");
    const bool packed = !std::strcmp(argv[1], "--packed-check");
    const bool accumulator = !std::strcmp(argv[1], "--accumulator-check");
    const bool cop1 = !std::strcmp(argv[1], "--cop1-check");
    const bool convert = !std::strcmp(argv[1], "--convert-check");
    const bool arithmetic = !std::strcmp(argv[1], "--arithmetic-check");
    const bool divide_unit = !std::strcmp(argv[1], "--divide-unit-check");
    const bool composed = !std::strcmp(argv[1], "--composed-check");
    const bool horizontal = !std::strcmp(argv[1], "--horizontal-check");
    const bool word_mac = !std::strcmp(argv[1], "--word-mac-check");
    const bool rom_vector = !std::strcmp(argv[1], "--rom-vector-check");
    const bool control = !std::strcmp(argv[1], "--control-check");
    const bool intc_lanes = !std::strcmp(argv[1], "--intc-lanes-check");
    const bool interrupt = !std::strcmp(argv[1], "--interrupt-check");
    const bool intc = !std::strcmp(argv[1], "--intc-check");
    const bool vectors = !std::strcmp(argv[1], "--vectors");
    const bool path_option = smoke || extended || system || packed || accumulator || cop1 || convert || arithmetic || divide_unit || composed || horizontal || word_mac || rom_vector || control || intc || interrupt || intc_lanes || vectors;
    if (path_option && argc != 3) {
        std::fputs("Usage: vitasx2_host --smoke-check|--extended-check|--system-check|--packed-check|--accumulator-check|--cop1-check|--convert-check|--arithmetic-check|--divide-unit-check|--composed-check|--horizontal-check|--word-mac-check|--rom-vector-check|--control-check|--intc-check|--interrupt-check|--intc-lanes-check|--vectors FILE\n", stderr); return 1;
    }
    if (benchmark) return benchmark_series(cpu);
    const bool rom_probe=!std::strcmp(argv[1],"--rom-probe"),boot_file=!std::strcmp(argv[1],"--boot-file-check");
    if (rom_probe || boot_file) {
        if(argc!=3){std::fputs("Usage: vitasx2_host --rom-probe|--boot-file-check FILE\n",stderr);return 1;}
        std::string error;
        if(!load_rom_file(cpu,argv[2],error) || !cpu.reset_boot()) {
            std::fprintf(stderr,"ROM REJECTED: %s\n",error.c_str());return 1;
        }
        std::printf("ROM FILE loaded: 4194304 bytes; entry=%08x Status=%08x FCR31=%08x\n",cpu.pc,cpu.cp0.status,cpu.fcr31);
        cpu.run(1000000);report_cpu(cpu,print_line,nullptr);
        if(boot_file){const bool ok=verify_boot_test(cpu);std::puts(ok ? "BOOT ROM PASS" : "BOOT ROM FAIL");return ok ? 0 : 1;}
        std::puts("ROM PROBE STOP (diagnostic execution; no compatibility verdict)");
        return cpu.stop==Stop::Break ? 0 : 1;
    }
    if (!std::strcmp(argv[1], "--boot-smoke")) {
        if (argc!=2 || !prepare_boot_test(cpu)) {
            std::fputs("Boot fixture setup failed; usage: vitasx2_host --boot-smoke\n",stderr); return 1;
        }
        std::printf("BOOT ROM entry=%08x Status=%08x FCR31=%08x (limited reset profile)\n",cpu.pc,cpu.cp0.status,cpu.fcr31);
        cpu.run(1000000);report_cpu(cpu,print_line,nullptr);
        const bool ok=verify_boot_test(cpu);std::puts(ok ? "BOOT ROM PASS" : "BOOT ROM FAIL");return ok ? 0 : 1;
    }
    {
        std::string error;
        if (!load_elf_file(cpu, path_option ? argv[2] : argv[1], error)) {
            std::fprintf(stderr, "ELF rejected: %s\n", error.c_str()); return 1;
        }
    }
    if (system || vectors) cpu.exception_mode = ExceptionMode::Vector;
    if ((rom_vector || intc || interrupt || intc_lanes) && !configure_bundled(cpu, intc_lanes ? BundledProgram::IntcLanes : interrupt ? BundledProgram::Interrupt : intc ? BundledProgram::Intc : BundledProgram::RomVector)) {
        std::fputs("Synthetic ROM allocation failed\n", stderr); return 1;
    }
    const auto begin = std::chrono::steady_clock::now();
    cpu.run(1000000);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    report_cpu(cpu, print_line, nullptr);
    std::printf("Elapsed=%.6f s Guest MIPS=%.3f (not game FPS)\n", seconds,
        seconds > 0 ? double(cpu.instructions) / seconds / 1e6 : 0);
    if (smoke || extended || system || packed || accumulator || cop1 || convert || arithmetic || divide_unit || composed || horizontal || word_mac || rom_vector || control || intc || interrupt || intc_lanes) {
        const bool ok = verify_bundled(cpu, smoke ? BundledProgram::Smoke : system ? BundledProgram::System
            : intc_lanes ? BundledProgram::IntcLanes : interrupt ? BundledProgram::Interrupt : intc ? BundledProgram::Intc : control ? BundledProgram::Control : rom_vector ? BundledProgram::RomVector : word_mac ? BundledProgram::WordMac : horizontal ? BundledProgram::Horizontal : composed ? BundledProgram::Composed : divide_unit ? BundledProgram::DivideUnit : arithmetic ? BundledProgram::Arithmetic : convert ? BundledProgram::Convert : cop1 ? BundledProgram::Cop1 : accumulator ? BundledProgram::Accumulator : packed ? BundledProgram::Packed : BundledProgram::Extended);
        std::puts(ok ? "BUNDLED ELF PASS" : "BUNDLED ELF FAIL");
        return ok ? 0 : 1;
    }
    return cpu.stop == Stop::Break ? 0 : 1;
}

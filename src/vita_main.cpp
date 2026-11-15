// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/mmu_lab.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/sif_diagnostics.hpp"
#include "vitasx2/gif_diagnostics.hpp"
#include "vitasx2/gif_dma_diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/sdk_session.hpp"
#include "vitasx2/gs_present.hpp"
#include "vitasx2/rom.hpp"
#include "debugScreen.h"

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <array>

extern "C" { unsigned int _newlib_heap_size_user = 64 * 1024 * 1024; }

namespace {
constexpr const char* log_path = "ux0:data/VITASX2/test-0.100.0.log";
FILE* log_file = nullptr;
bool external_vectors = false;

void log_only(const char* text) {
    if (log_file) { std::fprintf(log_file, "%s\n", text); std::fflush(log_file); }
}

void line(void*, const char* text) {
    psvDebugScreenPrintf("%s\n", text);
    log_only(text);
}
void test_line(void*, const char* text) {
    // Keep all per-group results in the file; fit the summary/failures on Vita's screen.
    if (std::strncmp(text, "PASS ", 5) == 0) log_only(text);
    else line(nullptr, text);
}
void heading(const char* mode) {
    psvDebugScreenPuts("\033[0m\033[2J\033[H");
    line(nullptr, "VITASX2 EE LAB 0.100.0 - PCSX2 integer/MMI/COP1 operations on ARMv7");
    line(nullptr, "32 MiB RAM + 16 KiB scratchpad; CP0 subset; no full PS2 system yet.");
    line(nullptr, mode);
    line(nullptr, "");
}
void controls() {
    line(nullptr, "");
    line(nullptr, "CROSS: optional tests  CIRCLE: benchmark  TRIANGLE: seventeen EE ELFs");
    line(nullptr, "SQUARE: ux0:data/VITASX2/test.elf   START: exit");
    line(nullptr, "L: built-in boot ROM (no BIOS file needed)");
    line(nullptr, "DOWN: IOP ELF/stack/IRQ tests and SIF execution (no BIOS needed)");
    line(nullptr, "UP: ROM probe ux0:data/VITASX2/boot.rom");
    line(nullptr, "RIGHT: IOP ELF ux0:data/VITASX2/iop.elf   R+RIGHT: native MMU lab");
    line(nullptr, "LEFT: compiled C homebrew.elf (64x64)   R+LEFT: bundled SDK Hello World");
    line(nullptr, external_vectors ? "R: external exceptions = VECTOR HANDLER" : "R: external exceptions = DIAGNOSTIC STOP");
    line(nullptr, "Log: ux0:data/VITASX2/test-0.100.0.log (all individual test results)");
    if (!log_file) psvDebugScreenPrintf("LOG ERROR: could not open log file. Take a screenshot.\n");
}
vitasx2::u64 run(vitasx2::Cpu& cpu, bool benchmark, bool quiet = false) {
    using namespace vitasx2;
    const u64 start = sceKernelGetSystemTimeWide();
    const u64 limit = benchmark ? 1500000 : 1000000;
    while (cpu.instructions < limit && (cpu.stop == Stop::Running || cpu.stop == Stop::Budget)) {
        cpu.run(4096 < limit - cpu.instructions ? 4096 : limit - cpu.instructions);
        SceCtrlData pad{};
        if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0 && (pad.buttons & SCE_CTRL_SELECT)) {
            cpu.stop = Stop::Cancelled; break;
        }
        sceKernelDelayThread(0); // allow the system to schedule other threads
    }
    const u64 elapsed = sceKernelGetSystemTimeWide() - start;
    if (quiet) return elapsed;
    report_cpu(cpu, line, nullptr);
    char text[180];
    std::snprintf(text, sizeof(text), "Time=%llu us  Guest MIPS=%.3f (not game FPS)",
        static_cast<unsigned long long>(elapsed), elapsed ? double(cpu.instructions) / double(elapsed) : 0.0);
    line(nullptr, text);
    if (benchmark) line(nullptr, verify_benchmark(cpu) ? "BENCHMARK PASS" : "BENCHMARK FAIL / CANCELLED");
    return elapsed;
}
void benchmark_suite(vitasx2::Cpu& cpu) {
    using namespace vitasx2;
    heading("Integer benchmark: warm-up + five timed runs. SELECT cancels.");
    line(nullptr,"Warm-up (excluded from timing summary)...");
    prepare_benchmark(cpu); run(cpu,true,true);
    if (!verify_benchmark(cpu)) {
        report_cpu(cpu,line,nullptr); line(nullptr,"BENCHMARK FAIL / CANCELLED during warm-up"); return;
    }
    std::array<u64,5> times{};
    char text[200];
    for (unsigned n=0;n<times.size();++n) {
        prepare_benchmark(cpu); times[n]=run(cpu,true,true);
        if (!verify_benchmark(cpu) || !times[n]) {
            report_cpu(cpu,line,nullptr); line(nullptr,"BENCHMARK FAIL / CANCELLED; no complete series"); return;
        }
        std::snprintf(text,sizeof(text),"BENCHMARK RUN %u Time=%llu us Guest MIPS=%.3f",n+1,
            static_cast<unsigned long long>(times[n]),double(cpu.instructions)/double(times[n]));
        line(nullptr,text);
    }
    report_cpu(cpu,line,nullptr);
    std::sort(times.begin(),times.end());
    std::snprintf(text,sizeof(text),"BENCHMARK SERIES runs=5 median=%llu us min=%llu us max=%llu us",
        static_cast<unsigned long long>(times[2]),static_cast<unsigned long long>(times.front()),
        static_cast<unsigned long long>(times.back()));
    line(nullptr,text);
    std::snprintf(text,sizeof(text),"Guest MIPS median=%.3f range=%.3f..%.3f (not game FPS)",
        double(cpu.instructions)/double(times[2]),double(cpu.instructions)/double(times.back()),
        double(cpu.instructions)/double(times.front()));
    line(nullptr,text); line(nullptr,"BENCHMARK PASS");
}
bool display_graphics(const vitasx2::GifGs& device) {
    SceDisplayFrameBuf frame{};frame.size=sizeof(frame);
    constexpr unsigned scale=4,x0=352,y0=160;
    if(sceDisplayGetFrameBuf(&frame,SCE_DISPLAY_SETBUF_IMMEDIATE)<0 || !frame.base || frame.pixelformat!=0
        || frame.width<x0+64*scale || frame.height<y0+64*scale || frame.pitch<frame.width)return false;
    auto* screen=static_cast<vitasx2::u32*>(frame.base);
    for(unsigned y=0;y<64*scale;++y)for(unsigned x=0;x<64*scale;++x)
        screen[(y0+y)*frame.pitch+x0+x]=device.pixels()[(y/scale)*64+x/scale];
    sceDisplayWaitVblankStart();return true;
}
void run_elf(vitasx2::Cpu& cpu,const char* path,bool compiled_homebrew=false) {
    heading(path);std::string error;vitasx2::GraphicsElfSession session(cpu);
    const auto mode=external_vectors?vitasx2::ExceptionMode::Vector:vitasx2::ExceptionMode::Stop;
    if(!session.load_file(path,mode,error)){line(nullptr,"ELF REJECTED");line(nullptr,error.c_str());controls();return;}
    line(nullptr,"External ELF + GIF/DMA loaded; fixed 64x64 GS, no kernel services.");
    line(nullptr,"SELECT cancels; limit 1,000,000 instructions.");run(cpu,false);
    const auto& g=*session.gs();const auto& d=*session.dma();char text[250];
    std::snprintf(text,sizeof(text),"GRAPHICS ELF DMA transfers=%llu qwords=%llu; GS packets=%llu prim=%llu pixels=%llu hash=%08x zhash=%08x",
        (unsigned long long)d.transfers(),(unsigned long long)d.qwords(),(unsigned long long)g.packets(),(unsigned long long)g.primitives(),(unsigned long long)g.pixel_writes(),g.checksum(),g.depth_checksum());line(nullptr,text);
    if(compiled_homebrew)line(nullptr,vitasx2::verify_compiled_homebrew(cpu,g,d)?"COMPILED HOMEBREW PASS":"COMPILED HOMEBREW FAIL");
    else line(nullptr,"GRAPHICS ELF STOP (no compatibility verdict)");
    if(g.pixel_writes()){
        if(!display_graphics(g)){line(nullptr,"GRAPHICS DISPLAY FAIL: framebuffer access");controls();return;}
        line(nullptr,"GRAPHICS DISPLAY READY: external ELF framebuffer");
        int x=0,y=480;psvDebugScreenSetCoordsXY(&x,&y);line(nullptr,"LEFT: compiled ELF / SQUARE: test.elf / START: exit");
    }else controls();
}
void mmu_demo(vitasx2::Cpu& cpu){
    using namespace vitasx2;
    heading("Native EE MMU lab: guest TLB + exception handlers; no HLE/BIOS");
    if(!prepare_mmu_lab(cpu)){line(nullptr,"NATIVE MMU LOAD FAIL");controls();return;}
    const u64 start=sceKernelGetSystemTimeWide();u64 remaining=4096;
    while(remaining&&(cpu.stop==Stop::Running||cpu.stop==Stop::Budget)){
        const u64 chunk=std::min<u64>(32,remaining);cpu.run(chunk);remaining-=chunk;
        SceCtrlData pad{};if(sceCtrlPeekBufferPositive(0,&pad,1)>0&&(pad.buttons&SCE_CTRL_SELECT)){cpu.stop=Stop::Cancelled;break;}
        sceKernelDelayThread(0);
    }
    const bool passed=verify_mmu_lab(cpu);char text[240];
    line(nullptr,passed?"NATIVE MMU PASS: translated data + code + guest ERET":"NATIVE MMU FAIL / CANCELLED");
    std::snprintf(text,sizeof(text),"MMU instructions=%llu faults=%llu TLBWI=%llu time=%llu us",(unsigned long long)cpu.instructions,(unsigned long long)cpu.exception_count,(unsigned long long)(cpu.tlb()?cpu.tlb()->indexed_writes():0),(unsigned long long)(sceKernelGetSystemTimeWide()-start));line(nullptr,text);
    u64 even=0,odd=0;cpu.read(0x200000,4,even);cpu.read(0x300000,4,odd);
    std::snprintf(text,sizeof(text),"MMU even=%08x odd=%08x translated-code XOR=%08x",u32(even),u32(odd),cpu.GPR.r[6].UL[0]);line(nullptr,text);
    std::snprintf(text,sizeof(text),"MMU Context=%08x BadVAddr=%08x EPC=%08x Cause=%08x",cpu.cp0_context(),cpu.cp0.bad_vaddr,cpu.cp0.epc,cpu.cp0.cause);line(nullptr,text);
    line(nullptr,"Guest handlers return from Modified, Refill, Invalid and delay-slot Refill.");
    line(nullptr,"Expected: 113 instructions / 4 faults / 4 TLBWI / XOR=365cfa98");
    if(!passed)report_cpu(cpu,line,nullptr);
    line(nullptr,"Capture this screen and send ux0:data/VITASX2/test-0.100.0.log");
    line(nullptr,"R+RIGHT: repeat MMU   R+LEFT: SDK HLE example   START: exit");
}
void sdk_demo(vitasx2::Cpu& cpu){
    using namespace vitasx2;
    heading("PS2SDK Hello World: original EE program, shared GS memory, empty-ROM IOP lab");
    SdkSession session(cpu,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors,SdkSession::Exit::Process);std::string error;
    if(!session.load_file("app0:sdk-hello.elf",error)){line(nullptr,"SDK LAB LOAD FAIL");line(nullptr,error.c_str());controls();return;}
    line(nullptr,"Running bundled SDK ELF. SELECT cancels.");
    const u64 start=sceKernelGetSystemTimeWide();u64 remaining=4000000;
    while(remaining){
        const u64 chunk=std::min<u64>(2048,remaining);const auto stop=session.run(chunk,error);remaining-=chunk;
        if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;
        SceCtrlData pad{};if(sceCtrlPeekBufferPositive(0,&pad,1)>0&&(pad.buttons&SCE_CTRL_SELECT)){cpu.stop=Stop::Cancelled;break;}
        sceKernelDelayThread(0);
    }
    const auto& g=*session.graphics().gs();const auto& dma=*session.graphics().dma();
    char text[240];std::snprintf(text,sizeof(text),"SDK instructions=%llu PC=%08x replies=%llu uploads=%llu DMA=%llu qwords=%llu time=%llu us",
        (unsigned long long)cpu.instructions,cpu.pc,(unsigned long long)session.replies(),(unsigned long long)g.vram_uploads(),(unsigned long long)dma.transfers(),(unsigned long long)dma.qwords(),(unsigned long long)(sceKernelGetSystemTimeWide()-start));log_only(text);
    const bool service_ok=error.empty();if(!service_ok)line(nullptr,error.c_str());
    GsDisplayView view;const bool decoded=decode_display(g,*session.control(),view,error);const u32 hash=g.local_memory()->checksum();
    const auto kernel=session.graphics().kernel();const auto& result=kernel->process_exit();
    const bool passed=service_ok&&error.empty()&&cpu.stop==Stop::Exited&&result.complete&&!result.code&&!cpu.exception_count
        &&cpu.instructions==2614043&&result.pc==0x1078d4&&kernel->thread_wakes()==2&&cpu.tlb()->indexed_writes()==48
        &&session.replies()==5&&g.vram_uploads()==3394&&hash==0xa0a1acbc&&decoded&&view.width==640&&view.height==224;
    std::snprintf(text,sizeof(text),"SDK PROCESS complete=%u code=%08x PC=%08x wakes=%llu TLB=%llu retired=%u/%u/%u idle=%llu cycles",
        result.complete,result.code,result.pc,(unsigned long long)kernel->thread_wakes(),(unsigned long long)cpu.tlb()->indexed_writes(),
        result.threads,result.semaphores,result.handlers,(unsigned long long)kernel->idle_cycles());log_only(text);
    // The verdict observes the guest result; it never changes guest state.
    std::snprintf(text,sizeof(text),"SDK VRAM hash=%08x expected=a0a1acbc; circuit=%u source=%ux%u BP=%u BW=%u",hash,view.circuit,view.width,view.height,view.bp,view.bw);log_only(text);
    heading("PS2SDK full lifecycle: original program + empty-ROM HLE lab");
    line(nullptr,passed?"SDK LAB PASS: Hello Again, World! / KExit(0)":"SDK LAB FAIL / CANCELLED");
    line(nullptr,"Virtual timer lab; guest sleep time is not wall-clock time.");
    log_only(passed?"SDK LIFECYCLE PASS: 2 wakes / 48 TLB writes / exit=0 / VRAM=a0a1acbc":"SDK LIFECYCLE FAIL");
    if(!passed){report_cpu(cpu,line,nullptr);if(!error.empty())line(nullptr,error.c_str());controls();return;}
    SceDisplayFrameBuf frame{};frame.size=sizeof(frame);
    bool displayed=false;
    if(sceDisplayGetFrameBuf(&frame,SCE_DISPLAY_SETBUF_IMMEDIATE)>=0&&frame.base&&frame.pixelformat==0&&frame.width==960&&frame.height==544&&frame.pitch>=960&&frame.pitch<=4096){
        displayed=present_display(g,*session.control(),{static_cast<u32*>(frame.base),std::size_t(frame.pitch)*frame.height,frame.width,frame.height,frame.pitch},{0,112,960,336},error);
    }
    if(displayed&&sceDisplayWaitVblankStart()<0)displayed=false;
    if(displayed){log_only("SDK DISPLAY PASS: circuit2 640x224 -> viewport 960x336 at (0,112)");}
    int x=0,y=480;psvDebugScreenSetCoordsXY(&x,&y);
    line(nullptr,displayed?"SDK DISPLAY PASS - capture this screen and send test-0.100.0.log":"SDK DISPLAY FAIL - send test-0.100.0.log");
    line(nullptr,"R+LEFT: repeat SDK  LEFT: original compiled ELF  START: exit");
}
void run_iop_program(vitasx2::IopCpu& iop,vitasx2::u64 limit) {
    using namespace vitasx2;
    while(limit && (iop.stop==Stop::Running || iop.stop==Stop::Budget)) {
        const u64 chunk=limit<4096 ? limit:4096;iop.run(chunk);limit-=chunk;
        SceCtrlData pad{};
        if(sceCtrlPeekBufferPositive(0,&pad,1)>0 && (pad.buttons&SCE_CTRL_SELECT)){iop.stop=Stop::Cancelled;break;}
        sceKernelDelayThread(0);
    }
}
void run_iop_elf(const char* path) {
    heading(path);vitasx2::IopCpu iop;std::string error;
    if(vitasx2::load_elf_file(iop,path,error)) {
        line(nullptr,"Static IOP ELF loaded. SELECT cancels; limit 1,000,000 step attempts.");
        run_iop_program(iop,1000000);vitasx2::report_iop(iop,line,nullptr);line(nullptr,"IOP ELF STOP");
    } else {line(nullptr,"IOP ELF REJECTED");line(nullptr,error.c_str());}
    controls();
}
void graphics_demo(vitasx2::Cpu& cpu) {
    run_elf(cpu,"app0:homebrew.elf",true);
}
void bundled_suite(vitasx2::Cpu& cpu) {
    using namespace vitasx2;
    heading("Seventeen bundled ELF tests. SELECT cancels.");
    for (auto kind : {BundledProgram::Smoke, BundledProgram::Extended, BundledProgram::System, BundledProgram::Packed, BundledProgram::Accumulator, BundledProgram::Cop1, BundledProgram::Convert, BundledProgram::Arithmetic, BundledProgram::DivideUnit, BundledProgram::Composed, BundledProgram::Horizontal, BundledProgram::WordMac, BundledProgram::RomVector, BundledProgram::Control, BundledProgram::Intc, BundledProgram::Interrupt, BundledProgram::IntcLanes}) {
        const char* path = kind == BundledProgram::Smoke ? "app0:smoke.elf"
            : kind == BundledProgram::Extended ? "app0:extended.elf"
            : kind == BundledProgram::System ? "app0:system.elf"
            : kind == BundledProgram::Packed ? "app0:packed.elf"
            : kind == BundledProgram::Accumulator ? "app0:accumulator.elf"
            : kind == BundledProgram::Cop1 ? "app0:cop1.elf"
            : kind == BundledProgram::Convert ? "app0:convert.elf"
            : kind == BundledProgram::Arithmetic ? "app0:arithmetic.elf"
            : kind == BundledProgram::DivideUnit ? "app0:divide_unit.elf"
            : kind == BundledProgram::Composed ? "app0:composed.elf" : kind == BundledProgram::Horizontal ? "app0:horizontal.elf" : kind == BundledProgram::WordMac ? "app0:word_mac.elf" : kind == BundledProgram::RomVector ? "app0:rom_vector.elf" : kind == BundledProgram::Control ? "app0:control.elf" : kind == BundledProgram::Intc ? "app0:intc.elf" : kind == BundledProgram::Interrupt ? "app0:interrupt.elf" : "app0:intc_lanes.elf";
        line(nullptr, path);
        std::string error;
        if (!load_elf_file(cpu, path, error)) {
            line(nullptr, "BUNDLED ELF FAIL: loader"); line(nullptr, error.c_str()); break;
        }
        if (!configure_bundled(cpu, kind)) {
            line(nullptr, "BUNDLED ELF FAIL: synthetic ROM allocation"); break;
        }
        run(cpu, false);
        line(nullptr, verify_bundled(cpu, kind) ? "BUNDLED ELF PASS" : "BUNDLED ELF FAIL");
        line(nullptr, "");
        if (cpu.stop == Stop::Cancelled) break;
    }
    controls();
}
void boot_suite(vitasx2::Cpu& cpu) {
    heading("Built-in boot ROM: reset -> RAM copy -> ERET. SELECT cancels.");
    std::string error;
    if (!vitasx2::load_rom_file(cpu,"app0:boot.rom",error) || !cpu.reset_boot()) {
        line(nullptr,"BOOT ROM FAIL: file setup");line(nullptr,error.c_str()); controls(); return;
    }
    line(nullptr,"ROM FILE loaded: app0:boot.rom (4194304 bytes, original test image)");
    char text[160];
    std::snprintf(text,sizeof(text),"Entry=%08x Status=%08x FCR31=%08x (limited reset profile)",cpu.pc,cpu.cp0.status,cpu.fcr31);
    line(nullptr,text);run(cpu,false);
    line(nullptr,vitasx2::verify_boot_test(cpu) ? "BOOT ROM PASS" : "BOOT ROM FAIL / CANCELLED");
    controls();
}
void rom_probe(vitasx2::Cpu& cpu) {
    heading("External ROM probe: limited CPU execution. SELECT cancels.");
    std::string error;
    if(!vitasx2::load_rom_file(cpu,"ux0:data/VITASX2/boot.rom",error) || !cpu.reset_boot()) {
        line(nullptr,"ROM REJECTED");line(nullptr,error.c_str());controls();return;
    }
    line(nullptr,"ROM FILE loaded: ux0:data/VITASX2/boot.rom (4194304 raw bytes)");
    line(nullptr,"Limit: 1,000,000 instructions; unsupported operations stop explicitly.");
    run(cpu,false);line(nullptr,"ROM PROBE STOP (diagnostic execution; no compatibility verdict)");controls();
}
void device_info() {
    char text[160];
    SceKernelSystemSwVersion fw{};
    fw.size = sizeof(fw);
    const int result = sceKernelGetSystemSwVersion(&fw);
    if (result >= 0) {
        std::snprintf(text, sizeof(text), "Device model=%08x reported FW=%.27s (%08x); FW may be spoofed",
            unsigned(sceKernelGetModel()), fw.versionString, unsigned(fw.version));
    } else {
        std::snprintf(text, sizeof(text), "Device info query failed: %08x", unsigned(result));
    }
    line(nullptr, text);
}
} // namespace

int main() {
    if (psvDebugScreenInit() < 0) return 1;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_DIGITAL);
    sceIoMkdir("ux0:data/VITASX2", 0777);
    log_file = std::fopen(log_path, "w");
    vitasx2::Cpu cpu;
    heading("Native EE MMU milestone");
    device_info();
    log_only("Full regression suites are automated in CI; CROSS keeps optional on-device diagnostics.");
    mmu_demo(cpu);
    unsigned previous = 0;
    for (;;) {
        SceCtrlData pad{};
        if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0) { sceKernelDelayThread(16000); continue; }
        const unsigned pressed = pad.buttons & ~previous;
        previous = pad.buttons;
        if (pressed & SCE_CTRL_START) break;
        if (!cpu.ready()) { sceKernelDelayThread(16000); continue; }
        if (pressed & SCE_CTRL_CROSS) {
            heading("EE, IOP and shared SIF self-tests");
            line(nullptr, "Running tests. Individual PASS lines are saved in the log.");
            vitasx2::self_tests(cpu, test_line, nullptr);
            vitasx2::iop_self_tests(cpu, test_line, nullptr);
            vitasx2::sif_self_tests(cpu, test_line, nullptr);
            vitasx2::gif_self_tests(cpu, test_line, nullptr);
            vitasx2::gif_dma_self_tests(cpu, test_line, nullptr); controls();
        } else if (pressed & SCE_CTRL_CIRCLE) {
            benchmark_suite(cpu); controls();
        } else if (pressed & SCE_CTRL_TRIANGLE) bundled_suite(cpu);
        else if (pressed & SCE_CTRL_SQUARE) run_elf(cpu, "ux0:data/VITASX2/test.elf");
        else if (pressed & SCE_CTRL_LTRIGGER) boot_suite(cpu);
        else if (pressed & SCE_CTRL_UP) rom_probe(cpu);
        else if (pressed & SCE_CTRL_LEFT) {if(pad.buttons&SCE_CTRL_RTRIGGER)sdk_demo(cpu);else graphics_demo(cpu);}
        else if (pressed & SCE_CTRL_RIGHT) {if(pad.buttons&SCE_CTRL_RTRIGGER)mmu_demo(cpu);else run_iop_elf("ux0:data/VITASX2/iop.elf");}
        else if (pressed & SCE_CTRL_DOWN) {
            heading("IOP and SIF smoke programs, including joint EE/IOP execution");
            vitasx2::IopCpu iop;
            if(!iop.ready())line(nullptr,"IOP SMOKE FAIL: 2 MiB RAM allocation");
            else {
                vitasx2::prepare_iop_smoke(iop);iop.run(10000);vitasx2::report_iop(iop,line,nullptr);
                line(nullptr,vitasx2::verify_iop_smoke(iop) ? "IOP SMOKE PASS" : "IOP SMOKE FAIL");
                vitasx2::prepare_iop_system_smoke(iop);iop.run(10000);vitasx2::report_iop(iop,line,nullptr);
                line(nullptr,vitasx2::verify_iop_system_smoke(iop) ? "IOP SYSTEM SMOKE PASS" : "IOP SYSTEM SMOKE FAIL");
                std::string error;
                if(vitasx2::load_rom_file(iop,"app0:iop_boot.rom",error) && iop.reset_boot()) {
                    line(nullptr,"IOP ROM FILE loaded: app0:iop_boot.rom (4194304 bytes, original test image)");
                    line(nullptr,"IOP Entry=bfc00000 Status=00400000 PRId=0000001f (limited reset profile)");
                    iop.run(10000);vitasx2::report_iop(iop,line,nullptr);
                    line(nullptr,vitasx2::verify_iop_boot_smoke(iop) ? "IOP BOOT ROM PASS" : "IOP BOOT ROM FAIL");
                } else {line(nullptr,"IOP BOOT ROM FAIL: file setup");line(nullptr,error.c_str());}
                vitasx2::prepare_iop_interrupt_smoke(iop);iop.run(10000);vitasx2::report_iop(iop,line,nullptr);
                line(nullptr,vitasx2::verify_iop_interrupt_smoke(iop) ? "IOP IRQ SMOKE PASS" : "IOP IRQ SMOKE FAIL");
                vitasx2::prepare_iop_merge_smoke(iop);iop.run(1000);vitasx2::report_iop(iop,line,nullptr);
                line(nullptr,vitasx2::verify_iop_merge_smoke(iop) ? "IOP MERGE SMOKE PASS" : "IOP MERGE SMOKE FAIL");
                vitasx2::prepare_iop_local_smoke(iop);iop.run(1000);vitasx2::report_iop(iop,line,nullptr);
                line(nullptr,vitasx2::verify_iop_local_smoke(iop) ? "IOP LOCAL SMOKE PASS" : "IOP LOCAL SMOKE FAIL");
                if(vitasx2::load_elf_file(iop,"app0:iop_smoke.elf",error)) {
                    line(nullptr,"IOP ELF loaded: app0:iop_smoke.elf (original static program)");
                    run_iop_program(iop,10000);vitasx2::report_iop(iop,line,nullptr);
                    line(nullptr,vitasx2::verify_iop_elf_smoke(iop) ? "IOP ELF SMOKE PASS":"IOP ELF SMOKE FAIL");
                } else {line(nullptr,"IOP ELF SMOKE FAIL: loader");line(nullptr,error.c_str());}
                vitasx2::sif_smoke(cpu,iop,line,nullptr);
                vitasx2::sif_irq_smoke(cpu,iop,line,nullptr);
                vitasx2::sif_runner_smoke(cpu,iop,line,nullptr);
            }
            controls();
        }
        else if (pressed & SCE_CTRL_RTRIGGER) {
            external_vectors = !external_vectors;
            heading("External ELF exception mode changed"); controls();
        }
        sceDisplayWaitVblankStart();
    }
    if (log_file) { std::fclose(log_file); log_file = nullptr; }
    psvDebugScreenFinish();
    sceKernelExitProcess(0);
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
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

extern "C" { unsigned int _newlib_heap_size_user = 64 * 1024 * 1024; }

namespace {
constexpr const char* log_path = "ux0:data/VITASX2/test-0.6.0.log";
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
    line(nullptr, "VITASX2 EE LAB 0.6.0 - PCSX2 integer/MMI/COP1 operations on ARMv7");
    line(nullptr, "32 MiB RAM + 16 KiB scratchpad; CP0 subset; no full PS2 system yet.");
    line(nullptr, mode);
    line(nullptr, "");
}
void controls() {
    line(nullptr, "");
    line(nullptr, "CROSS: tests  CIRCLE: benchmark  TRIANGLE: six bundled ELFs");
    line(nullptr, "SQUARE: ux0:data/VITASX2/test.elf   START: exit");
    line(nullptr, external_vectors ? "R: external exceptions = VECTOR HANDLER" : "R: external exceptions = DIAGNOSTIC STOP");
    line(nullptr, "Log: ux0:data/VITASX2/test-0.6.0.log (all individual test results)");
    if (!log_file) psvDebugScreenPrintf("LOG ERROR: could not open log file. Take a screenshot.\n");
}
void run(vitasx2::Cpu& cpu, bool benchmark) {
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
    report_cpu(cpu, line, nullptr);
    char text[180];
    std::snprintf(text, sizeof(text), "Time=%llu us  Guest MIPS=%.3f (not game FPS)",
        static_cast<unsigned long long>(elapsed), elapsed ? double(cpu.instructions) / double(elapsed) : 0.0);
    line(nullptr, text);
    if (benchmark) line(nullptr, cpu.stop == Stop::Break && cpu.GPR.r[1].UD[0] == 250000
        && cpu.GPR.r[2].UD[0] == 0 ? "BENCHMARK PASS" : "BENCHMARK FAIL / CANCELLED");
}
void run_elf(vitasx2::Cpu& cpu, const char* path) {
    heading(path);
    std::string error;
    if (vitasx2::load_elf_file(cpu, path, error)) {
        cpu.exception_mode = external_vectors ? vitasx2::ExceptionMode::Vector : vitasx2::ExceptionMode::Stop;
        line(nullptr, external_vectors ? "General exceptions dispatch to CP0 vector." : "General exceptions stop for diagnostics.");
        line(nullptr, "ELF loaded. SELECT cancels; limit 1,000,000 instructions.");
        run(cpu, false);
    } else {
        line(nullptr, "ELF REJECTED"); line(nullptr, error.c_str());
    }
    controls();
}
void bundled_suite(vitasx2::Cpu& cpu) {
    using namespace vitasx2;
    heading("Six bundled ELF tests. SELECT cancels.");
    for (auto kind : {BundledProgram::Smoke, BundledProgram::Extended, BundledProgram::System, BundledProgram::Packed, BundledProgram::Accumulator, BundledProgram::Cop1}) {
        const char* path = kind == BundledProgram::Smoke ? "app0:smoke.elf"
            : kind == BundledProgram::Extended ? "app0:extended.elf"
            : kind == BundledProgram::System ? "app0:system.elf"
            : kind == BundledProgram::Packed ? "app0:packed.elf"
            : kind == BundledProgram::Accumulator ? "app0:accumulator.elf" : "app0:cop1.elf";
        line(nullptr, path);
        std::string error;
        if (!load_elf_file(cpu, path, error)) {
            line(nullptr, "BUNDLED ELF FAIL: loader"); line(nullptr, error.c_str()); break;
        }
        configure_bundled(cpu, kind);
        run(cpu, false);
        line(nullptr, verify_bundled(cpu, kind) ? "BUNDLED ELF PASS" : "BUNDLED ELF FAIL");
        line(nullptr, "");
        if (cpu.stop == Stop::Cancelled) break;
    }
    controls();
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
    heading("Automatic CPU self-test");
    device_info();
    line(nullptr, "Running tests. Individual PASS lines are saved in the log.");
    const bool passed = vitasx2::self_tests(cpu, test_line, nullptr);
    if (!passed) line(nullptr, "A test failed. Keep the log and report it before continuing.");
    controls();
    unsigned previous = 0;
    for (;;) {
        SceCtrlData pad{};
        if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0) { sceKernelDelayThread(16000); continue; }
        const unsigned pressed = pad.buttons & ~previous;
        previous = pad.buttons;
        if (pressed & SCE_CTRL_START) break;
        if (!cpu.ready()) { sceKernelDelayThread(16000); continue; }
        if (pressed & SCE_CTRL_CROSS) {
            heading("CPU/CP0/scratchpad self-test");
            line(nullptr, "Running tests. Individual PASS lines are saved in the log.");
            vitasx2::self_tests(cpu, test_line, nullptr); controls();
        } else if (pressed & SCE_CTRL_CIRCLE) {
            heading("Integer loop benchmark. SELECT cancels.");
            vitasx2::prepare_benchmark(cpu); run(cpu, true); controls();
        } else if (pressed & SCE_CTRL_TRIANGLE) bundled_suite(cpu);
        else if (pressed & SCE_CTRL_SQUARE) run_elf(cpu, "ux0:data/VITASX2/test.elf");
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

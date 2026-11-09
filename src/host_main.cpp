// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>

static void print_line(void*, const char* line) { std::puts(line); }

int main(int argc, char** argv) {
    using namespace vitasx2;
    Cpu cpu;
    if (!cpu.ready()) { std::fputs("EE RAM allocation failed\n", stderr); return 1; }
    if (argc < 2 || !std::strcmp(argv[1], "--selftest")) return self_tests(cpu, print_line, nullptr) ? 0 : 1;
    const bool benchmark = !std::strcmp(argv[1], "--benchmark");
    const bool smoke = !std::strcmp(argv[1], "--smoke-check");
    const bool extended = !std::strcmp(argv[1], "--extended-check");
    const bool system = !std::strcmp(argv[1], "--system-check");
    const bool packed = !std::strcmp(argv[1], "--packed-check");
    const bool accumulator = !std::strcmp(argv[1], "--accumulator-check");
    const bool cop1 = !std::strcmp(argv[1], "--cop1-check");
    const bool vectors = !std::strcmp(argv[1], "--vectors");
    const bool path_option = smoke || extended || system || packed || accumulator || cop1 || vectors;
    if (path_option && argc != 3) {
        std::fputs("Usage: vitasx2_host --smoke-check|--extended-check|--system-check|--packed-check|--accumulator-check|--cop1-check|--vectors FILE\n", stderr); return 1;
    }
    if (benchmark) prepare_benchmark(cpu);
    else {
        std::string error;
        if (!load_elf_file(cpu, path_option ? argv[2] : argv[1], error)) {
            std::fprintf(stderr, "ELF rejected: %s\n", error.c_str()); return 1;
        }
    }
    if (system || vectors) cpu.exception_mode = ExceptionMode::Vector;
    const auto begin = std::chrono::steady_clock::now();
    cpu.run(benchmark ? 1500000 : 1000000);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    report_cpu(cpu, print_line, nullptr);
    std::printf("Elapsed=%.6f s Guest MIPS=%.3f (not game FPS)\n", seconds,
        seconds > 0 ? double(cpu.instructions) / seconds / 1e6 : 0);
    if (benchmark) return cpu.stop == Stop::Break && cpu.GPR.r[1].UD[0] == 250000 && cpu.GPR.r[2].UD[0] == 0 ? 0 : 1;
    if (smoke || extended || system || packed || accumulator || cop1) {
        const bool ok = verify_bundled(cpu, smoke ? BundledProgram::Smoke : system ? BundledProgram::System
            : cop1 ? BundledProgram::Cop1 : accumulator ? BundledProgram::Accumulator : packed ? BundledProgram::Packed : BundledProgram::Extended);
        std::puts(ok ? "BUNDLED ELF PASS" : "BUNDLED ELF FAIL");
        return ok ? 0 : 1;
    }
    return cpu.stop == Stop::Break ? 0 : 1;
}

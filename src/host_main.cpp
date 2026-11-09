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
    if (benchmark) prepare_benchmark(cpu);
    else {
        std::string error;
        if (!load_elf_file(cpu, argv[1], error)) {
            std::fprintf(stderr, "ELF rejected: %s\n", error.c_str()); return 1;
        }
    }
    const auto begin = std::chrono::steady_clock::now();
    cpu.run(benchmark ? 1500000 : 1000000);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    report_cpu(cpu, print_line, nullptr);
    std::printf("Elapsed=%.6f s Guest MIPS=%.3f (not game FPS)\n", seconds,
        seconds > 0 ? double(cpu.instructions) / seconds / 1e6 : 0);
    if (benchmark) return cpu.stop == Stop::Break && cpu.GPR.r[1].UD[0] == 250000 && cpu.GPR.r[2].UD[0] == 0 ? 0 : 1;
    return cpu.stop == Stop::Break ? 0 : 1;
}

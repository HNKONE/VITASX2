// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iso.hpp"
#include "vitasx2/prebild.hpp"
#include "vitasx2/rom.hpp"
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/runner.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/gif.hpp"
#include "vitasx2/gif_dma.hpp"
#include <cstdio>
#include <cstring>

namespace {
void line(void*, const char* text) { std::puts(text); }
void metadata(const vitasx2::IsoBoot& boot) {
    using vitasx2::prebild::display_text;
    std::printf("ISO volume=%s bytes=%llu\nBOOT2=%s ELF bytes=%u\n", display_text(boot.volume).c_str(),
        static_cast<unsigned long long>(boot.image_bytes), display_text(boot.executable).c_str(), boot.executable_bytes);
}
}
int main(int argc, char** argv) {
    using namespace vitasx2;
    std::printf("VITASX2 %s; experimental system subset; no commercial-game compatibility claim\n", prebild::version);
    if (argc == 3 && (!std::strcmp(argv[1], "--inspect-iso") || !std::strcmp(argv[1], "--boot-iso"))) {
        Cpu cpu; IsoBoot boot; std::string error;
        auto gs = std::make_shared<GifGs>(); auto dma = std::make_shared<GifDma>();
        cpu.attach_gif(gs); cpu.attach_gif_dma(dma);
        if (!std::strcmp(argv[1], "--inspect-iso")) {
            std::vector<u8> elf;
            if (!read_iso_boot(argv[2], boot, elf, error)) { std::fprintf(stderr, "ISO REJECTED: %s\n", error.c_str()); return 1; }
            metadata(boot); std::puts("ISO READ OK; ELF has not been validated or executed"); return 0;
        }
        if (!load_iso_boot(cpu, argv[2], boot, error)) { std::fprintf(stderr, "ISO BOOT REJECTED: %s\n", error.c_str()); return 1; }
        metadata(boot);
        std::puts("Direct ELF execution: no BIOS services or guest CDVD device. Limit=1,000,000 attempts.");
        cpu.run(1000000); report_cpu(cpu, line, nullptr);
        std::printf("GS writes=%llu hash=%08x\n", static_cast<unsigned long long>(gs->pixel_writes()), gs->checksum());
        std::puts("Execution stopped; this is not a game compatibility verdict.");
        return cpu.stop == Stop::Break ? 0 : 2;
    }
    if (argc == 3 && !std::strcmp(argv[1], "--boot-bios")) {
        Cpu cpu; IopCpu iop; std::string error;
        auto sif = std::make_shared<SifRegisters>();
        cpu.attach_sif(sif); iop.attach_sif(sif);
        cpu.attach_gif(std::make_shared<GifGs>()); cpu.attach_gif_dma(std::make_shared<GifDma>());
        if (!load_rom_file(cpu, argv[2], error) || !load_rom_file(iop, argv[2], error) || !cpu.reset_boot() || !iop.reset_boot()) {
            std::fprintf(stderr, "ROM REJECTED: %s\n", error.c_str()); return 1;
        }
        std::puts("4 MiB ROM mapped in EE and IOP. Selected reset profiles; not a full machine reset.");
        CooperativeRunner runner(cpu, iop); runner.run(1000000);
        report_cpu(cpu, line, nullptr); report_iop(iop, line, nullptr);
        std::puts("ROM execution stopped; reaching a BIOS menu has not been verified.");
        return cpu.stop == Stop::Break && iop.stop == Stop::Break ? 0 : 2;
    }
    std::puts("Usage: vitasx2_prebild_host --inspect-iso DISC.iso | --boot-iso DISC.iso | --boot-bios BIOS.bin");
    return 64;
}

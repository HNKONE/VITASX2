// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/prebild.hpp"
#include "vitasx2/iso.hpp"
#include "vitasx2/rom.hpp"
#include "vitasx2/elf.hpp"
#include "vitasx2/runner.hpp"
#include "vitasx2/sif.hpp"
#include "vitasx2/gif.hpp"
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/sif_diagnostics.hpp"
#include "vitasx2/gif_diagnostics.hpp"
#include "vitasx2/gif_dma_diagnostics.hpp"
#include "debugScreen.h"
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

extern "C" { unsigned int _newlib_heap_size_user = 80 * 1024 * 1024; }
namespace {
using namespace vitasx2;
using namespace vitasx2::prebild;
Settings settings;
FILE* log_file = nullptr;
u32 previous = 0;
void log(const std::string& s) {
    if (log_file) { std::fprintf(log_file, "%s\n", s.c_str()); std::fflush(log_file); }
}
void line(void*, const char* s) { psvDebugScreenPrintf("%s\n", s); log(s); }
void heading(const char* title) {
    psvDebugScreenPuts("\033[0m\033[2J\033[H\033[36m");
    psvDebugScreenPrintf("VITASX2 prebild | %s | separate application\n", version);
    psvDebugScreenPuts("\033[0m");
    psvDebugScreenPrintf("%s\n\n", title);
}
SceCtrlData pad() {
    SceCtrlData p{}; p.lx = p.ly = p.rx = p.ry = 128;
    sceCtrlPeekBufferPositive(0, &p, 1); return p;
}
u32 edges() {
    const auto p = pad(); const u32 e = p.buttons & ~previous; previous = p.buttons; return e;
}
void release() {
    while (pad().buttons) sceKernelDelayThread(16000);
    previous = 0;
}
void wait_back() {
    psvDebugScreenPuts("\nCIRCLE: back to menu\n"); release();
    while (!(edges() & SCE_CTRL_CIRCLE)) sceDisplayWaitVblankStart();
    release();
}
void notice(const char* title, const std::string& text) {
    heading(title); line(nullptr, display_text(text, 500).c_str()); wait_back();
}
bool save() {
    std::string error;
    if (save_settings(config_path, settings, error)) { log("Settings saved"); return true; }
    notice("Settings could not be saved", error); return false;
}
bool extension(const std::string& name, const char* ext) {
    const std::size_t n = std::strlen(ext); if (name.size() < n) return false;
    auto tail = name.substr(name.size() - n);
    for (char& c : tail) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return tail == ext;
}
void browse(bool bios) {
    const char* dir = bios ? bios_dir : games_dir;
    const int fd = sceIoDopen(dir);
    if (fd < 0) { notice("Cannot open folder", dir); return; }
    std::vector<std::string> files; SceIoDirent entry{}; int status;
    bool capped = false;
    while ((status = sceIoDread(fd, &entry)) > 0) {
        const std::string name(entry.d_name);
        if (!SCE_S_ISREG(entry.d_stat.st_mode) || !safe_basename(name)) continue;
        const bool match = bios ? (extension(name, ".bin") || extension(name, ".rom") || extension(name, ".bios")) : extension(name, ".iso");
        if (!match) continue;
        if (files.size() == 256) { capped = true; break; }
        files.push_back(name);
    }
    sceIoDclose(fd); std::sort(files.begin(), files.end());
    if (status < 0) { notice("Folder read failed", dir); return; }
    if (files.empty()) {
        notice(bios ? "No BIOS files found (.bin / .rom / .bios)" : "No ISO files found (.iso)", std::string("Copy files to ") + dir); return;
    }
    std::size_t selected = 0; bool dirty = true; release();
    for (;;) {
        if (dirty) {
            heading(bios ? "Choose BIOS (raw 4 MiB ROM)" : "Choose game ISO (raw ISO9660, 2048-byte sectors)");
            psvDebugScreenPrintf("%s\n\n", dir);
            const auto first = selected / 16 * 16;
            for (std::size_t i = first; i < files.size() && i < first + 16; ++i)
                psvDebugScreenPrintf("%s %s\n", i == selected ? ">" : " ", display_text(files[i], 92).c_str());
            psvDebugScreenPrintf("\n%u / %u%s | UP/DOWN: choose  CROSS: select  CIRCLE: back\n",
                unsigned(selected + 1), unsigned(files.size()), capped ? " (first 256 entries)" : ""); dirty = false;
        }
        const u32 e = edges();
        if (e & SCE_CTRL_CIRCLE) break;
        if (e & SCE_CTRL_UP) { selected = (selected + files.size() - 1) % files.size(); dirty = true; }
        if (e & SCE_CTRL_DOWN) { selected = (selected + 1) % files.size(); dirty = true; }
        if (e & SCE_CTRL_CROSS) {
            (bios ? settings.bios : settings.iso) = files[selected];
            log(std::string(bios ? "Selected BIOS: " : "Selected ISO: ") + files[selected]); save(); break;
        }
        sceDisplayWaitVblankStart();
    }
    release();
}
std::string binding(u32 mask) {
    const struct {u32 bit; const char* name;} keys[] = {
        {1,"SELECT"},{8,"START"},{0x10,"UP"},{0x20,"RIGHT"},{0x40,"DOWN"},{0x80,"LEFT"},
        {0x100,"L"},{0x200,"R"},{0x1000,"TRIANGLE"},{0x2000,"CIRCLE"},{0x4000,"CROSS"},{0x8000,"SQUARE"}};
    std::string out;
    for (const auto& k : keys) if (mask & k.bit) { if (!out.empty()) out += "+"; out += k.name; }
    return out.empty() ? "unbound" : out;
}
void capture(unsigned index) {
    heading("Remap controller button");
    psvDebugScreenPrintf("PS2 %s\n\nPress and release the Vita button or chord to bind.\n\nSTART+SELECT: cancel\n", button_names[index]);
    release(); u32 held = 0;
    for (;;) {
        const u32 buttons = pad().buttons & physical_mask;
        if ((buttons & exit_chord) == exit_chord) { release(); return; }
        held |= buttons;
        if (held && !buttons) break;
        sceDisplayWaitVblankStart();
    }
    settings.bindings[index] = held; previous = 0;
}
void input_test() {
    heading("Controller input preview");
    psvDebugScreenPuts("Tests saved mapping and both analog sticks.\nGuest SIO2/controller device is not implemented yet.\nSTART+SELECT: back\n");
    release();
    for (;;) {
        const auto p = pad(); if ((p.buttons & exit_chord) == exit_chord) break;
        int x = 0, y = 128; psvDebugScreenSetCoordsXY(&x, &y);
        psvDebugScreenPrintf("\033[0JPhysical: %08x  PS2 buttons (pressed=1): %04x\nLeft stick:  %3u, %3u   Right stick: %3u, %3u\nDeadzone: %u\n",
            unsigned(p.buttons), unsigned(mapped_buttons(settings, p.buttons)),
            unsigned(mapped_axis(p.lx, settings.deadzone)), unsigned(mapped_axis(p.ly, settings.deadzone)),
            unsigned(mapped_axis(p.rx, settings.deadzone)), unsigned(mapped_axis(p.ry, settings.deadzone)), settings.deadzone);
        sceDisplayWaitVblankStart();
    }
    release();
}
void control_menu() {
    unsigned selected = 0; bool dirty = true; release();
    for (;;) {
        if (dirty) {
            heading("Controller settings (saved to settings.ini)");
            for (unsigned i = 0; i < 16; ++i) psvDebugScreenPrintf("%s %-9s : %s\n", i == selected ? ">" : " ", button_names[i], binding(settings.bindings[i]).c_str());
            psvDebugScreenPrintf("%s Stick deadzone: %u (LEFT/RIGHT to change)\n", selected == 16 ? ">" : " ", settings.deadzone);
            psvDebugScreenPrintf("%s Input preview\n%s Reset controls to defaults\n\n", selected == 17 ? ">" : " ", selected == 18 ? ">" : " ");
            psvDebugScreenPuts("UP/DOWN: choose  CROSS: remap/test  SQUARE: unbind\nCIRCLE: save and back   START+SELECT: reserved session stop\nBindings are previewable; guest SIO2 is not implemented.\n"); dirty = false;
        }
        const u32 e = edges();
        if (e & SCE_CTRL_CIRCLE) { save(); break; }
        if (e & SCE_CTRL_UP) { selected = (selected + 18) % 19; dirty = true; }
        if (e & SCE_CTRL_DOWN) { selected = (selected + 1) % 19; dirty = true; }
        if (selected == 16) {
            if ((e & SCE_CTRL_LEFT) && settings.deadzone) { --settings.deadzone; dirty = true; }
            if ((e & SCE_CTRL_RIGHT) && settings.deadzone < 64) { ++settings.deadzone; dirty = true; }
        }
        if ((e & SCE_CTRL_SQUARE) && selected < 16) { settings.bindings[selected] = 0; dirty = true; }
        if (e & SCE_CTRL_CROSS) {
            if (selected < 16) capture(selected);
            else if (selected == 17) input_test();
            else if (selected == 18) { settings.bindings = Settings{}.bindings; settings.deadzone = 16; }
            dirty = true;
        }
        sceDisplayWaitVblankStart();
    }
    release();
}
struct Session {
    Cpu ee; IopCpu iop;
    std::shared_ptr<GifGs> gs = std::make_shared<GifGs>();
    Session() {
        auto sif = std::make_shared<SifRegisters>(); ee.attach_sif(sif); iop.attach_sif(sif);
        ee.attach_gif(gs); ee.attach_gif_dma(std::make_shared<GifDma>());
    }
};
void draw_gs(const GifGs& gs) {
    SceDisplayFrameBuf frame{}; frame.size = sizeof(frame);
    constexpr unsigned scale = 4, x0 = 352, y0 = 160;
    if (sceDisplayGetFrameBuf(&frame, SCE_DISPLAY_SETBUF_IMMEDIATE) < 0 || !frame.base || frame.pixelformat != 0 ||
        frame.width < x0 + 256 || frame.height < y0 + 256 || frame.pitch < frame.width) return;
    auto* screen = static_cast<u32*>(frame.base);
    for (unsigned y = 0; y < 256; ++y) for (unsigned x = 0; x < 256; ++x)
        screen[(y0 + y) * frame.pitch + x0 + x] = gs.pixels()[(y / scale) * 64 + x / scale];
}
void execute(Session& s, bool bios) {
    heading(bios ? "BIOS execution attempt" : "ISO direct ELF execution attempt");
    line(nullptr, "Experimental core: no full PS2 system, guest CDVD or SPU2 yet.");
    line(nullptr, "START+SELECT: stop. Budget: 1,000,000 step attempts per run.");
    std::unique_ptr<CooperativeRunner> runner;
    if (bios) runner = std::make_unique<CooperativeRunner>(s.ee, s.iop);
    release();
    u64 attempts = 0;
    for (; attempts < 1000000;) {
        const auto p = pad();
        if ((p.buttons & exit_chord) == exit_chord) {
            s.ee.stop = Stop::Cancelled; if (bios) s.iop.stop = Stop::Cancelled; break;
        }
        const u64 chunk = std::min<u64>(16384, 1000000 - attempts);
        if (bios) {
            const auto result = runner->run(chunk); attempts += result.ee_steps + result.iop_steps;
            if (result.stop != RunnerStop::Budget) break;
        } else {
            s.ee.run(chunk); attempts += chunk;
            if (s.ee.stop != Stop::Running && s.ee.stop != Stop::Budget) break;
        }
        draw_gs(*s.gs); sceKernelDelayThread(0);
    }
    heading("Execution stopped - diagnostic result");
    report_cpu(s.ee, line, nullptr); if (bios) report_iop(s.iop, line, nullptr);
    char text[180];
    std::snprintf(text, sizeof(text), "GS writes=%llu color=%08x depth=%08x texture=%08x",
        static_cast<unsigned long long>(s.gs->pixel_writes()), s.gs->checksum(), s.gs->depth_checksum(), s.gs->texture_checksum());
    line(nullptr, text);
    line(nullptr, "A loaded file / BREAK / budget is not proof that a game works.");
    line(nullptr, "Log: ux0:data/VITASX2-prebild/logs/session.log");
    psvDebugScreenPuts("\nCIRCLE: menu   CROSS: show last 64x64 GS surface\n"); release();
    for (;;) {
        const u32 e = edges(); if (e & SCE_CTRL_CIRCLE) break;
        if (e & SCE_CTRL_CROSS) draw_gs(*s.gs);
        sceDisplayWaitVblankStart();
    }
    release();
}
void boot(bool bios, bool demo = false) {
    heading("Preparing execution"); std::string error;
    const auto selected = bios ? settings.bios : settings.iso;
    if (!demo && !safe_basename(selected)) { notice("Choose a file first", bios ? bios_dir : games_dir); return; }
    auto session = std::make_unique<Session>();
    if (!session->ee.ready() || !session->iop.ready()) { notice("Memory allocation failed", "Restart prebild and keep the session log."); return; }
    if (bios) {
        const auto path = std::string(bios_dir) + "/" + selected; log("BIOS attempt: " + path);
        if (!load_rom_file(session->ee, path.c_str(), error) || !load_rom_file(session->iop, path.c_str(), error) ||
            !session->ee.reset_boot() || !session->iop.reset_boot()) { log("BIOS rejected: " + error); notice("BIOS rejected", error); return; }
        log("4 MiB ROM mapped in EE/IOP; selected reset profiles; full BIOS menu is not verified.");
    } else {
        const auto path = demo ? std::string("app0:prebild-demo.iso") : std::string(games_dir) + "/" + selected;
        IsoBoot meta; log("ISO attempt: " + path);
        if (!load_iso_boot(session->ee, path.c_str(), meta, error)) { log("ISO rejected: " + error); notice("ISO boot rejected", error); return; }
        log("ISO volume=" + display_text(meta.volume) + " BOOT2=" + display_text(meta.executable));
        log("ELF loaded from disc; direct boot bypasses BIOS. Guest CDVD/kernel services are unavailable.");
    }
    execute(*session, bios);
}
void test_line(void*, const char* text) {
    log(text); if (std::strncmp(text, "PASS ", 5)) psvDebugScreenPrintf("%s\n", text);
}
void tests() {
    heading("Core regression tests - individual results go to the log");
    auto cpu = std::make_unique<Cpu>();
    bool ok = self_tests(*cpu, test_line, nullptr);
    ok = iop_self_tests(*cpu, test_line, nullptr) && ok;
    ok = sif_self_tests(*cpu, test_line, nullptr) && ok;
    ok = gif_self_tests(*cpu, test_line, nullptr) && ok;
    ok = gif_dma_self_tests(*cpu, test_line, nullptr) && ok;
    line(nullptr, ok ? "CORE REGRESSION PASS (not a game compatibility test)" : "CORE REGRESSION FAIL"); wait_back();
}
void paths() {
    heading("Files and current limitations");
    line(nullptr, "BIOS: ux0:data/VITASX2-prebild/bios/YourBIOS.bin");
    line(nullptr, "ISO:  ux0:data/VITASX2-prebild/iso/YourGame.iso");
    line(nullptr, "Config: ux0:data/VITASX2-prebild/settings.ini");
    line(nullptr, "Log: ux0:data/VITASX2-prebild/logs/session.log");
    line(nullptr, "");
    line(nullptr, "BIOS must be a raw 4 MiB dump. No BIOS or games are bundled.");
    line(nullptr, "ISO must use raw 2048-byte ISO9660 sectors and SYSTEM.CNF BOOT2.");
    line(nullptr, "ISO direct boot executes its ELF; it does not emulate the disc drive.");
    line(nullptr, "Missing: VU/VIF, full GS/VRAM, CDVD, SPU2, SIO2, TLB and more.");
    line(nullptr, "Commercial games and a working BIOS menu are not supported yet.");
    line(nullptr, "0.52.0 is a separate app (HNKVITA02); prebild uses HNKVITAPB.");
    wait_back();
}
}
int main() {
    if (psvDebugScreenInit() < 0) return 1;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    for (const char* path : {"ux0:data/VITASX2-prebild", bios_dir, games_dir, "ux0:data/VITASX2-prebild/logs"}) sceIoMkdir(path, 0777);
    // Preserve the immediately previous execution log across app restarts.
    const std::string old_log = std::string(log_path) + ".previous";
    std::remove(old_log.c_str()); std::rename(log_path, old_log.c_str());
    log_file = std::fopen(log_path, "w");
    log(std::string("VITASX2 ") + version + " Title ID=" + title_id);
    std::string error;
    if (!load_settings(config_path, settings, error)) log("Using default settings: " + error);
    const char* items[] = {"Choose BIOS file", "Choose ISO file", "Boot selected BIOS (experimental)",
        "Direct boot selected ISO (experimental)", "Controller settings / input preview", "Run bundled homebrew ISO demo",
        "Core regression tests", "File locations and limitations", "Exit"};
    unsigned selected = 0; bool dirty = true;
    for (;;) {
        if (dirty) {
            heading("Experimental BIOS / ISO frontend");
            psvDebugScreenPrintf("BIOS: %s\nISO:  %s\n\n", settings.bios.empty() ? "not selected" : display_text(settings.bios, 85).c_str(),
                settings.iso.empty() ? "not selected" : display_text(settings.iso, 85).c_str());
            for (unsigned i = 0; i < 9; ++i) psvDebugScreenPrintf("%s %s\n", i == selected ? ">" : " ", items[i]);
            psvDebugScreenPuts("\nUP/DOWN: choose   CROSS: open   START: exit\n\nCommercial games / BIOS menu are not working yet.\nISO executable loading and CPU execution can be tested here.\n");
            if (!log_file) psvDebugScreenPuts("LOG ERROR: could not create session.log.\n");
            dirty = false;
        }
        const u32 e = edges(); if (e & SCE_CTRL_START) break;
        if (e & SCE_CTRL_UP) { selected = (selected + 8) % 9; dirty = true; }
        if (e & SCE_CTRL_DOWN) { selected = (selected + 1) % 9; dirty = true; }
        if (e & SCE_CTRL_CROSS) {
            switch (selected) {
            case 0: browse(true); break; case 1: browse(false); break;
            case 2: boot(true); break; case 3: boot(false); break;
            case 4: control_menu(); break; case 5: boot(false, true); break;
            case 6: tests(); break; case 7: paths(); break; case 8: goto done;
            }
            dirty = true;
        }
        sceDisplayWaitVblankStart();
    }
done:
    log("Application exited"); if (log_file) std::fclose(log_file);
    psvDebugScreenFinish(); sceKernelExitProcess(0); return 0;
}

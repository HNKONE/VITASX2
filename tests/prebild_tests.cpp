// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/prebild.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <fstream>
#include <string>
#include <unistd.h>
using namespace vitasx2;
using namespace vitasx2::prebild;
namespace {
int failures = 0, checks = 0;
void check(bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::fprintf(stderr, "FAIL %s\n", message); } }
bool same(const Settings& a, const Settings& b) { return a.bindings == b.bindings && a.deadzone == b.deadzone && a.bios == b.bios && a.iso == b.iso; }
}
int main() {
    Settings s; std::string error;
    const char* temp = std::getenv("TMPDIR");
    const std::string pattern = std::string(temp ? temp : "/tmp") + "/vitasx2-prebild-XXXXXX";
    std::vector<char> folder(pattern.begin(), pattern.end()); folder.push_back(0);
    if (!mkdtemp(folder.data())) return 1;
    const std::string path = std::string(folder.data()) + "/settings.ini";
    const std::string invalid[] = {"", "version=2\n", "version=1\nmap.0=4294967296\n", "version=1\nmap.16=1\n",
        "version=1\nmap.0=-1\n", "version=1\nmap.0=2\n", "version=1\ndeadzone=65\n", "version=1\niso=../game.iso\n",
        "version=1\nbios=ux0:evil\n", "version=1\nmap.0=1\nmap.00=8\n", "version=1\nversion=1\n", "version=1\nunknown=1\n",
        "version=1\nmap.0=1garbage\n", "version=1\nmap.0=\n", "version=1\ndeadzone=999999999999999999999999\n", std::string(8193, 'A')};
    s.bios = "SCPH-test.bin"; s.iso = "A game.iso"; s.deadzone = 24; s.bindings[14] = 0x8000; s.bindings[15] = 0x4000;
    check(save_settings(path.c_str(), s, error), "save remapped controls and selected files");
    Settings restored;
    check(load_settings(path.c_str(), restored, error) && same(s, restored), "settings round-trip");
    for (const auto& text : invalid) {
        { std::ofstream file(path, std::ios::binary); file << text; }
        check(!load_settings(path.c_str(), restored, error) && same(s, restored) && !error.empty(), "malformed settings reject transactionally");
    }
    { std::ofstream file(path, std::ios::binary); const char text[] = "version=1\0\n"; file.write(text, sizeof(text) - 1); }
    check(!load_settings(path.c_str(), restored, error) && same(s, restored), "NUL in config rejected");
    const auto good = s;
    s.bios = "../bad.bin"; check(!save_settings(path.c_str(), s, error), "invalid filename cannot be saved"); s = good;
    s.bindings[0] = 0x40000000; check(!save_settings(path.c_str(), s, error), "invalid physical key cannot be saved"); s = good;
    check(!save_settings((path + "/missing").c_str(), s, error), "save failure reports error");
    check(save_settings(path.c_str(), s, error), "replace saved configuration");
    s.iso = "second.iso"; check(save_settings(path.c_str(), s, error) && load_settings(path.c_str(), restored, error) && same(s, restored), "replace keeps latest selections");
    const Settings defaults;
    check(mapped_buttons(defaults, 0) == 0, "idle controller");
    check(mapped_buttons(defaults, 0x4000) == (1 << 14), "CROSS");
    check(mapped_buttons(defaults, 0x8020) == ((1 << 15) | (1 << 5)), "SQUARE plus RIGHT");
    check(mapped_buttons(defaults, 0x101) == (1 << 8), "L2 chord suppresses SELECT and L1");
    check(mapped_buttons(defaults, 0x201) == (1 << 9), "R2 chord suppresses SELECT and R1");
    check(mapped_buttons(defaults, 0x8001) == (1 << 1), "L3 chord");
    check(mapped_buttons(defaults, 0x2001) == (1 << 2), "R3 chord");
    check(mapped_buttons(defaults, 0x108) == ((1 << 10) | (1 << 3)), "L1 and START");
    check(mapped_buttons(s, 0x8000) == (1 << 14), "swapped CROSS binding");
    s.bindings[14] = 0; check(mapped_buttons(s, 0x8000) == 0, "unbound button");
    check(mapped_axis(128,16) == 128 && mapped_axis(112,16) == 128 && mapped_axis(144,16) == 128, "stick deadzone inclusive");
    check(mapped_axis(111,16) == 111 && mapped_axis(145,16) == 145 && mapped_axis(0,16) == 0 && mapped_axis(255,16) == 255, "stick range retained");
    check(safe_basename("Game (USA).iso") && !safe_basename("../game.iso") && !safe_basename("ux0:game.iso") && !safe_basename(".") && !safe_basename("bad\n.iso"), "safe file selections");
    check(display_text("A\033[2J\nB") == "A?[2J?B" && display_text("abcdef", 3) == "abc...", "terminal control bytes filtered");
    std::remove(path.c_str()); rmdir(folder.data());
    std::printf("PREBILD SETTINGS %d/%d %s\n", checks - failures, checks, failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}

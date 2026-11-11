// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/prebild.hpp"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vitasx2::prebild {
const std::array<const char*, 16> button_names{{"SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT",
    "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE"}};
bool safe_basename(const std::string& name) {
    if (name.empty() || name.size() > 255 || name == "." || name == "..") return false;
    for (unsigned char c : name) if (c < 32 || c > 126 || c == '/' || c == '\\' || c == ':' || c == '=') return false;
    return true;
}
std::string display_text(const std::string& text, std::size_t maximum) {
    std::string out;
    for (unsigned char c : text) {
        if (out.size() == maximum) { out += "..."; break; }
        out += c >= 32 && c < 127 ? char(c) : '?';
    }
    return out;
}
namespace {
bool valid(const Settings& s) {
    if (s.deadzone > 64 || (!s.bios.empty() && !safe_basename(s.bios)) || (!s.iso.empty() && !safe_basename(s.iso))) return false;
    for (u32 b : s.bindings) if (b & ~physical_mask) return false;
    return true;
}
bool number(const std::string& text, unsigned long& out) {
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) return false;
    errno = 0; char* end;
    out = std::strtoul(text.c_str(), &end, 10);
    return errno == 0 && *end == 0;
}
}
bool load_settings(const char* path, Settings& settings, std::string& error) {
    error.clear(); FILE* fp = std::fopen(path, "rb");
    if (!fp) { error = "Cannot open settings.ini"; return false; }
    char buf[8193]; const auto n = std::fread(buf, 1, sizeof(buf), fp);
    const bool bad_read = std::ferror(fp); std::fclose(fp);
    if (bad_read || n > 8192 || std::memchr(buf, 0, n)) { error = "Invalid or oversized settings.ini"; return false; }
    Settings candidate; bool version_seen = false; std::array<bool, 20> seen{};
    std::string text(buf, n); std::size_t at = 0;
    while (at < text.size()) {
        const auto end = text.find('\n', at);
        auto line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] != '#') {
            const auto eq = line.find('=');
            if (eq == std::string::npos) { error = "Malformed settings line"; return false; }
            const auto key = line.substr(0, eq), value = line.substr(eq + 1);
            unsigned slot = 20; unsigned long v;
            if (key == "version") {
                slot = 16;
                if (value != "1") { error = "Unsupported settings version"; return false; }
                version_seen = true;
            } else if (key == "deadzone") {
                slot = 17;
                if (!number(value, v) || v > 64) { error = "Invalid stick deadzone"; return false; }
                candidate.deadzone = static_cast<unsigned>(v);
            } else if (key == "bios" || key == "iso") {
                slot = key == "bios" ? 18 : 19;
                if (!value.empty() && !safe_basename(value)) { error = "Invalid selected filename"; return false; }
                (key == "bios" ? candidate.bios : candidate.iso) = value;
            } else if (key.substr(0, 4) == "map.") {
                unsigned long index;
                if (!number(key.substr(4), index) || index >= 16 || !number(value, v) || v > physical_mask || (v & ~physical_mask)) {
                    error = "Invalid button binding"; return false;
                }
                slot = static_cast<unsigned>(index); candidate.bindings[slot] = static_cast<u32>(v);
            } else { error = "Unknown settings key"; return false; }
            if (seen[slot]) { error = "Duplicate settings key"; return false; }
            seen[slot] = true;
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
    if (!version_seen || !valid(candidate)) { error = "Invalid settings.ini"; return false; }
    settings = std::move(candidate); return true;
}
bool save_settings(const char* path, const Settings& settings, std::string& error) {
    error.clear();
    if (!valid(settings)) { error = "Invalid control settings or filename"; return false; }
    const std::string temporary = std::string(path) + ".tmp";
    FILE* fp = std::fopen(temporary.c_str(), "wb");
    if (!fp) { error = "Cannot write settings temporary file"; return false; }
    bool ok = std::fprintf(fp, "version=1\ndeadzone=%u\nbios=%s\niso=%s\n", settings.deadzone, settings.bios.c_str(), settings.iso.c_str()) > 0;
    for (unsigned i = 0; i < settings.bindings.size(); ++i)
        if (std::fprintf(fp, "map.%u=%u\n", i, settings.bindings[i]) < 0) ok = false;
    if (std::fflush(fp)) ok = false;
    if (std::fclose(fp)) ok = false;
    if (!ok || std::rename(temporary.c_str(), path)) {
        std::remove(temporary.c_str()); error = "Cannot finish saving settings.ini"; return false;
    }
    return true;
}
u16 mapped_buttons(const Settings& settings, u32 physical) {
    u32 chords = 0;
    for (u32 b : settings.bindings)
        if (b && (b & (b - 1)) && (physical & b) == b) chords |= b;
    u16 pressed = 0;
    for (unsigned i = 0; i < settings.bindings.size(); ++i) {
        const u32 b = settings.bindings[i];
        if (b && (physical & b) == b && ((b & (b - 1)) || !(chords & b))) pressed |= u16(1u << i);
    }
    return pressed;
}
u8 mapped_axis(u8 raw, unsigned deadzone) {
    const int delta = int(raw) - 128;
    return delta >= -int(deadzone) && delta <= int(deadzone) ? u8(128) : raw;
}
} // namespace vitasx2::prebild

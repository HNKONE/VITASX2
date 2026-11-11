// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
#include <string>

namespace vitasx2::prebild {
inline constexpr const char* version = "0.53.0-prebild.1";
inline constexpr const char* title_id = "HNKVITAPB";
inline constexpr const char* data_root = "ux0:data/VITASX2-prebild";
inline constexpr const char* bios_dir = "ux0:data/VITASX2-prebild/bios";
inline constexpr const char* games_dir = "ux0:data/VITASX2-prebild/iso";
inline constexpr const char* config_path = "ux0:data/VITASX2-prebild/settings.ini";
inline constexpr const char* log_path = "ux0:data/VITASX2-prebild/logs/session.log";
inline constexpr u32 physical_mask = 0xf3f9;
inline constexpr u32 exit_chord = 0x0009; // Vita START + SELECT; independent of remaps.
struct Settings {
    // PS2 button order: SELECT L3 R3 START UP RIGHT DOWN LEFT L2 R2 L1 R1 TRIANGLE CIRCLE CROSS SQUARE.
    std::array<u32, 16> bindings{{1, 1|0x8000, 1|0x2000, 8, 0x10, 0x20, 0x40, 0x80,
        1|0x100, 1|0x200, 0x100, 0x200, 0x1000, 0x2000, 0x4000, 0x8000}};
    unsigned deadzone = 16;
    std::string bios, iso;
};
extern const std::array<const char*, 16> button_names;
bool safe_basename(const std::string& name);
std::string display_text(const std::string& text, std::size_t maximum = 90);
// Rejected configuration leaves settings intact. Save uses temporary file + rename.
bool load_settings(const char* path, Settings& settings, std::string& error);
bool save_settings(const char* path, const Settings& settings, std::string& error);
u16 mapped_buttons(const Settings& settings, u32 physical);
u8 mapped_axis(u8 raw, unsigned deadzone);
} // namespace vitasx2::prebild

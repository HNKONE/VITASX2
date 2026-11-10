// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/elf.hpp"

#include <cstdio>
#include <cstring>

namespace vitasx2 {
namespace {
u16 le16(const u8* p) { return u16(p[0]) | (u16(p[1]) << 8); }
u32 le32(const u8* p) {
    return u32(p[0]) | (u32(p[1]) << 8) | (u32(p[2]) << 16) | (u32(p[3]) << 24);
}
struct Segment { u32 offset, address, filesz, memsz, flags; };
u32 canonical(u32 address) {
    return address >= 0x80000000u && address < 0xc0000000u ? address & 0x1fffffffu : address;
}
} // namespace

bool load_elf(Cpu& cpu, const std::vector<u8>& file, std::string& error) {
    error.clear();
    auto bad = [&](const char* message) { error = message; return false; };
    if (!cpu.ready()) return bad("Could not allocate 32 MiB EE RAM");
    if (file.size() < 52) return bad("Truncated ELF header");
    const u8* h = file.data();
    if (std::memcmp(h, "\x7f" "ELF", 4)) return bad("Not an ELF file");
    if (h[4] != 1 || h[5] != 1 || h[6] != 1)
        return bad("Requires ELF32 little-endian version 1");
    if (le16(h + 16) != 2 || le16(h + 18) != 8 || le32(h + 20) != 1)
        return bad("Requires a static MIPS ET_EXEC ELF");
    if (le16(h + 40) != 52 || le16(h + 42) != 32)
        return bad("Unexpected ELF/program-header size");
    const u32 entry = le32(h + 24), phoff = le32(h + 28);
    const u16 count = le16(h + 44);
    if (!count || count > 128 || u64(phoff) + u64(count) * 32 > file.size())
        return bad("Invalid program-header table");
    if ((entry & 3) || !cpu.main_ram_mapped(entry, 4)) return bad("Entry point is outside aligned EE RAM");

    std::vector<Segment> segments;
    bool entry_executable = false;
    for (unsigned i = 0; i < count; ++i) {
        const u8* p = h + phoff + i * 32;
        const u32 type = le32(p);
        if (type == 2 || type == 3) return bad("Dynamic linking is not supported");
        if (type != 1) continue;
        Segment seg{le32(p + 4), le32(p + 8), le32(p + 16), le32(p + 20), le32(p + 24)};
        const u32 alignment = le32(p + 28);
        if (seg.filesz > seg.memsz || u64(seg.offset) + seg.filesz > file.size())
            return bad("Truncated or invalid PT_LOAD data");
        if (alignment > 1 && ((alignment & (alignment - 1))
            || ((seg.address - seg.offset) & (alignment - 1))))
            return bad("Invalid PT_LOAD alignment");
        if (!seg.memsz) continue;
        if (!cpu.main_ram_mapped(seg.address, seg.memsz)) return bad("PT_LOAD is outside EE RAM");
        const u64 begin = canonical(seg.address), end = begin + seg.memsz;
        for (const auto& other : segments) {
            const u64 ob = canonical(other.address), oe = ob + other.memsz;
            if (begin < oe && ob < end) return bad("Overlapping PT_LOAD segments");
        }
        const u64 ep = canonical(entry);
        if ((seg.flags & 1) && ep >= begin && ep + 4 <= end) entry_executable = true;
        segments.push_back(seg);
    }
    if (!entry_executable) return bad("Entry point is not in an executable PT_LOAD segment");
    // The validated ELF starts an isolated RAM lab session. Rejected ELFs leave
    // an installed ROM and all execution state intact.
    cpu.clear_rom();
    cpu.reset(entry);
    // reset zeroes BSS too; all segments have already been validated.
    for (const auto& seg : segments)
        if (seg.filesz) cpu.copy_to_ram(seg.address, h + seg.offset, seg.filesz);
    return true;
}

bool load_elf_file(Cpu& cpu, const char* path, std::string& error) {
    FILE* fp = std::fopen(path, "rb");
    if (!fp) { error = "Cannot open ELF file"; return false; }
    if (std::fseek(fp, 0, SEEK_END) != 0) {
        std::fclose(fp); error = "Cannot seek ELF file"; return false;
    }
    const long length = std::ftell(fp);
    constexpr long max_file_size = 16 * 1024 * 1024;
    if (length < 52 || length > max_file_size) {
        std::fclose(fp); error = "ELF must be between 52 bytes and 16 MiB"; return false;
    }
    std::rewind(fp);
    std::vector<u8> bytes(static_cast<std::size_t>(length));
    const bool ok = std::fread(bytes.data(), 1, bytes.size(), fp) == bytes.size();
    std::fclose(fp);
    if (!ok) { error = "Could not read complete ELF file"; return false; }
    return load_elf(cpu, bytes, error);
}
} // namespace vitasx2

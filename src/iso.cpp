// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iso.hpp"
#include "vitasx2/elf.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <limits>
#ifdef __vita__
#include <psp2/io/fcntl.h>
#else
#include <sys/types.h>
#endif

namespace vitasx2 {
namespace {
constexpr u64 sector_size = 2048;
constexpr u32 max_directory = 8 * 1024 * 1024, max_elf = 16 * 1024 * 1024;
u16 le16(const u8* p) { return u16(p[0]) | u16(p[1]) << 8; }
u32 le32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }
u32 be32(const u8* p) { return u32(p[3]) | u32(p[2]) << 8 | u32(p[1]) << 16 | u32(p[0]) << 24; }
bool both32(const u8* p, u32& n) { n = le32(p); return n == be32(p + 4); }
bool both16(const u8* p, u16& n) { n = le16(p); return n == (u16(p[3]) | u16(p[2]) << 8); }
std::string trim(std::string s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
std::string upper(std::string s) {
    for (char& c : s) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return s;
}
std::string normal_name(std::string s) {
    s = upper(s);
    const auto version = s.find(';');
    if (version != std::string::npos) s.resize(version);
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}
class File {
#ifdef __vita__
    int fd_ = -1;
#else
    FILE* fp_ = nullptr;
#endif
public:
    u64 size = 0;
    ~File() {
#ifdef __vita__
        if (fd_ >= 0) sceIoClose(fd_);
#else
        if (fp_) std::fclose(fp_);
#endif
    }
    bool open(const char* path) {
#ifdef __vita__
        fd_ = sceIoOpen(path, SCE_O_RDONLY, 0);
        if (fd_ < 0) return false;
        const auto n = sceIoLseek(fd_, 0, SCE_SEEK_END);
#else
        fp_ = std::fopen(path, "rb");
        if (!fp_ || fseeko(fp_, 0, SEEK_END)) return false;
        const auto n = ftello(fp_);
#endif
        if (n < 0) return false;
        size = u64(n);
        return true;
    }
    bool read(u64 at, void* dest, std::size_t bytes) {
        if (at > size || bytes > size - at || at > u64(std::numeric_limits<s64>::max())) return false;
#ifdef __vita__
        if (sceIoLseek(fd_, static_cast<SceOff>(at), SCE_SEEK_SET) != static_cast<SceOff>(at)) return false;
        auto* out = static_cast<u8*>(dest);
        while (bytes) {
            const auto n = sceIoRead(fd_, out, static_cast<unsigned>(std::min<std::size_t>(bytes, 65536)));
            if (n <= 0) return false;
            out += n; bytes -= n;
        }
        return true;
#else
        if (fseeko(fp_, static_cast<off_t>(at), SEEK_SET)) return false;
        return std::fread(dest, 1, bytes, fp_) == bytes;
#endif
    }
};
struct Entry { u32 lba = 0, bytes = 0; bool directory = false; std::string name; };
class Image {
    File file_;
    u32 blocks_ = 0;
    Entry root_;
    bool record(const u8* p, unsigned available, Entry& out, std::string& error) {
        if (available < 34 || p[0] < 34 || p[0] > available || p[32] == 0 || 33u + p[32] > p[0]) {
            error = "Malformed ISO directory record"; return false;
        }
        u16 volume;
        if (!both32(p + 2, out.lba) || !both32(p + 10, out.bytes) || !both16(p + 28, volume) || volume != 1) {
            error = "Inconsistent ISO extent or unsupported volume sequence"; return false;
        }
        if (p[1] || p[26] || p[27] || (p[25] & 0x80)) {
            error = "Extended, interleaved or multi-extent ISO files are unsupported"; return false;
        }
        if (out.lba > blocks_ || u64(out.bytes) > u64(blocks_ - out.lba) * sector_size) {
            error = "ISO extent is outside volume"; return false;
        }
        out.directory = (p[25] & 2) != 0;
        out.name.assign(reinterpret_cast<const char*>(p + 33), p[32]);
        return true;
    }
    bool child(const Entry& dir, const std::string& wanted, Entry& out, std::string& error) {
        if (!dir.directory || dir.bytes > max_directory) { error = "Invalid or oversized ISO directory"; return false; }
        std::array<u8, sector_size> block{};
        for (u64 base = 0; base < dir.bytes; base += sector_size) {
            const auto length = static_cast<unsigned>(std::min<u64>(sector_size, dir.bytes - base));
            if (!file_.read(u64(dir.lba) * sector_size + base, block.data(), length)) { error = "Cannot read ISO directory"; return false; }
            for (unsigned offset = 0; offset < length;) {
                const u8 count = block[offset];
                if (!count) break; // Records never cross logical-sector boundaries.
                Entry e;
                if (!record(block.data() + offset, length - offset, e, error)) return false;
                if (normal_name(e.name) == normal_name(wanted)) { out = std::move(e); return true; }
                offset += count;
            }
        }
        error = "File not found in ISO: " + wanted; return false;
    }
public:
    u64 bytes() const { return file_.size; }
    std::string volume;
    bool open(const char* path, std::string& error) {
        if (!file_.open(path)) { error = "Cannot open ISO file"; return false; }
        if (file_.size < 18 * sector_size || file_.size % sector_size) {
            error = "Expected raw ISO with 2048-byte sectors (not BIN, CHD or compressed data)"; return false;
        }
        std::array<u8, sector_size> block{};
        bool found = false;
        for (unsigned lba = 16; lba < 48 && u64(lba + 1) * sector_size <= file_.size; ++lba) {
            if (!file_.read(u64(lba) * sector_size, block.data(), block.size()) || std::memcmp(block.data() + 1, "CD001", 5) || block[6] != 1) {
                error = "Invalid ISO9660 volume descriptor"; return false;
            }
            if (block[0] == 255) break;
            if (block[0] != 1) continue;
            u16 logical_size;
            if (!both32(block.data() + 80, blocks_) || !both16(block.data() + 128, logical_size) || logical_size != sector_size ||
                blocks_ < 18 || u64(blocks_) * sector_size > file_.size) {
                error = "Invalid ISO volume size or logical block size"; return false;
            }
            volume = trim(std::string(reinterpret_cast<const char*>(block.data() + 40), 32));
            if (!record(block.data() + 156, block.size() - 156, root_, error) || !root_.directory || !root_.bytes || root_.bytes > max_directory) {
                if (error.empty()) error = "Invalid ISO root directory";
                return false;
            }
            found = true; break;
        }
        if (!found) error = "ISO9660 primary volume descriptor not found";
        return found;
    }
    bool find(const std::string& path, Entry& out, std::string& error) {
        if (path.empty() || path.size() > 1024) { error = "Invalid ISO path"; return false; }
        Entry current = root_;
        std::size_t at = 0; unsigned depth = 0;
        while (at < path.size()) {
            const auto end = path.find('/', at);
            const auto part = path.substr(at, end == std::string::npos ? std::string::npos : end - at);
            if (part.empty() || part == "." || part == ".." || part.size() > 255 || ++depth > 16 || part.find_first_of(":\\") != std::string::npos) {
                error = "Invalid ISO path component"; return false;
            }
            Entry next;
            if (!child(current, part, next, error)) return false;
            current = std::move(next);
            if (end == std::string::npos) { out = std::move(current); return true; }
            at = end + 1;
            if (at == path.size()) break;
        }
        error = "Invalid trailing ISO path separator"; return false;
    }
    bool read(const Entry& e, u32 maximum, std::vector<u8>& out, std::string& error) {
        if (e.directory || !e.bytes || e.bytes > maximum) { error = "ISO file is empty, a directory or above size limit"; return false; }
        std::vector<u8> bytes(e.bytes);
        if (!file_.read(u64(e.lba) * sector_size, bytes.data(), bytes.size())) { error = "Could not read complete ISO file"; return false; }
        out.swap(bytes); return true;
    }
};
bool boot_path(const std::vector<u8>& bytes, std::string& path, std::string& error) {
    if (std::find(bytes.begin(), bytes.end(), 0) != bytes.end()) { error = "SYSTEM.CNF contains NUL bytes"; return false; }
    std::string text(bytes.begin(), bytes.end());
    std::size_t at = 0;
    while (at < text.size()) {
        const auto end = text.find('\n', at);
        const auto line = trim(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
        const auto eq = line.find('=');
        if (eq != std::string::npos && upper(trim(line.substr(0, eq))) == "BOOT2") {
            if (!path.empty()) { error = "Ambiguous duplicate BOOT2 in SYSTEM.CNF"; return false; }
            auto value = trim(line.substr(eq + 1));
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
            if (upper(value.substr(0, 7)) != "CDROM0:") { error = "BOOT2 must refer to cdrom0:"; return false; }
            value = value.substr(7);
            std::replace(value.begin(), value.end(), '\\', '/');
            while (!value.empty() && value.front() == '/') value.erase(value.begin());
            if (value.empty() || value.size() > 1024 || value.find_first_of("\r\n\t") != std::string::npos) { error = "Invalid BOOT2 executable path"; return false; }
            path = std::move(value);
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
    if (path.empty()) { error = "SYSTEM.CNF has no BOOT2 entry (PS1 discs are unsupported)"; return false; }
    return true;
}
} // namespace
bool read_iso_boot(const char* path, IsoBoot& boot, std::vector<u8>& elf, std::string& error) {
    error.clear();
    Image iso; Entry cnf_entry, elf_entry;
    std::vector<u8> cnf, executable;
    IsoBoot candidate;
    if (!iso.open(path, error) || !iso.find("SYSTEM.CNF;1", cnf_entry, error) || !iso.read(cnf_entry, 65536, cnf, error) ||
        !boot_path(cnf, candidate.executable, error) || !iso.find(candidate.executable, elf_entry, error) || !iso.read(elf_entry, max_elf, executable, error)) return false;
    candidate.volume = iso.volume; candidate.image_bytes = iso.bytes(); candidate.executable_bytes = elf_entry.bytes;
    boot = std::move(candidate); elf.swap(executable); return true;
}
bool load_iso_boot(Cpu& cpu, const char* path, IsoBoot& boot, std::string& error) {
    IsoBoot candidate; std::vector<u8> elf;
    if (!read_iso_boot(path, candidate, elf, error) || !load_elf(cpu, elf, error)) return false;
    boot = std::move(candidate); return true;
}
} // namespace vitasx2

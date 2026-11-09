// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base = 0x00100000, vector = 0x80000180, brk = 13, eret = 0x42000018;
u32 imm(unsigned op, unsigned rs, unsigned rt, int value) {
    return (op << 26) | (rs << 21) | (rt << 16) | u16(value);
}
u32 cp0(bool write, unsigned rt, unsigned rd) {
    return (0x10u << 26) | (write ? 4u << 21 : 0) | (rt << 16) | (rd << 11);
}
void words(Cpu& c, u32 at, std::initializer_list<u32> code) {
    for (u32 word : code) { c.write(at, 4, word); at += 4; }
}
void restart(Cpu& c, std::initializer_list<u32> code) {
    c.pc = base; c.next_pc = base + 4; c.stop = Stop::Running;
    c.delay_slot = false; c.instructions = c.exception_count = 0;
    c.exception = {}; c.cp0 = {}; c.exception_mode = ExceptionMode::Stop;
    std::memset(&c.GPR, 0, sizeof(c.GPR));
    words(c, base, code);
}
u64 read(Cpu& c, u32 at, unsigned bytes = 4) { u64 value = 0; c.read(at, bytes, value); return value; }
} // namespace

TestStats system_tests(Cpu& c, Emit emit, void* context, unsigned first_index) {
    TestStats stats;
    auto check = [&](const char* name, bool ok) {
        ++stats.total; if (ok) ++stats.passed;
        char line[160];
        std::snprintf(line, sizeof(line), "%s %02u %s", ok ? "PASS" : "FAIL", first_index + stats.total, name);
        emit(context, line);
    };
    c.reset(base);
    const u32 spr = Cpu::scratch_base;
    restart(c, {imm(0x2b, 1, 2, 0), imm(0x23, 1, 3, 0), brk});
    c.GPR.r[1].UD[0] = spr; c.GPR.r[2].UD[0] = 0x89abcdef;
    c.write(0, 4, 0x11223344);
    check("Scratchpad SW/LW isolated from main RAM", c.run(8) == Stop::Break
        && c.GPR.r[3].UD[0] == 0xffffffff89abcdefULL && read(c, 0) == 0x11223344);

    bool bounds = true;
    for (unsigned width : {1u, 2u, 4u, 8u}) {
        bounds &= c.write(spr + Cpu::scratch_size - width, width, 0x1122334455667788ULL);
        bounds &= c.mapped(spr + Cpu::scratch_size - width, width);
        bounds &= !c.write(spr + Cpu::scratch_size - width + 1, width + 1, 0);
    }
    bounds &= !c.mapped(spr - 1, 2) && !c.mapped(spr + Cpu::scratch_size, 1)
        && !c.mapped(0xf0000000, 1) && !c.main_ram_mapped(spr, 4);
    check("Scratchpad exact bounds and no fake aliases", bounds);

    restart(c, {imm(0x1f, 1, 2, 15), imm(0x1e, 1, 3, 7), brk});
    c.GPR.r[1].UD[0] = spr + Cpu::scratch_size - 16;
    c.GPR.r[2].UD[0] = 0x1122334455667788ULL; c.GPR.r[2].UD[1] = 0x99aabbccddeeff00ULL;
    check("Scratchpad LQ/SQ last 128-bit block", c.run(8) == Stop::Break
        && c.GPR.r[3].UD[0] == c.GPR.r[2].UD[0] && c.GPR.r[3].UD[1] == c.GPR.r[2].UD[1]);

    restart(c, {imm(0x2c, 1, 2, 7), imm(0x2d, 1, 2, 0), imm(0x1a, 1, 3, 7), imm(0x1b, 1, 3, 0), brk});
    c.GPR.r[1].UD[0] = spr + 3; c.GPR.r[2].UD[0] = 0xfedcba9876543210ULL;
    check("Scratchpad unaligned 64-bit merge pairs", c.run(8) == Stop::Break && c.GPR.r[3].UD[0] == c.GPR.r[2].UD[0]);

    c.write(spr, 8, ~u64(0)); c.reset(base);
    bool reset_ok = read(c, spr, 8) == 0 && read(c, spr + Cpu::scratch_size - 8, 8) == 0;
    c.pc = spr; c.next_pc = spr + 4; c.write(spr, 4, brk);
    reset_ok &= c.run(1) == Stop::AddressError && c.fault_pc == spr && !c.exception.valid;
    check("Scratch reset clears data; fetch stays RAM-only", reset_ok);

    restart(c, {cp0(true, 1, 12), cp0(false, 2, 12), cp0(true, 3, 14), cp0(false, 4, 14),
                cp0(true, 5, 30), cp0(false, 6, 30), cp0(false, 7, 15), brk});
    c.GPR.r[1].UD[0] = 0xf0ffffff; c.GPR.r[3].UD[0] = 0x80123456; c.GPR.r[5].UD[0] = 0x81234567;
    c.GPR.r[4].UD[1] = 0x123456789abcdef0ULL;
    check("MFC0/MTC0 masks, sign-extension and PRId", c.run(16) == Stop::Break
        && c.GPR.r[2].UD[0] == u64(s64(s32(0xf0ffffffu & 0xf0c79c1fu)))
        && c.GPR.r[4].UD[0] == 0xffffffff80123456ULL && c.GPR.r[4].UD[1] == 0x123456789abcdef0ULL
        && c.GPR.r[6].UD[0] == 0xffffffff81234567ULL && c.GPR.r[7].UD[0] == 0x2e20);

    bool unsupported = true;
    for (u32 code : {cp0(true, 1, 15), cp0(true, 1, 13), cp0(false, 0, 9), cp0(false, 2, 14) | 1u, 0x42000001u}) {
        restart(c, {code, brk}); c.cp0.epc = 0x1234; c.GPR.r[1].UD[0] = ~u64(0);
        unsupported &= c.run(4) == Stop::Unsupported && c.cp0.epc == 0x1234 && c.cp0.status == 0;
    }
    check("Unimplemented/malformed CP0 operations stop", unsupported);

    restart(c, {imm(4, 0, 0, 1), 12, brk});
    bool snapshot = c.run(8) == Stop::Exception && c.cp0.epc == base && c.cp0.cause == 0x80000020u
        && (c.cp0.status & Cpu::status_exl) && !c.exception.dispatched;
    check("Default mode keeps diagnostic stop and CP0 state", snapshot);

    // Handler explicitly advances EPC by one instruction and returns immediately.
    auto handler = [&](int advance) {
        words(c, vector, {cp0(false, 26, 14), imm(9, 26, 26, advance), cp0(true, 26, 14), eret});
    };
    restart(c, {12, imm(9, 0, 2, 42), brk}); handler(4);
    c.exception_mode = ExceptionMode::Vector;
    check("SYSCALL -> RAM handler -> ERET -> resume", c.run(32) == Stop::Break
        && c.GPR.r[2].UD[0] == 42 && c.instructions == 7 && c.exception_count == 1
        && c.cp0.epc == base + 4 && !(c.cp0.status & Cpu::status_exl)
        && c.exception.vector == vector && c.exception.dispatched && c.exception.epc == base);

    bool delayed = true;
    for (unsigned branch_op : {4u, 5u}) {
        restart(c, {imm(branch_op, 0, 0, 2), 12, imm(9, 0, 2, 21), brk}); handler(8);
        c.exception_mode = ExceptionMode::Vector;
        delayed &= c.run(32) == Stop::Break && c.GPR.r[2].UD[0] == 21
            && c.exception.epc == base && c.exception.cause == 0x80000020u && !c.delay_slot;
    }
    check("Delay-slot exception discards pending branch", delayed);

    restart(c, {imm(8, 1, 2, 1), imm(9, 0, 3, 7), brk}); handler(4);
    c.GPR.r[1].UD[0] = 0x7fffffff; c.GPR.r[2].UD[0] = 99; c.exception_mode = ExceptionMode::Vector;
    check("Overflow handler leaves destination unchanged", c.run(32) == Stop::Break && c.GPR.r[2].UD[0] == 99
        && c.GPR.r[3].UD[0] == 7 && c.cp0.cause == 0x30);

    restart(c, {imm(0x23, 1, 2, 1), imm(9, 0, 3, 8), brk}); handler(4);
    c.GPR.r[1].UD[0] = spr; c.exception_mode = ExceptionMode::Vector;
    check("Address exception handler sees BadVAddr", c.run(32) == Stop::Break && c.cp0.bad_vaddr == spr + 1
        && c.cp0.cause == 0x10 && c.GPR.r[3].UD[0] == 8);

    restart(c, {12, brk}); c.cp0.status = Cpu::status_exl;
    c.cp0.epc = 0x12345678; c.cp0.cause = 0x80000300; c.exception_mode = ExceptionMode::Vector;
    words(c, vector, {brk});
    check("Nested exception preserves original EPC/BD", c.run(8) == Stop::Break
        && c.cp0.epc == 0x12345678 && c.cp0.cause == 0x80000320 && c.exception_count == 1);

    restart(c, {12, brk}); c.cp0.status = Cpu::status_bev; c.exception_mode = ExceptionMode::Vector;
    check("BEV vector is ROM, never aliased into RAM", c.run(8) == Stop::AddressError
        && c.fault_pc == 0xbfc00380 && c.exception.vector == 0xbfc00380
        && c.exception.dispatched && c.cp0.epc == base);

    restart(c, {eret, imm(9, 0, 2, 99), brk}); c.cp0.status = Cpu::status_exl; c.cp0.epc = base + 8;
    bool returns = c.run(8) == Stop::Break && c.instructions == 2 && c.GPR.r[2].UD[0] == 0
        && !(c.cp0.status & Cpu::status_exl);
    restart(c, {eret, imm(9, 0, 2, 99), brk}); c.cp0.status = Cpu::status_erl | Cpu::status_exl;
    c.cp0.epc = base + 4; c.cp0.error_epc = base + 8;
    returns &= c.run(8) == Stop::Break && c.GPR.r[2].UD[0] == 0
        && !(c.cp0.status & Cpu::status_erl) && (c.cp0.status & Cpu::status_exl);
    check("ERET has no delay; ErrorEPC takes precedence", returns);

    restart(c, {imm(4, 0, 0, 1), eret, brk}); c.cp0.status = Cpu::status_exl; c.cp0.epc = base + 8;
    bool guards = c.run(8) == Stop::Unsupported && (c.cp0.status & Cpu::status_exl);
    restart(c, {12, brk}); c.cp0.status = Cpu::status_erl; c.exception_mode = ExceptionMode::Vector;
    guards &= c.run(8) == Stop::Unsupported && !c.exception.dispatched && c.cp0.status == Cpu::status_erl;
    check("ERET in delay / ERL exception entry rejected", guards);

    restart(c, {eret, brk}); c.cp0.status = Cpu::status_exl; c.cp0.epc = base + 1;
    check("Unaligned ERET target faults after return", c.run(8) == Stop::AddressError
        && c.exception.epc == base + 1 && c.cp0.bad_vaddr == base + 1 && c.exception.cause == 0x10);

    restart(c, {12, imm(9, 0, 2, 3), brk}); handler(4); c.exception_mode = ExceptionMode::Vector;
    for (unsigned i = 0; i < 24 && (c.stop == Stop::Running || c.stop == Stop::Budget); ++i) c.run(1);
    check("Single-step budgets span handler and ERET", c.stop == Stop::Break && c.GPR.r[2].UD[0] == 3
        && c.instructions == 7 && c.exception_count == 1 && !(c.cp0.status & Cpu::status_exl));

    std::vector<u8> elf(0x104, 0);
    auto put16 = [&](unsigned at, u16 value) { elf[at] = u8(value); elf[at + 1] = u8(value >> 8); };
    auto put32 = [&](unsigned at, u32 value) { for (unsigned i = 0; i < 4; ++i) elf[at + i] = u8(value >> (8 * i)); };
    elf[0] = 0x7f; elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F'; elf[4] = elf[5] = elf[6] = 1;
    put16(16, 2); put16(18, 8); put32(20, 1); put32(24, base); put32(28, 52);
    put16(40, 52); put16(42, 32); put16(44, 1);
    put32(52, 1); put32(56, 0x100); put32(60, spr); put32(68, 4); put32(72, 4); put32(76, 5); put32(80, 4);
    put32(0x100, brk); c.write(spr, 4, 0x55); c.cp0.epc = 0x12345678;
    std::string error;
    bool elf_ok = !load_elf(c, elf, error) && error == "PT_LOAD is outside EE RAM";
    put32(24, spr);
    elf_ok &= !load_elf(c, elf, error) && read(c, spr) == 0x55 && c.cp0.epc == 0x12345678;
    check("ELF loader stays RAM-only and transactional", elf_ok);
    return stats;
}
} // namespace vitasx2

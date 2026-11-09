// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base = 0x00100000, data = 0x2000, brk = 13;
u32 imm(unsigned op, unsigned rs, unsigned rt, int value) {
    return (op << 26) | (rs << 21) | (rt << 16) | u16(value);
}
u32 reg(unsigned fn, unsigned rs, unsigned rt, unsigned rd) {
    return (rs << 21) | (rt << 16) | (rd << 11) | fn;
}
u32 mmi(unsigned group, unsigned sub, unsigned rs, unsigned rt, unsigned rd) {
    return (0x1cu << 26) | reg(group, rs, rt, rd) | (sub << 6);
}
void restart(Cpu& c, std::initializer_list<u32> words) {
    c.pc = base; c.next_pc = base + 4; c.stop = Stop::Running;
    c.delay_slot = false; c.instructions = 0; c.exception = {};
    c.cp0 = {}; c.exception_mode = ExceptionMode::Stop; c.exception_count = 0;
    std::memset(&c.GPR, 0, sizeof(c.GPR));
    unsigned i = 0;
    for (u32 word : words) c.write(base + 4 * i++, 4, word);
}
u64 read(Cpu& c, u32 at, unsigned bytes = 8) { u64 value = 0; c.read(at, bytes, value); return value; }
u64 sext32(u64 x) { return u64(s64(s32(x))); }
bool same(const Gpr& a, const Gpr& b) { return a.UD[0] == b.UD[0] && a.UD[1] == b.UD[1]; }
bool snapshot(const Cpu& c, unsigned exception_code, u32 epc, bool delay = false) {
    return c.exception.valid && c.exception.epc == epc
        && c.exception.cause == ((exception_code << 2) | (delay ? 0x80000000u : 0));
}
} // namespace

TestStats extended_tests(Cpu& c, Emit emit, void* context, unsigned first_index) {
    TestStats stats;
    auto check = [&](const char* name, bool ok) {
        ++stats.total; if (ok) ++stats.passed;
        char line[160];
        std::snprintf(line, sizeof(line), "%s %02u %s", ok ? "PASS" : "FAIL", first_index + stats.total, name);
        emit(context, line);
    };
    c.reset(base);

    // Byte-array reference models are independent of the core's lane-merging algorithm.
    for (unsigned bytes : {4u, 8u}) {
        bool loads_ok = true, stores_ok = true;
        for (bool left : {false, true}) for (unsigned offset = 0; offset < bytes; ++offset) {
            const unsigned load_op = bytes == 4 ? (left ? 0x22 : 0x26) : (left ? 0x1a : 0x1b);
            const unsigned store_op = bytes == 4 ? (left ? 0x2a : 0x2e) : (left ? 0x2c : 0x2d);
            const u64 original = 0xa1b2c3d4e5f60718ULL;
            u8 mem[8], expect_reg[8];
            for (unsigned i = 0; i < 8; ++i) { mem[i] = u8(0x80 + i * 7); expect_reg[i] = u8(original >> (8 * i)); }
            if (left) {
                for (unsigned i = 0; i <= offset; ++i) expect_reg[bytes - 1 - offset + i] = mem[i];
            } else {
                for (unsigned i = offset; i < bytes; ++i) expect_reg[i - offset] = mem[i];
            }
            u64 expected = 0;
            for (unsigned i = 0; i < 8; ++i) expected |= u64(expect_reg[i]) << (8 * i);
            if (bytes == 4 && (left || !offset)) expected = sext32(expected);
            restart(c, {imm(load_op, 1, 2, int(offset)), brk});
            c.copy_to_ram(data, mem, 8); c.GPR.r[1].UD[0] = data;
            c.GPR.r[2].UD[0] = original; c.GPR.r[2].UD[1] = 0xdecafbad;
            loads_ok &= c.run(8) == Stop::Break && c.GPR.r[2].UD[0] == expected && c.GPR.r[2].UD[1] == 0xdecafbad;
            // Even a discarded load to r0 must access valid memory.
            restart(c, {imm(load_op, 1, 0, int(offset)), brk}); c.GPR.r[1].UD[0] = 0x10000000;
            loads_ok &= c.run(8) == Stop::AddressError;

            u8 expect_mem[8]; std::memcpy(expect_mem, mem, 8);
            if (left) {
                for (unsigned i = 0; i <= offset; ++i) expect_mem[i] = u8(original >> (8 * (bytes - 1 - offset + i)));
            } else {
                for (unsigned i = offset; i < bytes; ++i) expect_mem[i] = u8(original >> (8 * (i - offset)));
            }
            restart(c, {imm(store_op, 1, 2, int(offset)), brk});
            c.copy_to_ram(data, mem, 8); c.write(data - 1, 1, 0x5a); c.write(data + bytes, 1, 0x5b);
            c.GPR.r[1].UD[0] = data; c.GPR.r[2].UD[0] = original;
            stores_ok &= c.run(8) == Stop::Break && read(c, data - 1, 1) == 0x5a && read(c, data + bytes, 1) == 0x5b;
            for (unsigned i = 0; i < bytes; ++i) stores_ok &= read(c, data + i, 1) == expect_mem[i];
        }
        check(bytes == 4 ? "LWL/LWR all offsets + r0 faults" : "LDL/LDR all offsets + r0 faults", loads_ok);
        check(bytes == 4 ? "SWL/SWR all offsets + guard bytes" : "SDL/SDR all offsets + guard bytes", stores_ok);
    }

    bool pairs_ok = true;
    for (unsigned bytes : {4u, 8u}) for (unsigned offset = 1; offset < bytes; ++offset) {
        const unsigned l = bytes == 4 ? 0x22 : 0x1a, r = bytes == 4 ? 0x26 : 0x1b;
        const unsigned sl = bytes == 4 ? 0x2a : 0x2c, sr = bytes == 4 ? 0x2e : 0x2d;
        const u32 ptr = data + offset;
        const u64 value = bytes == 4 ? 0xf1234567u : 0xf123456789abcdefULL;
        restart(c, {imm(sl, 1, 2, int(bytes - 1)), imm(sr, 1, 2, 0),
                    imm(l, 1, 3, int(bytes - 1)), imm(r, 1, 3, 0), brk});
        c.zero_ram(data, 32); c.write(ptr - 1, 1, 0x6a); c.write(ptr + bytes, 1, 0x6b);
        c.GPR.r[1].UD[0] = ptr; c.GPR.r[2].UD[0] = value;
        pairs_ok &= c.run(16) == Stop::Break && c.GPR.r[3].UD[0] == (bytes == 4 ? sext32(value) : value)
            && read(c, ptr, bytes) == value && read(c, ptr - 1, 1) == 0x6a && read(c, ptr + bytes, 1) == 0x6b;
    }
    check("Unaligned load/store pairs across blocks", pairs_ok);

    bool quad_ok = true;
    for (unsigned offset = 0; offset < 16; ++offset) {
        restart(c, {imm(0x1f, 1, 2, int(offset)), imm(0x1e, 1, 3, int(offset)), brk});
        c.GPR.r[1].UD[0] = data; c.GPR.r[2].UD[0] = 0x1020304050607080ULL;
        c.GPR.r[2].UD[1] = 0xa1b2c3d4e5f60718ULL;
        c.write(data - 1, 1, 0x2a); c.write(data + 16, 1, 0x2b);
        quad_ok &= c.run(8) == Stop::Break && same(c.GPR.r[2], c.GPR.r[3])
            && read(c, data - 1, 1) == 0x2a && read(c, data + 16, 1) == 0x2b;
    }
    restart(c, {imm(0x1e, 1, 1, 15), brk}); c.GPR.r[1].UD[0] = data;
    quad_ok &= c.run(8) == Stop::Break && c.GPR.r[1].UD[0] == 0x1020304050607080ULL;
    check("LQ/SQ align-down all offsets + rs=rt", quad_ok);

    restart(c, {imm(0x1e, 1, 0, 0), brk}); c.GPR.r[1].UD[0] = data;
    bool quad_zero = c.run(8) == Stop::Break && c.GPR.r[0].UD[0] == 0 && c.GPR.r[0].UD[1] == 0;
    restart(c, {imm(0x1e, 1, 0, 0), brk}); c.GPR.r[1].UD[0] = 0x10000000;
    quad_zero &= c.run(8) == Stop::AddressError;
    check("LQ zero destination still checks memory", quad_zero);

    restart(c, {imm(0x1f, 1, 2, 0), brk});
    c.GPR.r[1].UD[0] = Cpu::ram_size - 1; c.GPR.r[2].UD[0] = 7; c.GPR.r[2].UD[1] = 8;
    bool quad_edge = c.run(8) == Stop::Break && read(c, Cpu::ram_size - 16) == 7 && read(c, Cpu::ram_size - 8) == 8;
    restart(c, {imm(0x1f, 1, 2, 0), brk}); c.GPR.r[1].UD[0] = Cpu::ram_size;
    quad_edge &= c.run(8) == Stop::AddressError;
    check("SQ last RAM block and outside boundary", quad_edge);

    bool moves_ok = true;
    for (u32 bits : {0u, 0x80000000u, 0x7fc01234u, 0xffffffffu}) for (unsigned fs : {0u, 31u}) {
        restart(c, {(0x11u << 26) | (4u << 21) | (1u << 16) | (fs << 11),
                    (0x11u << 26) | (2u << 16) | (fs << 11), brk});
        c.GPR.r[1].UD[0] = bits; c.GPR.r[2].UD[1] = 0x12345678;
        moves_ok &= c.run(8) == Stop::Break && c.fpr[fs] == bits
            && c.GPR.r[2].UD[0] == sext32(bits) && c.GPR.r[2].UD[1] == 0x12345678;
    }
    check("MTC1/MFC1 preserve NaN/sign bits, f0/f31", moves_ok);

    restart(c, {imm(0x31, 1, 0, 0), imm(0x39, 1, 0, 4), brk});
    c.GPR.r[1].UD[0] = data; c.write(data, 4, 0x80000001);
    bool fp_memory = c.run(8) == Stop::Break && c.fpr[0] == 0x80000001 && read(c, data + 4, 4) == 0x80000001;
    restart(c, {imm(0x31, 1, 2, 1), brk}); c.GPR.r[1].UD[0] = data; c.fpr[2] = 0x55;
    fp_memory &= c.run(8) == Stop::AddressError && snapshot(c, 4, base) && c.fpr[2] == 0x55;
    restart(c, {imm(0x39, 1, 2, 1), brk}); c.GPR.r[1].UD[0] = data;
    fp_memory &= c.run(8) == Stop::AddressError && snapshot(c, 5, base) && read(c, data, 4) == 0x80000001;
    check("LWC1/SWC1 raw bits + alignment exceptions", fp_memory);

    bool overflow_ok = true;
    for (bool wide : {false, true}) for (unsigned kind = 0; kind < 3; ++kind) for (unsigned dst : {0u, 3u}) {
        const bool sub = kind == 2;
        const u32 opword = kind == 0 ? imm(wide ? 0x18 : 8, 1, dst, sub ? -1 : 1)
            : reg(wide ? (sub ? 0x2e : 0x2c) : (sub ? 0x22 : 0x20), 1, 2, dst);
        restart(c, {opword, brk});
        c.GPR.r[1].UD[0] = sub ? (wide ? 0x8000000000000000ULL : 0x80000000u)
            : (wide ? 0x7fffffffffffffffULL : 0x7fffffffu);
        c.GPR.r[2].UD[0] = 1; c.GPR.r[3].UD[0] = 0x77;
        overflow_ok &= c.run(8) == Stop::Exception && snapshot(c, 12, base) && c.GPR.r[3].UD[0] == 0x77;
    }
    check("ADD/SUB/ADDI 32/64-bit overflow incl r0", overflow_ok);

    restart(c, {reg(0x22, 1, 2, 1), brk}); c.GPR.r[1].UD[0] = 0x1234567880000000ULL;
    c.GPR.r[1].UD[1] = 0xfeedface; c.GPR.r[2].SD[0] = -1;
    bool safe_math = c.run(8) == Stop::Break && c.GPR.r[1].UD[0] == 0xffffffff80000001ULL && c.GPR.r[1].UD[1] == 0xfeedface;
    restart(c, {reg(0x2e, 1, 1, 2), brk}); c.GPR.r[1].UD[0] = 0x8000000000000000ULL;
    safe_math &= c.run(8) == Stop::Break && c.GPR.r[2].UD[0] == 0;
    restart(c, {reg(0x2c, 1, 0, 1), brk}); c.GPR.r[1].UD[0] = 0x8000000000000000ULL;
    safe_math &= c.run(8) == Stop::Break && c.GPR.r[1].UD[0] == 0x8000000000000000ULL;
    check("Checked arithmetic boundaries + aliases", safe_math);

    bool delay_overflow = true;
    for (unsigned branch_op : {4u, 5u}) {
        restart(c, {imm(branch_op, 0, 0, 2), imm(8, 1, 2, 1), 0, brk}); c.GPR.r[1].UD[0] = 0x7fffffff;
        delay_overflow &= c.run(8) == Stop::Exception && snapshot(c, 12, base, true) && c.fault_pc == base + 4;
    }
    restart(c, {imm(0x15, 0, 0, 2), imm(8, 1, 2, 1), brk}); c.GPR.r[1].UD[0] = 0x7fffffff;
    delay_overflow &= c.run(8) == Stop::Break && !c.exception.valid;
    check("Overflow EPC/BD incl untaken/likely branch", delay_overflow);

    bool address_ok = true;
    for (bool store : {false, true}) {
        restart(c, {imm(4, 0, 0, 2), imm(store ? 0x2b : 0x23, 1, 2, 1), 0, brk}); c.GPR.r[1].UD[0] = data;
        address_ok &= c.run(8) == Stop::AddressError && snapshot(c, store ? 5 : 4, base, true)
            && c.exception.bad_vaddr == data + 1;
    }
    check("Address exception EPC/BD/BadVAddr", address_ok);

    restart(c, {reg(8, 1, 0, 0), 0, brk}); c.GPR.r[1].UD[0] = base + 1;
    check("Unaligned instruction fetch after JR", c.run(8) == Stop::AddressError
        && snapshot(c, 4, base + 1) && c.exception.bad_vaddr == base + 1 && c.code == 0);

    restart(c, {12, brk});
    check("SYSCALL captures exception 8", c.run(8) == Stop::Exception && snapshot(c, 8, base));

    bool traps_ok = true;
    const unsigned funcs[] = {0x30, 0x31, 0x32, 0x33, 0x34, 0x36};
    const unsigned rt_codes[] = {8, 9, 10, 11, 12, 14};
    for (unsigned i = 0; i < 6; ++i) for (bool immediate : {false, true}) for (s64 value : {-2LL, 0LL, 2LL}) {
        bool condition = false;
        switch (i) {
        case 0: condition = value >= 0; break; case 1: condition = true; break;
        case 2: condition = value < 0; break; case 3: condition = false; break;
        case 4: condition = value == 0; break; case 5: condition = value != 0; break;
        }
        restart(c, {imm(4, 0, 0, 2), immediate ? imm(1, 1, rt_codes[i], 0) : reg(funcs[i], 1, 0, 0), 0, brk});
        c.GPR.r[1].SD[0] = value;
        const Stop expected = condition ? Stop::Exception : Stop::Break;
        traps_ok &= c.run(8) == expected && (condition ? snapshot(c, 13, base, true) : !c.exception.valid);
    }
    check("12 register/immediate traps in delay slots", traps_ok);

    restart(c, {imm(1, 1, 11, -1), brk}); c.GPR.r[1].UD[0] = 1;
    check("TLTIU sign-extends immediate before compare", c.run(8) == Stop::Exception && snapshot(c, 13, base));

    // Every imported MMI op is checked with distinct byte lanes and all destination
    // alias choices. Expected byte mappings do not call the imported functions.
    struct Case { const char* name; unsigned group, sub; };
    const Case cases[] = {
        {"PAND",9,18},{"PXOR",9,19},{"POR",0x29,18},{"PNOR",0x29,19},
        {"PCPYLD",9,14},{"PCPYUD",0x29,14},{"PEXEH",9,26},{"PEXEW",9,30},
        {"PEXCH",0x29,26},{"PEXCW",0x29,30},{"PCPYH",0x29,27},{"PROT3W",9,31},
        {"PEXTUW",0x28,18},{"PEXTUH",0x28,22},{"PEXTUB",0x28,26},
        {"PEXTLW",8,18},{"PEXTLH",8,22},{"PEXTLB",8,26},
        {"PPACW",8,19},{"PPACH",8,23},{"PPACB",8,27},
        {"PINTH",9,10},{"PINTEH",0x29,10},{"PMFHI",9,8},{"PMFLO",9,9},
        {"PMTHI",0x29,8},{"PMTLO",0x29,9}
    };
    bool mmi_ok = true;
    for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
        bool ok = true;
        for (unsigned dst : {0u, 1u, 2u, 3u}) {
            restart(c, {mmi(cases[k].group, cases[k].sub, 1, 2, dst), brk});
            Gpr a{}, b{}, expected{}, original_hi{}, original_lo{};
            for (unsigned i = 0; i < 16; ++i) {
                a.UC[i] = u8(0x11 + i * 3); b.UC[i] = u8(0x90 + i * 5);
                original_hi.UC[i] = u8(0x40 + i); original_lo.UC[i] = u8(0x60 + i);
            }
            c.GPR.r[1] = a; c.GPR.r[2] = b; c.HI = original_hi; c.LO = original_lo;
            if (k < 4) for (unsigned i = 0; i < 16; ++i) {
                expected.UC[i] = k == 0 ? (a.UC[i] & b.UC[i]) : k == 1 ? (a.UC[i] ^ b.UC[i])
                    : k == 2 ? (a.UC[i] | b.UC[i]) : u8(~(a.UC[i] | b.UC[i]));
            }
            else if (k == 4) { expected.UD[0] = b.UD[0]; expected.UD[1] = a.UD[0]; }
            else if (k == 5) { expected.UD[0] = a.UD[1]; expected.UD[1] = b.UD[1]; }
            else if (k == 6 || k == 8 || k == 10) {
                const unsigned eh[] = {2,1,0,3,6,5,4,7}, ch[] = {0,2,1,3,4,6,5,7}, copy[] = {0,0,0,0,4,4,4,4};
                const unsigned* map = k == 6 ? eh : k == 8 ? ch : copy;
                for (unsigned i = 0; i < 8; ++i) expected.US[i] = b.US[map[i]];
            } else if (k == 7 || k == 9 || k == 11) {
                const unsigned ew[] = {2,1,0,3}, cw[] = {0,2,1,3}, rotate[] = {1,2,0,3};
                const unsigned* map = k == 7 ? ew : k == 9 ? cw : rotate;
                for (unsigned i = 0; i < 4; ++i) expected.UL[i] = b.UL[map[i]];
            } else if (k >= 12 && k <= 17) {
                const unsigned lane_bytes = 4u >> ((k - 12) % 3), half_lanes = 8 / lane_bytes;
                const unsigned first = k <= 14 ? half_lanes : 0;
                for (unsigned i = 0; i < half_lanes; ++i) for (unsigned j = 0; j < lane_bytes; ++j) {
                    expected.UC[(2 * i) * lane_bytes + j] = b.UC[(first + i) * lane_bytes + j];
                    expected.UC[(2 * i + 1) * lane_bytes + j] = a.UC[(first + i) * lane_bytes + j];
                }
            } else if (k >= 18 && k <= 20) {
                const unsigned lane_bytes = 4u >> (k - 18), half_lanes = 8 / lane_bytes;
                for (unsigned i = 0; i < half_lanes; ++i) for (unsigned j = 0; j < lane_bytes; ++j) {
                    expected.UC[i * lane_bytes + j] = b.UC[(2 * i) * lane_bytes + j];
                    expected.UC[8 + i * lane_bytes + j] = a.UC[(2 * i) * lane_bytes + j];
                }
            } else if (k == 21 || k == 22) for (unsigned i = 0; i < 4; ++i) {
                expected.US[2 * i] = b.US[k == 21 ? i : 2 * i];
                expected.US[2 * i + 1] = a.US[k == 21 ? i + 4 : 2 * i];
            }
            else if (k == 23) expected = original_hi;
            else if (k == 24) expected = original_lo;
            const bool halted = c.run(8) == Stop::Break;
            if (k >= 25) ok &= halted && same(k == 25 ? c.HI : c.LO, a);
            else ok &= halted && (dst ? same(c.GPR.r[dst], expected) : same(c.GPR.r[0], Gpr{}));
            if (!ok) break;
        }
        if (!ok) { char line[100]; std::snprintf(line, sizeof(line), "MMI mismatch: %s", cases[k].name); emit(context, line); }
        mmi_ok &= ok;
    }
    check("All 27 MMI ops, 108 destination/alias cases", mmi_ok);

    restart(c, {mmi(9, 1, 1, 2, 3), brk});
    check("Reserved MMI2 selector remains unsupported", c.run(8) == Stop::Unsupported && !c.exception.valid);
    restart(c, {(0x11u << 26) | 1u, brk});
    check("Malformed COP1 transfer rejected", c.run(8) == Stop::Unsupported);

    restart(c, {imm(9, 0, 1, 3), imm(9, 1, 1, -1), imm(5, 1, 0, -2), 0, brk});
    bool chunks_ok = true;
    for (unsigned i = 0; i < 32 && (c.stop == Stop::Running || c.stop == Stop::Budget); ++i)
        c.run(1);
    chunks_ok &= c.stop == Stop::Break && c.GPR.r[1].UD[0] == 0 && c.instructions == 11;
    check("Budget resumes correctly across delay slots", chunks_ok);
    return stats;
}
} // namespace vitasx2

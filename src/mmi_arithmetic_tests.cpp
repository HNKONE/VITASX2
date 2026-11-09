// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>

namespace vitasx2 {
namespace {
constexpr u32 base = 0x00100000, brk = 13;
enum class Kind { Add, Sub, Greater, Max, SignedAdd, SignedSub, Abs, Equal, Min,
    Hybrid, UnsignedAdd, UnsignedSub, Left, Right, Arithmetic, Extract5, Pack5, SignCount };
struct Op { const char* name; unsigned group, sub, bytes; Kind kind; };
const Op ops[] = {
    {"PADDW",8,0,4,Kind::Add},{"PSUBW",8,1,4,Kind::Sub},
    {"PCGTW",8,2,4,Kind::Greater},{"PMAXW",8,3,4,Kind::Max},
    {"PADDH",8,4,2,Kind::Add},{"PSUBH",8,5,2,Kind::Sub},
    {"PCGTH",8,6,2,Kind::Greater},{"PMAXH",8,7,2,Kind::Max},
    {"PADDB",8,8,1,Kind::Add},{"PSUBB",8,9,1,Kind::Sub},{"PCGTB",8,10,1,Kind::Greater},
    {"PADDSW",8,16,4,Kind::SignedAdd},{"PSUBSW",8,17,4,Kind::SignedSub},
    {"PADDSH",8,20,2,Kind::SignedAdd},{"PSUBSH",8,21,2,Kind::SignedSub},
    {"PADDSB",8,24,1,Kind::SignedAdd},{"PSUBSB",8,25,1,Kind::SignedSub},
    {"PABSW",0x28,1,4,Kind::Abs},{"PCEQW",0x28,2,4,Kind::Equal},{"PMINW",0x28,3,4,Kind::Min},
    {"PADSBH",0x28,4,2,Kind::Hybrid},{"PABSH",0x28,5,2,Kind::Abs},
    {"PCEQH",0x28,6,2,Kind::Equal},{"PMINH",0x28,7,2,Kind::Min},
    {"PCEQB",0x28,10,1,Kind::Equal},
    {"PADDUW",0x28,16,4,Kind::UnsignedAdd},{"PSUBUW",0x28,17,4,Kind::UnsignedSub},
    {"PADDUH",0x28,20,2,Kind::UnsignedAdd},{"PSUBUH",0x28,21,2,Kind::UnsignedSub},
    {"PADDUB",0x28,24,1,Kind::UnsignedAdd},{"PSUBUB",0x28,25,1,Kind::UnsignedSub},
    {"PSLLH",0x34,0,2,Kind::Left},{"PSRLH",0x36,0,2,Kind::Right},{"PSRAH",0x37,0,2,Kind::Arithmetic},
    {"PSLLW",0x3c,0,4,Kind::Left},{"PSRLW",0x3e,0,4,Kind::Right},{"PSRAW",0x3f,0,4,Kind::Arithmetic},
    {"PEXT5",8,30,4,Kind::Extract5},{"PPAC5",8,31,4,Kind::Pack5},{"PLZCW",4,0,4,Kind::SignCount}
};
static_assert(sizeof(ops) / sizeof(ops[0]) == 40, "Every new opcode needs an oracle test");
u64 lane(const Gpr& value, unsigned n, unsigned bytes) {
    u64 result = 0;
    for (unsigned j = 0; j < bytes; ++j) result |= u64(value.UC[n * bytes + j]) << (8 * j);
    return result;
}
void set_lane(Gpr& value, unsigned n, unsigned bytes, u64 bits) {
    for (unsigned j = 0; j < bytes; ++j) value.UC[n * bytes + j] = u8(bits >> (8 * j));
}
s64 signed_lane(u64 value, unsigned bits) {
    // Arithmetic definition independent of the imported signed union views.
    return s64(value) - ((value & (u64(1) << (bits - 1))) ? s64(u64(1) << bits) : 0);
}
bool shift(Kind kind) { return kind == Kind::Left || kind == Kind::Right || kind == Kind::Arithmetic; }
bool unary(Kind kind) { return shift(kind) || kind == Kind::Abs || kind == Kind::Extract5 || kind == Kind::Pack5; }
u32 encode(const Op& op, unsigned rs, unsigned rt, unsigned rd, unsigned amount) {
    if (unary(op.kind)) rs = 0;
    if (op.kind == Kind::SignCount) rt = 0;
    return (0x1cu << 26) | (rs << 21) | (rt << 16) | (rd << 11)
        | ((shift(op.kind) ? amount : op.sub) << 6) | op.group;
}
Gpr expected(const Op& op, const Gpr& a, const Gpr& b, Gpr old, unsigned amount) {
    const unsigned bits = op.bytes * 8, count = 16 / op.bytes;
    const u64 mask = (u64(1) << bits) - 1;
    const s64 max = s64(mask >> 1), min = -max - 1;
    if (op.kind == Kind::SignCount) {
        for (unsigned n = 0; n < 2; ++n) {
            const u32 word = u32(lane(a, n, 4)), sign = word >> 31;
            unsigned answer = 0;
            for (int bit = 30; bit >= 0 && ((word >> bit) & 1) == sign; --bit) ++answer;
            set_lane(old, n, 4, answer);
        }
        return old;
    }
    for (unsigned n = 0; n < count; ++n) {
        const u64 ua = lane(a, n, op.bytes), ub = lane(b, n, op.bytes);
        const s64 sa = signed_lane(ua, bits), sb = signed_lane(ub, bits);
        u64 result = 0;
        switch (op.kind) {
        case Kind::Add: result = ua + ub; break;
        case Kind::Sub: result = ua - ub; break;
        case Kind::Greater: result = sa > sb ? mask : 0; break;
        case Kind::Equal: result = ua == ub ? mask : 0; break;
        case Kind::Max: result = sa > sb ? ua : ub; break;
        case Kind::Min: result = sa < sb ? ua : ub; break;
        case Kind::SignedAdd: case Kind::SignedSub: {
            const s64 value = op.kind == Kind::SignedAdd ? sa + sb : sa - sb;
            result = u64(value > max ? max : value < min ? min : value); break;
        }
        case Kind::UnsignedAdd: result = ua + ub > mask ? mask : ua + ub; break;
        case Kind::UnsignedSub: result = ua < ub ? 0 : ua - ub; break;
        case Kind::Abs: result = u64(sb == min ? max : sb < 0 ? -sb : sb); break;
        case Kind::Hybrid: result = n < count / 2 ? ua - ub : ua + ub; break;
        case Kind::Left: result = ub << (amount & (bits - 1)); break;
        case Kind::Right: result = ub >> (amount & (bits - 1)); break;
        case Kind::Arithmetic: {
            const s64 divisor = s64(1) << (amount & (bits - 1));
            result = u64(sb >= 0 ? sb / divisor : (sb + 1) / divisor - 1); break;
        }
        case Kind::Extract5:
            for (unsigned channel = 0; channel < 3; ++channel)
                result |= ((ub >> (5 * channel)) & 31) << (3 + 8 * channel);
            result |= ((ub >> 15) & 1) << 31; break;
        case Kind::Pack5:
            for (unsigned channel = 0; channel < 3; ++channel)
                result |= ((ub >> (3 + 8 * channel)) & 31) << (5 * channel);
            result |= ((ub >> 31) & 1) << 15; break;
        case Kind::SignCount: break;
        }
        set_lane(old, n, op.bytes, result & mask);
    }
    return old;
}
u32 random(u32& seed) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
void restart(Cpu& c, u32 code) {
    c.pc = base; c.next_pc = base + 4; c.stop = Stop::Running; c.delay_slot = false;
    c.instructions = c.exception_count = 0; c.exception = {}; c.cp0 = {};
    c.exception_mode = ExceptionMode::Stop; c.sa = 0x123;
    c.cp0.status = Cpu::status_bev; c.cp0.epc = 0x44556677;
    std::memset(&c.GPR, 0, sizeof(c.GPR));
    c.HI.UD[0] = 0x123456789abcdef0ULL; c.HI.UD[1] = 0xfedcba9876543210ULL;
    c.LO.UD[0] = 0x55aa55aa55aa55aaULL; c.LO.UD[1] = 0xaa55aa55aa55aa55ULL;
    c.write(base, 4, code); c.write(base + 4, 4, brk);
}
bool same(const Gpr& a, const Gpr& b) { return a.UD[0] == b.UD[0] && a.UD[1] == b.UD[1]; }
bool run_case(Cpu& c, const Op& op, Gpr a, Gpr b, unsigned rs, unsigned rt, unsigned rd, unsigned amount) {
    const u32 code = encode(op, rs, rt, rd, amount);
    restart(c, code);
    c.GPR.r[1] = a; c.GPR.r[2] = b;
    c.GPR.r[3].UD[0] = 0x13579bdf2468ace0ULL; c.GPR.r[3].UD[1] = 0x1122334455667788ULL;
    const unsigned source_a = (code >> 21) & 31, source_b = (code >> 16) & 31;
    const Gpr answer = expected(op, c.GPR.r[source_a], c.GPR.r[source_b], c.GPR.r[rd], amount);
    Gpr before[32]; std::memcpy(before, c.GPR.r, sizeof(before));
    const Gpr hi = c.HI, lo = c.LO;
    if (c.run(4) != Stop::Break || c.instructions != 2 || c.exception.valid || c.exception_count
        || c.cp0.status != Cpu::status_bev || c.cp0.epc != 0x44556677 || c.sa != 0x123
        || !same(c.HI, hi) || !same(c.LO, lo)) return false;
    for (unsigned n = 0; n < 32; ++n) {
        if (n == rd && rd != 0) { if (!same(c.GPR.r[n], answer)) return false; }
        else if (!same(c.GPR.r[n], before[n])) return false;
    }
    return true;
}
} // namespace

TestStats mmi_arithmetic_tests(Cpu& c, Emit emit, void* context, unsigned first_index) {
    TestStats stats;
    auto check = [&](const char* name, bool ok) {
        ++stats.total; if (ok) ++stats.passed;
        char line[180];
        std::snprintf(line, sizeof(line), "%s %03u MMI %s", ok ? "PASS" : "FAIL", first_index + stats.total, name);
        emit(context, line);
    };
    c.reset(base);
    const unsigned aliases[][3] = {{1,2,3},{1,2,1},{1,2,2},{1,2,0},{1,1,1},{0,2,3},{1,0,3},{0,0,3}};
    for (const Op& op : ops) {
        bool ok = true;
        u32 seed = 0x7140c0de;
        const unsigned samples = shift(op.kind) ? 12 : 32;
        const u64 mask = (u64(1) << (op.bytes * 8)) - 1, sign = (mask + 1) / 2;
        for (unsigned sample = 0; sample < samples && ok; ++sample) {
            Gpr a{}, b{};
            for (unsigned n = 0; n < 16 / op.bytes; ++n) {
                u64 ua = random(seed) & mask, ub = random(seed) & mask;
                switch (sample) {
                case 0: ua = ub = 0; break; case 1: ua = ub = mask; break;
                case 2: ua = sign; ub = 1; break; case 3: ua = sign - 1; ub = 1; break;
                case 4: ua = 0; ub = mask; break; case 5: ua = sign; ub = mask; break;
                case 6: ua = mask; ub = 1; break; case 7: ua = 0x55555555u & mask; ub = 0xaaaaaaaau & mask; break;
                case 8: ub = ua; break;
                }
                set_lane(a, n, op.bytes, ua); set_lane(b, n, op.bytes, ub);
            }
            for (unsigned amount = 0; amount < (shift(op.kind) ? 32u : 1u) && ok; ++amount)
                for (const auto& alias : aliases) {
                    if (!run_case(c, op, a, b, alias[0], alias[1], alias[2], amount)) {
                        char detail[180];
                        std::snprintf(detail, sizeof(detail), "Mismatch %s sample=%u shift=%u rs=%u rt=%u rd=%u opcode=%08x",
                            op.name, sample, amount, alias[0], alias[1], alias[2], unsigned(encode(op, alias[0], alias[1], alias[2], amount)));
                        emit(context, detail); ok = false; break;
                    }
                }
        }
        check(op.name, ok);
    }

    bool exhaustive = true;
    for (const Op& op : ops) {
        if (op.bytes != 1 || (op.kind != Kind::SignedAdd && op.kind != Kind::SignedSub
            && op.kind != Kind::UnsignedAdd && op.kind != Kind::UnsignedSub)) continue;
        for (unsigned pair = 0; pair < 65536 && exhaustive; pair += 16) {
            Gpr a{}, b{};
            for (unsigned lane = 0; lane < 16; ++lane) { a.UC[lane] = u8((pair + lane) >> 8); b.UC[lane] = u8(pair + lane); }
            exhaustive &= run_case(c, op, a, b, 1, 2, 3, 0);
        }
    }
    check("8-bit saturation: all 262144 operand pairs", exhaustive);

    const Op& adds = ops[11]; // PADDSW: saturation must not raise scalar overflow.
    Gpr a{}, b{};
    for (unsigned n = 0; n < 4; ++n) { a.UL[n] = n & 1 ? 0x80000000u : 0x7fffffffu; b.UL[n] = n & 1 ? 0xffffffffu : 1; }
    restart(c, encode(adds, 1, 2, 3, 0)); c.exception_mode = ExceptionMode::Vector;
    c.GPR.r[1] = a; c.GPR.r[2] = b;
    check("Saturation keeps exception state clear in vector mode", c.run(4) == Stop::Break && !c.exception.valid
        && !c.exception_count && same(c.GPR.r[3], a));

    bool pixels = true;
    const Op& expand = ops[37]; const Op& pack = ops[38];
    for (unsigned value = 0; value < 65536 && pixels; value += 4) {
        restart(c, encode(expand, 0, 1, 3, 0));
        c.write(base + 4, 4, encode(pack, 0, 3, 4, 0)); c.write(base + 8, 4, brk);
        for (unsigned n = 0; n < 4; ++n) c.GPR.r[1].UL[n] = (value + n) | 0xa55a0000u;
        pixels &= c.run(4) == Stop::Break && c.instructions == 3;
        for (unsigned n = 0; n < 4; ++n) pixels &= c.GPR.r[4].UL[n] == value + n;
    }
    check("PEXT5/PPAC5 round-trip all 65536 packed pixels", pixels);
    return stats;
}
} // namespace vitasx2

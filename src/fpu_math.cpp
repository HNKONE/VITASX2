// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/fpu_math.hpp"
extern "C" {
#include "softfloat.h"
}

namespace vitasx2 {
namespace {
u32 input_bits(u32 bits) {
    const u32 exponent=bits&0x7f800000u;
    if (!exponent) return bits&0x80000000u;
    if (exponent==0x7f800000u) return (bits&0x80000000u)|0x7f7fffffu;
    return bits;
}
struct SoftwareEnvironment {
    uint_fast8_t round=softfloat_roundingMode,tiny=softfloat_detectTininess,flags=softfloat_exceptionFlags;
    explicit SoftwareEnvironment(uint_fast8_t mode) {
        softfloat_roundingMode=mode; softfloat_detectTininess=softfloat_tininess_afterRounding; softfloat_exceptionFlags=0;
    }
    ~SoftwareEnvironment() {
        softfloat_roundingMode=round; softfloat_detectTininess=tiny; softfloat_exceptionFlags=flags;
    }
};
struct ArithmeticResult { u32 bits,flags; };
ArithmeticResult arithmetic_result(unsigned operation,u32 left,u32 right) {
    const float32_t a{input_bits(left)},b{input_bits(right)};
    // The lab executes a single CPU on a single thread. Preserve library state
    // so sequential clients do not inherit our rounding/tininess/exception bits.
    u32 bits; uint_fast8_t raised;
    {
        SoftwareEnvironment environment(softfloat_round_minMag);
        bits=(operation==0 ? f32_add(a,b) : operation==1 ? f32_sub(a,b) : f32_mul(a,b)).v;
        raised=softfloat_exceptionFlags;
    }

    const bool overflow=(raised&softfloat_flag_overflow)!=0;
    const bool denormal=(bits&0x7f800000u)==0 && (bits&0x007fffffu)!=0;
    const bool underflow=denormal || (raised&softfloat_flag_underflow)!=0;
    if (underflow) bits &= 0x80000000u;
    if (overflow) bits=(bits&0x80000000u)|0x7f7fffffu;
    return {bits,(overflow ? 0x00008010u : 0) | (underflow ? 0x00004008u : 0)};
}
}

void fpu_arithmetic(Cpu& c,unsigned operation,bool accumulator) {
    const unsigned fs=(c.code>>11)&31,ft=(c.code>>16)&31,fd=(c.code>>6)&31;
    const auto result=arithmetic_result(operation,c.fpr[fs],c.fpr[ft]);
    c.fcr31=(c.fcr31&~0x0000c000u)|result.flags;
    if (accumulator) c.fpu_acc=result.bits;
    else c.fpr[fd]=result.bits;
}

void fpu_multiply_accumulate(Cpu& c,bool subtract,bool accumulator) {
    const unsigned fs=(c.code>>11)&31,ft=(c.code>>16)&31,fd=(c.code>>6)&31;
    const auto product=arithmetic_result(2,c.fpr[fs],c.fpr[ft]);
    // Explicit two-stage lab profile. Product clamping/flushing is quiet;
    // current/sticky O/U changes come from the final add/subtract stage only.
    const auto result=arithmetic_result(subtract ? 1 : 0,c.fpu_acc,product.bits);
    c.fcr31=(c.fcr31&~0x0000c000u)|result.flags;
    if (accumulator) c.fpu_acc=result.bits;
    else c.fpr[fd]=result.bits;
}

void fpu_div_sqrt(Cpu& c,unsigned operation) {
    const bool square_root=operation==1,reciprocal=operation==2;
    const unsigned fs=(c.code>>11)&31,ft=(c.code>>16)&31,fd=(c.code>>6)&31;
    const u32 a=input_bits(c.fpr[fs]),b=input_bits(c.fpr[ft]);
    c.fcr31 &= ~0x00030000u; // Current I/D; keep O/U and all sticky bits.
    u32 bits;
    if (reciprocal && !(b&0x7fffffffu)) {
        bits=(b&0x80000000u)|0x7f7fffffu; c.fcr31 |= 0x00010020u;
    } else if (square_root && !(b&0x7fffffffu)) bits=b; // Includes negative zero.
    else if (!square_root && !(b&0x7fffffffu)) {
        bits=((a^b)&0x80000000u)|0x7f7fffffu;
        c.fcr31 |= a&0x7fffffffu ? 0x00010020u : 0x00020040u;
    } else {
        SoftwareEnvironment environment(softfloat_round_near_even);
        if (square_root || reciprocal) {
            if (b&0x80000000u) c.fcr31 |= 0x00020040u;
            const auto root=f32_sqrt(float32_t{b&0x7fffffffu});
            bits=reciprocal ? f32_div(float32_t{a},root).v : root.v;
        } else bits=f32_div(float32_t{a},float32_t{b}).v;
        const u32 exponent=bits&0x7f800000u;
        if (!exponent) bits &= 0x80000000u;
        else if (exponent==0x7f800000u) bits=(bits&0x80000000u)|0x7f7fffffu;
    }
    c.fpr[fd]=bits;
}
} // namespace vitasx2

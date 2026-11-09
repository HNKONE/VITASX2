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
}

void fpu_arithmetic(Cpu& c,unsigned operation,bool accumulator) {
    const unsigned fs=(c.code>>11)&31,ft=(c.code>>16)&31,fd=(c.code>>6)&31;
    const float32_t a{input_bits(c.fpr[fs])},b{input_bits(c.fpr[ft])};
    // The lab executes a single CPU on a single thread. Preserve library state
    // so sequential clients do not inherit our rounding/tininess/exception bits.
    const auto old_round=softfloat_roundingMode,old_tiny=softfloat_detectTininess,old_flags=softfloat_exceptionFlags;
    softfloat_roundingMode=softfloat_round_minMag;
    softfloat_detectTininess=softfloat_tininess_afterRounding;
    softfloat_exceptionFlags=0;
    u32 bits=(operation==0 ? f32_add(a,b) : operation==1 ? f32_sub(a,b) : f32_mul(a,b)).v;
    const auto raised=softfloat_exceptionFlags;
    softfloat_roundingMode=old_round; softfloat_detectTininess=old_tiny; softfloat_exceptionFlags=old_flags;

    const bool overflow=(raised&softfloat_flag_overflow)!=0;
    const bool denormal=(bits&0x7f800000u)==0 && (bits&0x007fffffu)!=0;
    const bool underflow=denormal || (raised&softfloat_flag_underflow)!=0;
    if (underflow) bits &= 0x80000000u;
    if (overflow) bits=(bits&0x80000000u)|0x7f7fffffu;
    c.fcr31 &= ~0x0000c000u;
    if (overflow) c.fcr31 |= 0x00008010u; // Current O and sticky SO.
    if (underflow) c.fcr31 |= 0x00004008u; // Current U and sticky SU.
    if (accumulator) c.fpu_acc=bits;
    else c.fpr[fd]=bits;
}
} // namespace vitasx2

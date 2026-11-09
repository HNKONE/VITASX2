// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"

namespace vitasx2 {
// Lab's normalized-input, chop/zero arithmetic profile; one executing CPU/thread.
void fpu_arithmetic(Cpu& cpu, unsigned operation, bool accumulator);
void fpu_div_sqrt(Cpu& cpu, unsigned operation); // DIV=0, SQRT=1, RSQRT=2.
void fpu_multiply_accumulate(Cpu& cpu, bool subtract, bool accumulator);
}

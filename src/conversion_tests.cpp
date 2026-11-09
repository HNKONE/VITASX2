// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000;
u32 cvt(bool to_float,unsigned fs,unsigned fd,unsigned ft=0) {
    return (0x11u<<26)|((to_float ? 20u : 16u)<<21)|(ft<<16)|(fs<<11)|(fd<<6)|(to_float ? 0x20u : 0x24u);
}
u32 random(u32& seed) { seed ^= seed<<13; seed ^= seed>>17; seed ^= seed<<5; return seed; }
void restart(Cpu& c,u32 instruction) {
    c.pc=base; c.next_pc=base+4; c.stop=Stop::Running; c.delay_slot=false;
    c.instructions=c.exception_count=0; c.exception={}; c.cp0={}; c.exception_mode=ExceptionMode::Vector;
    c.cp0.epc=0x12345678; c.cp0.status=Cpu::status_bev; c.sa=0x456;
    std::memset(&c.GPR,0,sizeof(c.GPR));
    c.HI.UD[0]=0x0123456789abcdefULL; c.HI.UD[1]=0x9876543210fedcbaULL;
    c.LO.UD[0]=0x12345678abcdef01ULL; c.LO.UD[1]=0x76543210fedcba98ULL;
    for(unsigned n=0;n<32;++n) c.fpr[n]=0x87654321u+n*0x1357;
    c.write(base,4,instruction); c.write(base+4,4,13);
}
// Independent binary64 reference. frexp and scaling obtain the 24-bit
// significand without the core's highest-set-bit loop and integer shifts.
u32 float_reference(u32 input) {
    const double signed_input=double(input) - (input>>31 ? 4294967296.0 : 0.0);
    if(signed_input==0) return 0;
    int exponent=0;
    const double fraction=std::frexp(std::fabs(signed_input),&exponent);
    const u32 mantissa=u32(std::ldexp(fraction,24));
    return (signed_input<0 ? 0x80000000u : 0) | (u32(exponent+126)<<23) | (mantissa&0x7fffff);
}
u32 word_reference(u32 input) {
    const unsigned exponent=(input>>23)&255;
    const double magnitude=exponent ? std::ldexp(double(0x800000+(input&0x7fffff)),int(exponent)-150)
        : std::ldexp(double(input&0x7fffff),-149);
    const double value=input>>31 ? -magnitude : magnitude;
    if(value>=2147483647.0) return 0x7fffffff;
    if(value<=-2147483648.0) return 0x80000000;
    return u32(s64(std::trunc(value)));
}
bool run_case(Cpu& c,bool to_float,u32 input,u32 flags,unsigned fs,unsigned fd,u32 expected) {
    restart(c,cvt(to_float,fs,fd)); c.fcr31=flags; c.fpr[fs]=input;
    u32 before[32]; std::memcpy(before,c.fpr,sizeof(before)); const Gpr hi=c.HI,lo=c.LO;
    if(c.run(4)!=Stop::Break || c.fault_pc!=base+4 || c.instructions!=2 || c.fcr31!=flags
        || c.exception.valid || c.exception_count || c.cp0.epc!=0x12345678 || c.cp0.status!=Cpu::status_bev
        || c.sa!=0x456 || std::memcmp(&c.HI,&hi,16) || std::memcmp(&c.LO,&lo,16)) return false;
    for(unsigned n=0;n<32;++n) if(c.fpr[n]!=(n==fd ? expected : before[n]) || c.GPR.r[n].UD[0] || c.GPR.r[n].UD[1]) return false;
    return true;
}
bool aliases(Cpu& c,bool to_float,u32 input,u32 expected,u32 flags=0xa583c07b) {
    const unsigned pairs[][2]={{1,2},{1,1},{0,0},{0,31},{31,0},{31,31}};
    for(const auto& pair:pairs) if(!run_case(c,to_float,input,flags,pair[0],pair[1],expected)) return false;
    return true;
}
} // namespace

TestStats conversion_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total; if(ok) ++stats.passed;
        char line[180]; std::snprintf(line,sizeof(line),"%s %03u CVT %s",ok ? "PASS" : "FAIL",first_index+stats.total,name); emit(context,line);
    };
    c.reset(base);
    struct Pair { u32 input,expected; };
    const Pair integers[]={{0,0},{1,0x3f800000},{0xffffffff,0xbf800000},{0x80000000,0xcf000000},
        {0x7fffffff,0x4effffff},{0x01000001,0x4b800000},{0x01000003,0x4b800001},
        {0xfefffffd,0xcb800001},{0x02000003,0x4c000000},{0xffff8000,0xc7000000}};
    bool known=true;
    for(const Pair& pair:integers) known &= aliases(c,true,pair.input,pair.expected);
    check("CVT.S.W signed limits and chop versus nearest vectors",known);
    const Pair singles[]={{0,0},{0x80000000,0},{1,0},{0x807fffff,0},{0x3f7fffff,0},
        {0xbf7fffff,0},{0x3fe00000,1},{0xbfe00000,0xffffffff},{0x4effffff,0x7fffff80},
        {0x4f000000,0x7fffffff},{0xcf000000,0x80000000},{0xcf000001,0x80000000},
        {0x7f800000,0x7fffffff},{0xff800000,0x80000000},{0x7fc12345,0x7fffffff},{0xffc12345,0x80000000}};
    known=true;
    for(const Pair& pair:singles) known &= aliases(c,false,pair.input,pair.expected);
    check("CVT.W.S fractions, zero, saturation and exponent-255 vectors",known);

    bool exhaustive=true;
    for(int value=-32768;value<=32767 && exhaustive;++value) {
        const u32 input=u32(value),bits=float_reference(input);
        exhaustive=run_case(c,true,input,0xffffffff,0,0,bits)
            && run_case(c,false,bits,0,31,31,input);
    }
    check("Both conversions: all 65536 signed 16-bit integers",exhaustive);

    bool boundaries=true;
    for(unsigned power=0;power<32 && boundaries;++power) for(int delta=-257;delta<=257 && boundaries;++delta) {
        const u32 input=(u32(1)<<power)+u32(delta);
        boundaries=run_case(c,true,input,0xa583c078,1,2,float_reference(input))
            && run_case(c,true,u32(0)-input,0xa583c07b,31,0,float_reference(u32(0)-input));
    }
    check("CVT.S.W neighborhoods of every integer power of two",boundaries);

    bool exponents=true;
    const u32 fractions[]={0,1,0x1fffff,0x3fffff,0x400000,0x400001,0x7ffffe,0x7fffff};
    for(unsigned exponent=0;exponent<256 && exponents;++exponent) for(unsigned sign=0;sign<2 && exponents;++sign)
        for(u32 fraction:fractions) {
            const u32 input=(sign<<31)|(exponent<<23)|fraction;
            if(!aliases(c,false,input,word_reference(input))) { exponents=false; break; }
        }
    check("CVT.W.S all exponents/signs and mantissa boundaries",exponents);

    bool fuzz=true; u32 seed=0x700c0ffe;
    for(unsigned n=0;n<16384 && fuzz;++n) {
        const u32 input=random(seed),flags=random(seed);
        fuzz=run_case(c,true,input,flags,31,31,float_reference(input))
            && run_case(c,false,input,flags,0,0,word_reference(input));
    }
    check("Both conversions: 16384 deterministic random words",fuzz);

    bool flags=true;
    for(u32 mode=0;mode<4;++mode) for(u32 initial: {0u,0xffffffffu,0x0083c078u,0xa583c078u}) {
        const u32 state=(initial&~3u)|mode;
        flags &= aliases(c,true,0x01000003,0x4b800001,state)
            && aliases(c,false,0xbfe00000,0xffffffff,state);
    }
    check("Fixed chop; all FCR31 bits and stored RM values preserved",flags);

    restart(c,(4u<<26)|2u); c.fcr31=0xffffffff; c.fpr[1]=0x01000003;
    c.write(base+4,4,cvt(true,1,1)); c.write(base+8,4,0xffffffff); c.write(base+12,4,13);
    bool delay=c.run(1)==Stop::Budget && c.delay_slot;
    delay &= c.run(1)==Stop::Budget && c.pc==base+12 && c.fpr[1]==0x4b800001 && c.fcr31==0xffffffff;
    delay &= c.run(1)==Stop::Break && c.instructions==3;
    check("Conversion in a taken delay slot across single-step budgets",delay);

    bool malformed=true;
    for(bool to_float: {false,true}) {
        restart(c,cvt(to_float,1,2,3)); c.fcr31=0xa583c07b; const u32 before=c.fpr[2];
        malformed &= c.run(4)==Stop::Unsupported && c.fault_pc==base && c.fpr[2]==before
            && c.fcr31==0xa583c07b && !c.exception.valid;
    }
    check("Nonzero conversion ft fields stop before writes",malformed);

    prepare_benchmark(c); c.run(1500000); bool verifier=verify_benchmark(c);
    --c.instructions; verifier &= !verify_benchmark(c); ++c.instructions;
    c.fault_pc+=4; verifier &= !verify_benchmark(c); c.fault_pc-=4;
    c.GPR.r[1].UD[0]++; verifier &= !verify_benchmark(c); c.GPR.r[1].UD[0]--;
    c.GPR.r[2].UD[0]++; verifier &= !verify_benchmark(c); c.GPR.r[2].UD[0]--;
    c.exception.valid=true; verifier &= !verify_benchmark(c); c.exception.valid=false;
    c.exception_count=1; verifier &= !verify_benchmark(c); c.exception_count=0;
    c.stop=Stop::Budget; verifier &= !verify_benchmark(c);
    check("Benchmark verifier rejects wrong count, PC, result or stop",verifier);
    return stats;
}
} // namespace vitasx2

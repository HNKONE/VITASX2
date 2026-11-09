// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
extern "C" {
#include "softfloat.h"
}

namespace vitasx2 {
namespace {
constexpr u32 base=0x00100000;
struct Vector { u32 a,b,result,flags; };
const Vector divisions[]={
#include "fpu_vectors_div.inc"
};
const Vector roots[]={
#include "fpu_vectors_sqrt.inc"
};
constexpr u32 encode(bool root,unsigned fs=1,unsigned ft=2,unsigned fd=3) {
    return (0x11u<<26)|(16u<<21)|(ft<<16)|((root ? 0 : fs)<<11)|(fd<<6)|(root ? 4u : 3u);
}
void restart(Cpu& c,u32 code) {
    c.pc=base; c.next_pc=base+4; c.stop=Stop::Running; c.delay_slot=false;
    c.instructions=c.exception_count=0; c.exception={}; c.cp0={}; c.exception_mode=ExceptionMode::Vector;
    c.cp0.status=Cpu::status_bev; c.cp0.epc=0x12345678; c.sa=0x456;
    std::memset(&c.GPR,0,sizeof(c.GPR)); c.HI={}; c.LO={};
    for(unsigned n=0;n<32;++n) c.fpr[n]=0x41300000+n;
    c.fcr31=0xa583c07b; c.fpu_acc=0x87654321;
    c.write(base,4,code); c.write(base+4,4,13);
}
bool run_case(Cpu& c,bool root,const Vector& v,u32 flags=0,unsigned fs=1,unsigned ft=2,unsigned fd=3) {
    restart(c,encode(root,fs,ft,fd)); c.fcr31=flags;
    c.fpr[fs]=v.a; c.fpr[ft]=v.b;
    if(!root && fs==ft && v.a!=v.b) return false;
    u32 before[32]; std::memcpy(before,c.fpr,sizeof(before));
    if(c.run(4)!=Stop::Break || c.instructions!=2 || c.fault_pc!=base+4 || c.fcr31!=((flags&~0x30000u)|v.flags)
        || c.fpu_acc!=0x87654321 || c.exception.valid || c.exception_count || c.cp0.status!=Cpu::status_bev
        || c.cp0.epc!=0x12345678 || c.sa!=0x456 || c.HI.UD[0] || c.HI.UD[1] || c.LO.UD[0] || c.LO.UD[1]) return false;
    for(unsigned n=0;n<32;++n) if(c.fpr[n]!=(n==fd ? v.result : before[n]) || c.GPR.r[n].UD[0] || c.GPR.r[n].UD[1]) return false;
    return true;
}
bool one(Cpu& c,bool root,u32 a,u32 b,u32 result,u32 flags=0,u32 initial=0) {
    return run_case(c,root,{a,b,result,flags},initial);
}
}

TestStats fpu_unit_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total; if(ok) ++stats.passed;
        char line[180]; std::snprintf(line,sizeof(line),"%s %03u FP-UNIT %s",ok ? "PASS" : "FAIL",first_index+stats.total,name); emit(context,line);
    };
    c.reset(base);
    const unsigned aliases[][3]={{1,2,3},{1,2,1},{1,2,2},{0,2,0},{1,0,31},{31,2,0},{0,31,31}};
    for(bool root: {false,true}) {
        bool ok=true;const Vector* vectors=root ? roots : divisions;
        const unsigned count=root ? sizeof(roots)/sizeof(roots[0]) : sizeof(divisions)/sizeof(divisions[0]);
        for(unsigned n=0;n<count && ok;++n) for(const auto& alias:aliases) for(u32 flags: {0u,0xffffffffu,0xa583c07bu}) {
            if(!run_case(c,root,vectors[n],flags,alias[0],alias[1],alias[2])) {
                char line[180];std::snprintf(line,sizeof(line),"Mismatch %s vector=%u fs=%u ft=%u fd=%u flags=%08x",
                    root ? "SQRT" : "DIV",n,alias[0],alias[1],alias[2],unsigned(flags)); emit(context,line);ok=false;break;
            }
        }
        check(root ? "SQRT.S exact squared-midpoint corpus" : "DIV.S exact-rational corpus",ok);
    }
    check("DIV nearest rounds 1/3 above chop result",one(c,false,0x3f800000,0x40400000,0x3eaaaaab));
    check("SQRT nearest non-square vectors",one(c,true,0,0x3fc00000,0x3f9cc471)
        && one(c,true,0,0x40000000,0x3fb504f3));

    bool zero=true;
    for(unsigned sa=0;sa<2;++sa) for(unsigned sb=0;sb<2;++sb) {
        const u32 a=sa<<31,b=sb<<31,sign=(sa^sb)<<31;
        zero &= one(c,false,a,b,sign|0x7f7fffff,0x20040)
            && one(c,false,a|0x3f800000,b,sign|0x7f7fffff,0x10020);
    }
    check("Signed x/zero and zero/zero set D/SD or I/SI",zero);
    check("Negative SQRT returns sqrt(abs); negative zero stays quiet",one(c,true,0,0xc0800000,0x40000000,0x20040)
        && one(c,true,0,0x80000000,0x80000000));
    check("Normal DIV clears current I/D and preserves sticky/O/U",one(c,false,0x40000000,0x3f800000,0x40000000,0,0xffffffff));
    check("DIV overflow/tiny output clamps without changing O/U",one(c,false,0x7f7fffff,0x00800000,0x7f7fffff,0,0xc018)
        && one(c,false,0x80800000,0x7f7fffff,0x80000000,0,0xc018));
    check("Denormal zero normalization and zero-divisor flags",one(c,false,0x3f800000,1,0x7f7fffff,0x10020)
        && one(c,true,0,0x80000001,0x80000000));
    check("Exponent-255 normalized inputs remain finite",one(c,false,0x7fc12345,0x7f800000,0x3f800000)
        && one(c,true,0,0xffc12345,0x5f7fffff,0x20040));
    bool modes=true;
    for(u32 mode=0;mode<4;++mode) modes &= one(c,false,0x3f800000,0x40400000,0x3eaaaaab,0,0xa583c078|mode);
    check("Divide-unit nearest ignores stored rounding-mode bits",modes);

    const auto old_round=softfloat_roundingMode,old_tiny=softfloat_detectTininess,old_flags=softfloat_exceptionFlags;
    softfloat_roundingMode=softfloat_round_minMag;softfloat_detectTininess=softfloat_tininess_beforeRounding;softfloat_exceptionFlags=softfloat_flag_invalid;
    bool environment=one(c,false,0x3f800000,0x40400000,0x3eaaaaab) && one(c,true,0,0x40000000,0x3fb504f3)
        && softfloat_roundingMode==softfloat_round_minMag && softfloat_detectTininess==softfloat_tininess_beforeRounding
        && softfloat_exceptionFlags==softfloat_flag_invalid;
    softfloat_roundingMode=old_round;softfloat_detectTininess=old_tiny;softfloat_exceptionFlags=old_flags;
    check("Divide-unit restores SoftFloat environment",environment);

    restart(c,encode(true,0,1,2)|(3u<<11));const u32 before=c.fpr[2],flags=c.fcr31;
    check("SQRT nonzero fs encoding stops before writes",c.run(4)==Stop::Unsupported && c.fpr[2]==before
        && c.fcr31==flags && c.fpu_acc==0x87654321 && !c.exception.valid);

    restart(c,(4u<<26)|2u); c.fpr[1]=0x3f800000;c.fpr[2]=0x40400000;
    c.write(base+4,4,encode(false,1,2,1));c.write(base+8,4,0xffffffff);c.write(base+12,4,13);
    bool delay=c.run(1)==Stop::Budget && c.delay_slot;
    delay &= c.run(1)==Stop::Budget && c.fpr[1]==0x3eaaaaab && c.pc==base+12;
    delay &= c.run(1)==Stop::Break && c.instructions==3;
    check("DIV executes in delay slot across single-step budgets",delay);

    check("DIV repeated-source alias and FPR f0 destination",run_case(c,false,{0x3fc00000,0x3fc00000,0x3f800000,0},0,1,1,0));
    check("SQRT reads ft and preserves unrelated fs/f0 and ACC",run_case(c,true,{0xdeadbeef,0x40800000,0x40000000,0},0,0,31,31));
    return stats;
}
} // namespace vitasx2

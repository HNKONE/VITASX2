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
const Vector add_vectors[]={
#include "fpu_vectors_add.inc"
};
const Vector sub_vectors[]={
#include "fpu_vectors_sub.inc"
};
const Vector mul_vectors[]={
#include "fpu_vectors_mul.inc"
};
constexpr unsigned vector_count=sizeof(add_vectors)/sizeof(add_vectors[0]);
static_assert(vector_count==656 && sizeof(add_vectors)==sizeof(sub_vectors) && sizeof(add_vectors)==sizeof(mul_vectors),
    "Every arithmetic operation needs its complete rational corpus");
const Vector* vectors[]={add_vectors,sub_vectors,mul_vectors};
u32 instruction(unsigned operation,bool acc,unsigned fs,unsigned ft,unsigned fd) {
    return (0x11u<<26)|(16u<<21)|(ft<<16)|(fs<<11)|((acc ? 0 : fd)<<6)|(acc ? 0x18+operation : operation);
}
void restart(Cpu& c,u32 code) {
    c.pc=base; c.next_pc=base+4; c.stop=Stop::Running; c.delay_slot=false;
    c.instructions=c.exception_count=0; c.exception={}; c.cp0={}; c.exception_mode=ExceptionMode::Vector;
    c.cp0.status=Cpu::status_bev; c.cp0.epc=0x12345678; c.sa=0x123;
    std::memset(&c.GPR,0,sizeof(c.GPR));
    c.HI.UD[0]=0x12345678abcdef01ULL; c.HI.UD[1]=0x87654321fedcba98ULL;
    c.LO.UD[0]=0xabcdef0123456789ULL; c.LO.UD[1]=0xfedcba9876543210ULL;
    for(unsigned n=0;n<32;++n) c.fpr[n]=0x41300000+n;
    c.fpu_acc=0xdeadbeef; c.fcr31=0xa583c07b;
    c.write(base,4,code); c.write(base+4,4,13);
}
bool run_case(Cpu& c,unsigned operation,bool acc,const Vector& v,u32 flags,unsigned fs=1,unsigned ft=2,unsigned fd=3) {
    restart(c,instruction(operation,acc,fs,ft,fd));
    // Populate actual register sources so repeated-source alias tests are valid.
    c.fpr[fs]=v.a; c.fpr[ft]=v.b; c.fcr31=flags;
    if(fs==ft && v.a!=v.b) return false;
    u32 before[32]; std::memcpy(before,c.fpr,sizeof(before)); const Gpr hi=c.HI,lo=c.LO;
    const u32 expected_flags=(flags&~0xc000u)|v.flags;
    if(c.run(4)!=Stop::Break || c.fault_pc!=base+4 || c.instructions!=2 || c.fcr31!=expected_flags
        || c.fpu_acc!=(acc ? v.result : 0xdeadbeef) || c.exception.valid || c.exception_count
        || c.cp0.status!=Cpu::status_bev || c.cp0.epc!=0x12345678 || c.sa!=0x123
        || std::memcmp(&c.HI,&hi,16) || std::memcmp(&c.LO,&lo,16)) return false;
    for(unsigned n=0;n<32;++n) if(c.fpr[n]!=(!acc && n==fd ? v.result : before[n])
        || c.GPR.r[n].UD[0] || c.GPR.r[n].UD[1]) return false;
    return true;
}
bool one(Cpu& c,unsigned op,u32 a,u32 b,u32 result,u32 flags=0,bool acc=false,u32 initial=0) {
    return run_case(c,op,acc,{a,b,result,flags},initial);
}
} // namespace

TestStats fpu_arithmetic_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total; if(ok) ++stats.passed;
        char line[180]; std::snprintf(line,sizeof(line),"%s %03u FP-MATH %s",ok ? "PASS" : "FAIL",first_index+stats.total,name); emit(context,line);
    };
    c.reset(base);
    const char* names[]={"ADD.S","SUB.S","MUL.S","ADDA.S","SUBA.S","MULA.S"};
    const unsigned aliases[][3]={{1,2,3},{1,2,1},{1,2,2},{0,2,0},{1,0,31},{31,2,0},{0,31,31}};
    for(unsigned command=0;command<6;++command) {
        const unsigned op=command%3; const bool acc=command>=3; bool ok=true;
        for(unsigned n=0;n<vector_count && ok;++n) for(const auto& alias:aliases) for(u32 flags: {0u,0xffffffffu,0xa583c07bu})
            if(!run_case(c,op,acc,vectors[op][n],flags,alias[0],alias[1],alias[2])) {
                char line[180]; std::snprintf(line,sizeof(line),"Mismatch %s vector=%u fs=%u ft=%u fd=%u flags=%08x",
                    names[command],n,alias[0],alias[1],alias[2],unsigned(flags)); emit(context,line); ok=false; break;
            }
        check(names[command],ok);
    }

    bool overflow=one(c,0,0x7f7fffff,0x7f7fffff,0x7f7fffff,0x8010)
        && one(c,2,0xff7fffff,0x40000000,0xff7fffff,0x8010);
    overflow &= one(c,0,0x3f800000,0x3f800000,0x40000000,0,false,0x8010);
    check("Overflow clamps with O/SO; normal result clears O only",overflow);

    bool tiny=one(c,2,0x00800000,0x3f000000,0,0x4008)
        && one(c,2,0x80800000,0x00800000,0x80000000,0x4008)
        && one(c,1,0x00800001,0x00800000,0,0x4008)
        && one(c,0,0x3f800000,0x3f800000,0x40000000,0,false,0x4008);
    check("Exact/inexact tiny results flush; U/SU and sticky clear rules",tiny);

    bool zero=one(c,0,0x80000000,0x80000000,0x80000000)
        && one(c,1,0x80000000,0,0x80000000) && one(c,2,0x80000000,0x3f800000,0x80000000)
        && one(c,1,0x3f800000,0x3f800000,0);
    check("Signed zero and exact cancellation",zero);

    check("Denormal inputs normalize quietly; exponent-255 clamps",one(c,0,1,0x3f800000,0x3f800000)
        && one(c,2,0x807fffff,0x3f800000,0x80000000)
        && one(c,0,0x7fc12345,0,0x7f7fffff));

    bool chop=true;
    for(u32 mode=0;mode<4;++mode) chop &= one(c,0,0x3f800000,0x33800000,0x3f800000,0,false,0xa583c078|mode);
    check("Chop is independent of stored FCR31 rounding bits",chop);

    check("Large exponent gaps retain subtractive sticky information",one(c,1,0x3f800000,0x00800000,0x3f7fffff)
        && one(c,0,0xbf800000,0x00800000,0xbf7fffff));

    c.fpu_acc=0xffffffff; c.reset(base);
    check("Reset clears FPU ACC separately from HI/LO",c.fpu_acc==0 && c.HI.UD[0]==0 && c.LO.UD[0]==0);

    bool malformed=true;
    for(unsigned op=0;op<3;++op) {
        restart(c,instruction(op,true,1,2,0)|(1u<<6)); const u32 flags=c.fcr31;
        malformed &= c.run(4)==Stop::Unsupported && c.fpu_acc==0xdeadbeef && c.fpr[0]==0x41300000
            && c.fcr31==flags && !c.exception.valid;
    }
    check("Accumulator opcodes reject nonzero fd before writes",malformed);

    check("Repeated-source FPR aliases work for FPR and ACC destinations",run_case(c,0,false,{0x3f800000,0x3f800000,0x40000000,0},0,1,1,1)
        && run_case(c,2,true,{0x3fc00000,0x3fc00000,0x40100000,0},0,0,0,0));

    restart(c,(4u<<26)|2u); c.fpr[1]=0x3f800000; c.fpr[2]=0x3f800000;
    c.write(base+4,4,instruction(0,true,1,2,0)); c.write(base+8,4,0xffffffff); c.write(base+12,4,13);
    bool delay=c.run(1)==Stop::Budget && c.delay_slot;
    delay &= c.run(1)==Stop::Budget && c.pc==base+12 && c.fpu_acc==0x40000000;
    delay &= c.run(1)==Stop::Break && c.instructions==3;
    check("ACC arithmetic executes in delay slot across budgets",delay);

    const auto old_round=softfloat_roundingMode,old_tiny=softfloat_detectTininess,old_flags=softfloat_exceptionFlags;
    softfloat_roundingMode=softfloat_round_max; softfloat_detectTininess=softfloat_tininess_beforeRounding;
    softfloat_exceptionFlags=softfloat_flag_invalid;
    bool environment=one(c,0,0x3f800000,0x33800000,0x3f800000)
        && softfloat_roundingMode==softfloat_round_max && softfloat_detectTininess==softfloat_tininess_beforeRounding
        && softfloat_exceptionFlags==softfloat_flag_invalid;
    softfloat_roundingMode=old_round; softfloat_detectTininess=old_tiny; softfloat_exceptionFlags=old_flags;
    check("SoftFloat rounding/tininess/exception state restored",environment);

    bool unsupported=true;
    for(unsigned fn: {3u,4u,0x16u,0x1cu,0x1du,0x1eu,0x1fu}) {
        restart(c,(0x11u<<26)|(16u<<21)|(2u<<16)|(1u<<11)|(3u<<6)|fn); const u32 flags=c.fcr31;
        unsupported &= c.run(4)==Stop::Unsupported && c.fcr31==flags && c.fpu_acc==0xdeadbeef;
    }
    check("Divide/sqrt/fused operations remain unsupported",unsupported);

    check("FPR arithmetic preserves previous ACC bits",one(c,0,0x3f800000,0x3f800000,0x40000000));

    restart(c,(9u<<26)|(1u<<16)|7u); const u32 flags=c.fcr31;
    check("Integer instructions preserve FPU ACC and flags",c.run(4)==Stop::Break
        && c.fpu_acc==0xdeadbeef && c.fcr31==flags && c.GPR.r[1].UD[0]==7);
    return stats;
}
} // namespace vitasx2

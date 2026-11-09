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
struct Vector { u32 a,b,acc,result,flags; };
const Vector madd[]={
#include "fpu_vectors_madd.inc"
};
const Vector msub[]={
#include "fpu_vectors_msub.inc"
};
const Vector rsqrt[]={
#include "fpu_vectors_rsqrt.inc"
};
constexpr unsigned count=sizeof(madd)/sizeof(madd[0]);
static_assert(count==656 && sizeof(madd)==sizeof(msub) && sizeof(madd)==sizeof(rsqrt),"Complete composed-operation corpora required");
u32 encode(unsigned op,unsigned fs=1,unsigned ft=2,unsigned fd=3) {
    return (0x11u<<26)|(16u<<21)|(ft<<16)|(fs<<11)|((op==2 || op==3 ? 0 : fd)<<6)
        | (op==4 ? 0x16 : 0x1c+op);
}
void restart(Cpu& c,u32 code) {
    c.pc=base;c.next_pc=base+4;c.stop=Stop::Running;c.delay_slot=false;
    c.instructions=c.exception_count=0;c.exception={};c.cp0={};c.exception_mode=ExceptionMode::Vector;
    c.cp0.status=Cpu::status_bev;c.cp0.epc=0x12345678;c.sa=0x456;
    std::memset(&c.GPR,0,sizeof(c.GPR));c.HI={};c.LO={};
    for(unsigned n=0;n<32;++n)c.fpr[n]=0x41300000+n;
    c.fcr31=0xa583c07b;c.fpu_acc=0xdeadbeef;
    c.write(base,4,code);c.write(base+4,4,13);
}
bool run_case(Cpu& c,unsigned op,const Vector& v,u32 flags=0,unsigned fs=1,unsigned ft=2,unsigned fd=3) {
    restart(c,encode(op,fs,ft,fd));c.fpr[fs]=v.a;c.fpr[ft]=v.b;c.fpu_acc=v.acc;c.fcr31=flags;
    if(fs==ft && v.a!=v.b)return false;
    u32 before[32];std::memcpy(before,c.fpr,sizeof(before));const bool acc=op==2 || op==3;
    if(c.run(4)!=Stop::Break || c.instructions!=2 || c.fault_pc!=base+4
        || c.fcr31!=((flags&~(op==4 ? 0x30000u : 0xc000u))|v.flags)
        || c.fpu_acc!=(acc ? v.result : v.acc) || c.exception.valid || c.exception_count
        || c.cp0.status!=Cpu::status_bev || c.cp0.epc!=0x12345678 || c.sa!=0x456
        || c.HI.UD[0] || c.HI.UD[1] || c.LO.UD[0] || c.LO.UD[1])return false;
    for(unsigned n=0;n<32;++n)if(c.fpr[n]!=(!acc && n==fd ? v.result : before[n])
        || c.GPR.r[n].UD[0] || c.GPR.r[n].UD[1])return false;
    return true;
}
bool one(Cpu& c,unsigned op,u32 a,u32 b,u32 acc,u32 result,u32 flags=0,u32 initial=0) {
    return run_case(c,op,{a,b,acc,result,flags},initial);
}
}

TestStats fpu_accumulate_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total;if(ok)++stats.passed;
        char line[180];std::snprintf(line,sizeof(line),"%s %03u FP-COMPOSE %s",ok ? "PASS" : "FAIL",first_index+stats.total,name);emit(context,line);
    };
    c.reset(base);
    const char* names[]={"MADD.S","MSUB.S","MADDA.S","MSUBA.S","RSQRT.S"};
    const unsigned aliases[][3]={{1,2,3},{1,2,1},{1,2,2},{0,2,0},{1,0,31},{31,2,0},{0,31,31}};
    for(unsigned op=0;op<5;++op) {
        const Vector* vectors=op==4 ? rsqrt : (op&1) ? msub : madd;bool ok=true;
        for(unsigned n=0;n<count && ok;++n)for(const auto& alias:aliases)for(u32 flags: {0u,0xffffffffu,0xa583c07bu})
            if(!run_case(c,op,vectors[n],flags,alias[0],alias[1],alias[2])) {
                char line[180];std::snprintf(line,sizeof(line),"Mismatch %s vector=%u fs=%u ft=%u fd=%u flags=%08x",
                    names[op],n,alias[0],alias[1],alias[2],unsigned(flags));emit(context,line);ok=false;break;
            }
        check(names[op],ok);
    }
    check("MAC product rounding precedes cancellation; no fused FMA",one(c,0,0x3f800001,0x3f7fffff,0xbf800000,0)
        && one(c,1,0x3f800001,0x3f7fffff,0x3f800000,0));
    check("Overflowed product clamps quietly before ACC cancellation",one(c,0,0x7f7fffff,0x40000000,0xff7fffff,0));
    check("Underflowed product flushes quietly before ACC add",one(c,2,0x00800000,0x3f000000,0x3f800000,0x3f800000));
    check("Final MAC stage sets O/SO and clears current U",one(c,0,0x7f7fffff,0x3f800000,0x7f7fffff,0x7f7fffff,0x8010,0x4008));
    check("MAC normalizes ACC denormals and exponent-255 values",one(c,0,0,0,1,0)
        && one(c,0,0,0,0x7fc12345,0x7f7fffff));
    check("Repeated sources and writable FPR f0 work",run_case(c,0,{0x3fc00000,0x3fc00000,0x3f800000,0x40500000,0},0,0,0,0)
        && run_case(c,3,{0x3fc00000,0x3fc00000,0x3f800000,0xbfa00000,0},0,31,31,0));
    bool malformed=true;
    for(unsigned op: {2u,3u}) {
        restart(c,encode(op)|(1u<<6));const u32 flags=c.fcr31;
        malformed &= c.run(4)==Stop::Unsupported && c.fpu_acc==0xdeadbeef && c.fcr31==flags && !c.exception.valid;
    }
    check("ACC destinations reject reserved fd before writes",malformed);
    restart(c,(4u<<26)|2u);c.fpr[1]=0x3fc00000;c.fpr[2]=0x40000000;c.fpu_acc=0x3f800000;
    c.write(base+4,4,encode(2));c.write(base+8,4,0xffffffff);c.write(base+12,4,13);
    bool delay=c.run(1)==Stop::Budget && c.delay_slot;
    delay &= c.run(1)==Stop::Budget && c.fpu_acc==0x40800000 && c.pc==base+12;
    delay &= c.run(1)==Stop::Break && c.instructions==3;
    check("MAC stages complete atomically in a branch delay slot",delay);
    check("RSQRT normal and negative-root results",one(c,4,0x40000000,0x40800000,0,0x3f800000)
        && one(c,4,0x40000000,0xc0800000,0,0x3f800000,0x20040));
    bool zero=true;
    for(u32 numerator: {0u,0x80000000u,0x3f800000u,0xbf800000u})for(u32 denominator: {0u,0x80000000u})
        zero &= one(c,4,numerator,denominator,0,(denominator&0x80000000u)|0x7f7fffff,0x10020);
    check("RSQRT zero denominator uses its sign and sets D/SD",zero);
    check("RSQRT denormal signed-zero normalization",one(c,4,0x3f800000,0x80000001,0,0xff7fffff,0x10020));
    check("RSQRT preserves O/U and sticky I/D",one(c,4,0x40000000,0x40800000,0,0x3f800000,0,0xffffffff));
    const auto old_round=softfloat_roundingMode,old_tiny=softfloat_detectTininess,old_flags=softfloat_exceptionFlags;
    softfloat_roundingMode=softfloat_round_max;softfloat_detectTininess=softfloat_tininess_beforeRounding;softfloat_exceptionFlags=softfloat_flag_invalid;
    bool environment=one(c,0,0x3fc00000,0x3fc00000,0x3f800000,0x40500000)
        && one(c,4,0x40000000,0x40800000,0,0x3f800000)
        && softfloat_roundingMode==softfloat_round_max && softfloat_detectTininess==softfloat_tininess_beforeRounding
        && softfloat_exceptionFlags==softfloat_flag_invalid;
    softfloat_roundingMode=old_round;softfloat_detectTininess=old_tiny;softfloat_exceptionFlags=old_flags;
    check("All composed stages restore SoftFloat environment",environment);
    bool modes=true;
    for(u32 mode=0;mode<4;++mode)modes &= one(c,0,0x3f800001,0x3f7fffff,0xbf800000,0,0,0xa583c078|mode)
        && one(c,4,0x40000000,0x40800000,0,0x3f800000,0,0xa583c078|mode);
    check("Stored FCR31 rounding bits do not change staged policies",modes);
    restart(c,(4u<<26)|2u);c.fpr[1]=0x40000000;c.fpr[2]=0x40800000;
    c.write(base+4,4,encode(4));c.write(base+8,4,0xffffffff);c.write(base+12,4,13);
    check("RSQRT executes in taken branch delay slot",c.run(8)==Stop::Break && c.instructions==3
        && c.fpr[3]==0x3f800000 && c.fault_pc==base+12 && c.fpu_acc==0xdeadbeef);
    return stats;
}
} // namespace vitasx2

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace vitasx2 {
namespace {
constexpr u32 base = 0x00100000, condition = 0x00800000, brk = 13;
constexpr u32 cop(unsigned format, unsigned rt, unsigned fs, unsigned fd = 0, unsigned fn = 0) {
    return (0x11u<<26)|(format<<21)|(rt<<16)|(fs<<11)|(fd<<6)|fn;
}
constexpr u32 bc(unsigned kind, int offset) { return cop(8,kind,0) | u16(offset); }
constexpr u32 add(unsigned rt, int value) { return (9u<<26)|(rt<<21)|(rt<<16)|u16(value); }
u64 sign_extend(u32 value) { return value >> 31 ? 0xffffffff00000000ULL | value : value; }
u32 random(u32& seed) { seed ^= seed<<13; seed ^= seed>>17; seed ^= seed<<5; return seed; }
void restart(Cpu& c, std::initializer_list<u32> program) {
    c.pc=base; c.next_pc=base+4; c.stop=Stop::Running; c.delay_slot=false;
    c.instructions=c.exception_count=0; c.exception={}; c.cp0={}; c.exception_mode=ExceptionMode::Stop;
    c.sa=0x123; c.fcr31=0xa583c078;
    c.HI.UD[0]=0x1122334455667788ULL; c.HI.UD[1]=0x87654321fedcba98ULL;
    c.LO.UD[0]=0x13579bdf2468ace0ULL; c.LO.UD[1]=0x0123456789abcdefULL;
    for(unsigned n=0;n<32;++n) {
        c.GPR.r[n]={}; c.GPR.r[n].UD[1]=n ? 0x1122334455667700ULL+n : 0;
        c.fpr[n]=0x41300000+n;
    }
    u32 at=base; for(u32 word:program) { c.write(at,4,word); at+=4; }
}
bool same(const Gpr& a, const Gpr& b) { return std::memcmp(a.UC,b.UC,16)==0; }
// Independent numeric oracle: every binary32 significand and exponent is
// represented exactly in binary64. No host binary32 operations or rank keys.
double compare_value(u32 bits) {
    unsigned exponent=(bits>>23)&255, fraction=bits&0x7fffff;
    if (!exponent) return 0;
    if (exponent==255) { exponent=254; fraction=0x7fffff; }
    const double magnitude=std::ldexp(double(0x800000+fraction),int(exponent)-150);
    return bits>>31 ? -magnitude : magnitude;
}
static_assert(std::numeric_limits<double>::digits >= 53 && std::numeric_limits<double>::max_exponent >= 128,
    "Comparison oracle requires binary64 range/precision");
struct Op { const char* name; unsigned fn; };
const Op ops[]={{"ABS.S",5},{"MOV.S",6},{"NEG.S",7},{"MAX.S",0x28},{"MIN.S",0x29},
    {"C.F.S",0x30},{"C.EQ.S",0x32},{"C.LT.S",0x34},{"C.LE.S",0x36}};
bool run_case(Cpu& c,const Op& op,u32 a,u32 b,u32 flags,unsigned fs,unsigned ft,unsigned fd) {
    const bool compare=op.fn>=0x30, unary=op.fn<=7;
    if(unary) ft=0;
    if(compare) fd=0;
    restart(c,{cop(16,ft,fs,fd,op.fn),brk}); c.fpr[1]=a; c.fpr[2]=b; c.fcr31=flags;
    u32 before[32]; std::memcpy(before,c.fpr,sizeof(before));
    Gpr gpr[32]; std::memcpy(gpr,c.GPR.r,sizeof(gpr)); const Gpr hi=c.HI,lo=c.LO;
    const u32 left=before[fs],right=before[ft]; u32 answer=left,expected_flags=flags;
    switch(op.fn) {
    case 5: answer=left&0x7fffffff; break;
    case 6: break;
    case 7: answer=left^0x80000000; break;
    case 0x28: case 0x29: {
        auto rank=[](u32 v) { return v>>31 ? -s64(v&0x7fffffff)-1 : s64(v); };
        answer=(op.fn==0x28 ? rank(left)>rank(right) : rank(left)<rank(right)) ? left : right; break;
    }
    default: {
        const double av=compare_value(left),bv=compare_value(right);
        const bool yes=op.fn==0x30 ? false : op.fn==0x32 ? av==bv : op.fn==0x34 ? av<bv : av<=bv;
        expected_flags=(flags&~condition)|(yes ? condition : 0); break;
    }
    }
    if(!compare && op.fn!=6) expected_flags &= ~0xc000u;
    if(c.run(4)!=Stop::Break || c.instructions!=2 || c.fault_pc!=base+4 || c.fcr31!=expected_flags
        || c.exception.valid || c.exception_count || c.sa!=0x123 || !same(c.HI,hi) || !same(c.LO,lo)
        || std::memcmp(gpr,c.GPR.r,sizeof(gpr))!=0) return false;
    for(unsigned n=0;n<32;++n) if(c.fpr[n] != (!compare && n==fd ? answer : before[n])) return false;
    return true;
}
} // namespace

TestStats fpu_tests(Cpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total; if(ok) ++stats.passed;
        char line[180]; std::snprintf(line,sizeof(line),"%s %03u FPU %s",ok ? "PASS" : "FAIL",first_index+stats.total,name); emit(context,line);
    };
    c.reset(base);
    const u32 edges[]={0,0x80000000,1,0x80000001,0x007fffff,0x807fffff,0x00800000,0x80800000,
        0x3f800000,0xbf800000,0x3f800001,0x3f7fffff,0x7f7fffff,0xff7fffff,
        0x7f800000,0xff800000,0x7fc00001,0xffc00001,0x7fffffff,0xffffffff};
    constexpr unsigned edge_count=sizeof(edges)/sizeof(edges[0]);
    const unsigned aliases[][3]={{1,2,3},{1,2,1},{1,2,2},{1,1,1},{0,2,0},{1,0,31},{31,2,0},{2,1,31}};
    for(const Op& op:ops) {
        bool ok=true; u32 seed=0x600f00d;
        for(unsigned sample=0;sample<edge_count*edge_count+256 && ok;++sample) {
            const u32 a=sample<edge_count*edge_count ? edges[sample/edge_count] : random(seed);
            const u32 b=sample<edge_count*edge_count ? edges[sample%edge_count] : random(seed);
            const u32 flags=sample%3==0 ? 0xffffffffu : sample%3==1 ? 0 : random(seed);
            for(const auto& alias:aliases) if(!run_case(c,op,a,b,flags,alias[0],alias[1],alias[2])) {
                char detail[160]; std::snprintf(detail,sizeof(detail),"Mismatch %s sample=%u fs=%u ft=%u fd=%u",
                    op.name,sample,alias[0],alias[1],alias[2]); emit(context,detail); ok=false; break;
            }
        }
        check(op.name,ok);
    }

    bool reads=true,writes=true;
    for(unsigned reg=0;reg<32;++reg) for(unsigned rt: {0u,1u,31u}) for(u32 flags: {0u,0xffffffffu,condition,0x80000000u}) {
        restart(c,{cop(2,rt,reg),brk}); c.fcr31=flags;
        const Gpr before=c.GPR.r[rt]; const u32 value=reg==0 ? 0x2e00 : reg==31 ? flags : 0;
        reads &= c.run(4)==Stop::Break && c.fcr31==flags && c.GPR.r[rt].UD[1]==before.UD[1]
            && c.GPR.r[rt].UD[0]==(rt ? sign_extend(value) : 0) && !c.exception_count;
        restart(c,{cop(6,rt,reg),brk}); c.fcr31=flags; c.GPR.r[1].UD[0]=0x87654321a5a5c078ULL;
        c.GPR.r[31].UD[0]=0x1234567800800000ULL; const u32 input=c.GPR.r[rt].UL[0];
        writes &= c.run(4)==Stop::Break && c.fcr31==(reg==31 ? input : flags) && !c.exception_count;
    }
    check("CFC1 all control indices / r0 / sign extension",reads);
    check("CTC1 full FCR31 write / ignored other indices",writes);

    const char* branches[]={"BC1F","BC1T","BC1FL","BC1TL"};
    for(unsigned kind=0;kind<4;++kind) {
        bool ok=true;
        for(unsigned cc=0;cc<2;++cc) {
            restart(c,{bc(kind,2),add(2,1),add(4,2),brk}); c.fcr31=0x8000c078|(cc ? condition : 0);
            const u32 flags=c.fcr31; const bool taken=cc==bool(kind&1),annul=!taken && (kind&2);
            ok &= c.run(8)==Stop::Break && c.fault_pc==base+12 && c.instructions==(taken || annul ? 3u : 4u)
                && c.GPR.r[2].UD[0]==(annul ? 0u : 1u) && c.GPR.r[4].UD[0]==(taken ? 0u : 2u)
                && c.fcr31==flags && !c.exception_count;
        }
        check(branches[kind],ok);
    }
    c.fcr31=0xffffffffu; c.fpr[0]=0x12345678; c.fpr[31]=0x87654321; c.reset(base);
    bool reset=c.fcr31==0;
    for(u32 value:c.fpr) reset &= value==0;
    check("Reset clears FCR31 and all FPRs",reset);

    restart(c,{bc(1,2),cop(16,0,1,2,7),0xffffffffu,brk}); c.fcr31=condition; c.fpr[1]=0x80000000;
    bool budget=c.run(1)==Stop::Budget && c.delay_slot && c.pc==base+4 && c.next_pc==base+12;
    budget &= c.run(1)==Stop::Budget && !c.delay_slot && c.pc==base+12 && c.fpr[2]==0;
    budget &= c.run(1)==Stop::Break && c.instructions==3;
    check("One-instruction budgets preserve COP1 branch delay",budget);

    bool exceptions=true;
    for(unsigned kind=0;kind<4;++kind) for(unsigned cc=0;cc<2;++cc) {
        restart(c,{bc(kind,2),0x0000000c,brk,brk}); c.fcr31=cc ? condition : 0;
        const bool annul=(kind&2) && cc!=bool(kind&1);
        const Stop stop=c.run(8);
        exceptions &= annul ? stop==Stop::Break && !c.exception.valid : stop==Stop::Exception
            && c.exception.cause==0x80000020u && c.exception.epc==base && c.exception_count==1;
    }
    check("COP1 delay-slot SYSCALL records EPC/BD; likely annul skips it",exceptions);

    bool annulled=true;
    for(u32 bad: {0xffffffffu,0x8c080001u}) {
        restart(c,{bc(3,2),bad,brk,brk}); c.fcr31=0;
        annulled &= c.run(8)==Stop::Break && c.instructions==2 && c.fault_pc==base+8 && !c.exception_count;
    }
    check("Annulled likely slot does not decode or access memory",annulled);

    bool nested=true;
    for(unsigned kind=0;kind<4;++kind) {
        restart(c,{(4u<<26)|2u,bc(kind,1),brk,brk}); const u32 flags=c.fcr31;
        nested &= c.run(8)==Stop::Unsupported && c.fault_pc==base+4 && c.instructions==1 && c.fcr31==flags;
        restart(c,{bc(kind,2),(4u<<26)|1u,brk,brk}); c.fcr31=kind&1 ? condition : 0;
        nested &= c.run(8)==Stop::Unsupported && c.fault_pc==base+4 && c.instructions==1;
    }
    check("Branches in integer/COP1 delay slots are rejected",nested);

    restart(c,{add(2,-1),cop(4,2,1),cop(16,0,1,0,0x32),bc(0,-4),add(4,1),brk});
    c.GPR.r[2].UD[0]=0x00800003; c.fpr[0]=0x00800000;
    check("Backward COP1 branch sign-extends displacement",c.run(20)==Stop::Break && c.instructions==16
        && c.GPR.r[2].UD[0]==0x00800000 && c.GPR.r[4].UD[0]==3 && (c.fcr31&condition));

    bool malformed=true;
    const u32 invalid[]={cop(0,1,2)|1,cop(2,1,31)|64,cop(4,1,2)|32,cop(6,1,31)|1,
        cop(8,4,0),cop(16,2,1,3,5),cop(16,2,1,3,6),cop(16,2,1,3,7),cop(16,2,1,1,0x32)};
    for(u32 code:invalid) {
        restart(c,{code,brk}); u32 fpr[32]; std::memcpy(fpr,c.fpr,sizeof(fpr)); const u32 flags=c.fcr31;
        malformed &= c.run(4)==Stop::Unsupported && c.fault_pc==base && c.fcr31==flags
            && std::memcmp(fpr,c.fpr,sizeof(fpr))==0 && !c.exception.valid;
    }
    check("Malformed transfers/unary/compare/branch stop before writes",malformed);

    bool unsupported=true;
    for(u32 code: {cop(16,2,1,3,4),cop(16,2,1,3,0x16),cop(16,2,1,3,0x1c),cop(16,2,1,3,0x1d),
        cop(16,0,1,3,0x21),cop(20,0,1,3,0x24),cop(17,2,1,3,5)}) {
        restart(c,{code,brk}); const u32 flags=c.fcr31;
        unsupported &= c.run(4)==Stop::Unsupported && c.fault_pc==base && c.fcr31==flags && c.fpr[3]==0x41300003;
    }
    check("Other FPU arithmetic/conversions/formats remain unsupported",unsupported);

    restart(c,{cop(4,1,0),cop(0,2,0),brk}); c.GPR.r[1].UD[0]=0xffc00001;
    const u32 flags=c.fcr31;
    check("MTC1/MFC1 preserve payloads and FCR31",c.run(4)==Stop::Break && c.fcr31==flags
        && c.fpr[0]==0xffc00001 && c.GPR.r[2].UD[0]==0xffffffffffc00001ULL);

    bool known=true;
    struct Pair { u32 a,b; bool equal,less; };
    const Pair pairs[]={{1,0x80000001,true,false},{0x7fc12345,0x7f7fffff,true,false},
        {0xff812345,0xff7fffff,true,false},{0x80800000,0x80000001,false,true},
        {0x3f800000,0x3f800001,false,true},{0x80000000,0x00800000,false,true}};
    for(const Pair& p:pairs) for(unsigned fn: {0x32u,0x34u,0x36u}) {
        restart(c,{cop(16,2,1,0,fn),brk}); c.fpr[1]=p.a; c.fpr[2]=p.b;
        const bool result=fn==0x32 ? p.equal : fn==0x34 ? p.less : p.equal || p.less;
        known &= c.run(4)==Stop::Break && bool(c.fcr31&condition)==result;
    }
    check("EE comparison known zeros/denormals/exponent-255 vectors",known);

    restart(c,{bc(1,2),cop(16,0,0,0,0x30),0xffffffffu,brk}); c.fcr31=condition;
    check("Condition changed in delay slot does not retarget branch",c.run(4)==Stop::Break
        && c.fault_pc==base+12 && c.instructions==3 && !(c.fcr31&condition));
    return stats;
}
} // namespace vitasx2

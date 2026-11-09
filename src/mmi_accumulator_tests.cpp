// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base = 0x00100000;
enum Kind { Madd, Maddu, Madd1, Maddu1, Mfhi1, Mflo1, Mthi1, Mtlo1, Mult1, Multu1,
    Div1, Divu1, Left, Right, Arithmetic, Mult, Div, Multu, Divu, Madduw,
    Multh, Maddh, Subh, Divbw, Reverse, Mfhl, Mthl };
struct Op { const char* name; unsigned group, sub; Kind kind; };
const Op ops[] = {
    {"MADD",0,0,Madd},{"MADDU",1,0,Maddu},{"MADD1",0x20,0,Madd1},{"MADDU1",0x21,0,Maddu1},
    {"MFHI1",0x10,0,Mfhi1},{"MFLO1",0x12,0,Mflo1},{"MTHI1",0x11,0,Mthi1},{"MTLO1",0x13,0,Mtlo1},
    {"MULT1",0x18,0,Mult1},{"MULTU1",0x19,0,Multu1},{"DIV1",0x1a,0,Div1},{"DIVU1",0x1b,0,Divu1},
    {"PSLLVW",9,2,Left},{"PSRLVW",9,3,Right},{"PSRAVW",0x29,3,Arithmetic},
    {"PMULTW",9,12,Mult},{"PDIVW",9,13,Div},{"PMULTUW",0x29,12,Multu},{"PDIVUW",0x29,13,Divu},
    {"PMADDUW",0x29,0,Madduw},{"PMULTH",9,28,Multh},{"PMADDH",9,16,Maddh},{"PMSUBH",9,20,Subh},
    {"PDIVBW",9,29,Divbw},{"PREVH",9,27,Reverse},{"PMFHL",0x30,0,Mfhl},{"PMTHL",0x31,0,Mthl}
};
static_assert(sizeof(ops) / sizeof(ops[0]) == 27, "Each new operation needs an oracle");
// Byte access and explicit arithmetic avoid sharing the imported union lane logic.
u32 word(const Gpr& g, unsigned n) {
    u32 v = 0; for (unsigned i = 0; i < 4; ++i) v |= u32(g.UC[4*n+i]) << (8*i); return v;
}
u32 half(const Gpr& g, unsigned n) { return g.UC[2*n] | (u32(g.UC[2*n+1]) << 8); }
void put_word(Gpr& g, unsigned n, u32 v) { for (unsigned i=0; i<4; ++i) g.UC[4*n+i] = u8(v >> (8*i)); }
void put_half(Gpr& g, unsigned n, u32 v) { g.UC[2*n] = u8(v); g.UC[2*n+1] = u8(v >> 8); }
s64 signed32(u32 v) { return s64(v) - ((v & 0x80000000u) ? 0x100000000LL : 0); }
s64 signed16(u32 v) { return s64(v) - ((v & 0x8000u) ? 0x10000 : 0); }
void extend(Gpr& g, unsigned bank, u32 v) { put_word(g, bank*2, v); put_word(g, bank*2+1, v >> 31 ? 0xffffffffu : 0); }
bool same(const Gpr& a, const Gpr& b) { return std::memcmp(a.UC,b.UC,16) == 0; }
u32 random(u32& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
bool shift(Kind k) { return k == Left || k == Right || k == Arithmetic; }
bool divide(Kind k) { return k == Div1 || k == Divu1 || k == Div || k == Divu || k == Divbw; }
u32 encoding(const Op& op, unsigned rs, unsigned rt, unsigned rd, unsigned selector) {
    if (op.kind == Mfhi1 || op.kind == Mflo1 || op.kind == Mfhl) rs = rt = 0;
    if (op.kind == Mthi1 || op.kind == Mtlo1 || op.kind == Mthl) rt = rd = 0;
    if (op.kind == Reverse) rs = 0;
    if (divide(op.kind)) rd = 0;
    return (0x1cu << 26) | (rs << 21) | (rt << 16) | (rd << 11)
        | ((op.kind == Mfhl || op.kind == Mthl ? selector : op.sub) << 6) | op.group;
}
void restart(Cpu& c, u32 code) {
    c.pc = base; c.next_pc = base+4; c.stop = Stop::Running; c.delay_slot = false;
    c.instructions = c.exception_count = 0; c.exception = {}; c.exception_mode = ExceptionMode::Vector;
    c.cp0 = {}; c.cp0.status = Cpu::status_bev; c.cp0.epc = 0x44556677; c.sa = 0x123;
    std::memset(&c.GPR,0,sizeof(c.GPR));
    c.write(base,4,code); c.write(base+4,4,13);
}
// Multiply magnitudes then apply the sign in unsigned arithmetic. Add with a
// separate low-word carry, rather than the extracted s64 product/accumulator path.
u64 product(u32 a, u32 b, bool sign) {
    const bool na = sign && (a >> 31), nb = sign && (b >> 31);
    const u64 v = u64(na ? u32(0-a) : a) * (nb ? u32(0-b) : b);
    return na != nb ? u64(0)-v : v;
}
u64 accumulate(u64 p, const Gpr& hi, const Gpr& lo, unsigned bank) {
    const u64 low = u64(u32(p)) + word(lo,bank*2);
    const u32 high = u32(p >> 32) + word(hi,bank*2) + u32(low >> 32);
    return (u64(high) << 32) | u32(low);
}
void quotient(u32 ua, u32 ub, bool sign, u32& q, u32& r) {
    if (!ub) { q = sign && (ua >> 31) ? 1 : 0xffffffffu; r = ua; return; }
    if (sign) { const s64 a=signed32(ua), b=signed32(ub); q=u32(a/b); r=u32(a%b); }
    else { q=ua/ub; r=ua%ub; }
}
void oracle(const Op& op, const Gpr& a, const Gpr& b, Gpr& dst, Gpr& hi, Gpr& lo, unsigned mode) {
    const Kind k = op.kind;
    if (k == Mfhi1 || k == Mflo1) { const Gpr& src = k == Mfhi1 ? hi : lo;
        for (unsigned i=0;i<8;++i) dst.UC[i]=src.UC[8+i];
        return; }
    if (k == Mthi1 || k == Mtlo1) { Gpr& target = k == Mthi1 ? hi : lo;
        for (unsigned i=0;i<8;++i) target.UC[8+i]=a.UC[i];
        return; }
    if (k == Mthl) {
        for (unsigned n=0;n<2;++n) { put_word(lo,n*2,word(a,n*2)); put_word(hi,n*2,word(a,n*2+1)); } return;
    }
    if (k == Mfhl) {
        if (mode < 2) {
            for (unsigned n=0;n<2;++n) { put_word(dst,n*2,word(lo,n*2+mode)); put_word(dst,n*2+1,word(hi,n*2+mode)); }
        } else if (mode == 2) {
            for (unsigned n=0;n<2;++n) {
                const u32 h=word(hi,n*2), l=word(lo,n*2);
                const bool fits = (!h && l<=0x7fffffffu) || (h==0xffffffffu && l>=0x80000000u);
                extend(dst,n,fits ? l : (h >> 31 ? 0x80000000u : 0x7fffffffu));
            }
        } else {
            for (unsigned n=0;n<8;++n) {
                const Gpr& src = (n/2)%2 ? hi : lo;
                const u32 v=word(src,(n/4)*2+n%2);
                const s64 s=signed32(v);
                put_half(dst,n,mode==3 ? v : u32(s>32767 ? 32767 : s < -32768 ? -32768 : s));
            }
        }
        return;
    }
    if (k == Reverse) { for (unsigned n=0;n<8;++n) put_half(dst,n,half(b,(n/4)*4+3-n%4)); return; }
    if (shift(k)) {
        for (unsigned n=0;n<2;++n) {
            const unsigned count=word(a,n*2)&31; const u32 v=word(b,n*2);
            u32 result = k==Left ? u32(u64(v)<<count) : v>>count;
            if (k==Arithmetic) {
                const s64 s=signed32(v), divisor=s64(1)<<count;
                result=u32(s>=0 ? s/divisor : (s+1)/divisor-1);
            }
            extend(dst,n,result);
        }
        return;
    }
    if (k==Multh || k==Maddh || k==Subh) {
        for (unsigned n=0;n<8;++n) {
            Gpr& target=(n/2)%2 ? hi : lo; const unsigned slot=(n/4)*2+n%2;
            const s64 p=signed16(half(a,n))*signed16(half(b,n)), old=word(target,slot);
            put_word(target,slot,u32(k==Multh ? p : k==Maddh ? old+p : old-p));
        }
        for (unsigned n=0;n<2;++n) { put_word(dst,n*2,word(lo,n*2)); put_word(dst,n*2+1,word(hi,n*2)); }
        return;
    }
    if (k==Divbw) {
        const u32 divisor=u32(signed16(half(b,0)));
        for (unsigned n=0;n<4;++n) { u32 q,r; quotient(word(a,n),divisor,true,q,r); put_word(lo,n,q); put_word(hi,n,r); }
        return;
    }
    const bool scalar = k <= Divu1;
    const bool sign = k==Madd || k==Madd1 || k==Mult1 || k==Mult || k==Div1 || k==Div;
    const bool add = k==Madd || k==Maddu || k==Madd1 || k==Maddu1 || k==Madduw;
    const unsigned start = scalar && k!=Madd && k!=Maddu ? 1 : 0, end=scalar ? start+1 : 2;
    for (unsigned bank=start;bank<end;++bank) {
        const unsigned lane=scalar ? 0 : bank*2;
        if (divide(k)) { u32 q,r; quotient(word(a,lane),word(b,lane),sign,q,r); extend(lo,bank,q); extend(hi,bank,r); }
        else {
            u64 value=product(word(a,lane),word(b,lane),sign);
            if (add) value=accumulate(value,hi,lo,bank);
            extend(lo,bank,u32(value)); extend(hi,bank,u32(value>>32));
            if (scalar) extend(dst,0,u32(value));
            else { put_word(dst,bank*2,u32(value)); put_word(dst,bank*2+1,u32(value>>32)); }
        }
    }
}
bool run_case(Cpu& c, const Op& op, const Gpr& a, const Gpr& b, const Gpr& hi, const Gpr& lo,
    unsigned rs=1, unsigned rt=2, unsigned rd=3, unsigned selector=0) {
    const u32 code=encoding(op,rs,rt,rd,selector);
    restart(c,code); c.HI=hi; c.LO=lo; c.GPR.r[1]=a; c.GPR.r[2]=b;
    for (unsigned n=0;n<16;++n) c.GPR.r[3].UC[n]=u8(0x91+n*7);
    Gpr before[32]; std::memcpy(before,c.GPR.r,sizeof(before));
    rd=(code>>11)&31; rs=(code>>21)&31; rt=(code>>16)&31;
    Gpr dst=before[rd], eh=hi, el=lo;
    oracle(op,before[rs],before[rt],dst,eh,el,selector);
    if (c.run(4)!=Stop::Break || c.instructions!=2 || c.fault_pc!=base+4 || c.pc!=base+8
        || c.exception.valid || c.exception_count || c.cp0.status!=Cpu::status_bev
        || c.cp0.epc!=0x44556677 || c.sa!=0x123 || !same(c.HI,eh) || !same(c.LO,el)) return false;
    for (unsigned n=0;n<32;++n) if (!same(c.GPR.r[n],n==rd && rd ? dst : before[n])) return false;
    return true;
}
} // namespace

TestStats mmi_accumulator_tests(Cpu& c, Emit emit, void* context, unsigned first_index) {
    TestStats stats;
    auto check=[&](const char* name,bool ok) {
        ++stats.total; if(ok) ++stats.passed;
        char line[180]; std::snprintf(line,sizeof(line),"%s %03u ACC %s",ok ? "PASS" : "FAIL",first_index+stats.total,name); emit(context,line);
    };
    c.reset(base);
    const unsigned aliases[][3]={{1,2,3},{1,2,1},{1,2,2},{1,2,0},{1,1,1},{0,2,3},{1,0,3},{0,0,3}};
    const u32 edges[]={0,1,0xffffffffu,0x80000000u,0x7fffffffu,0x8000u,0xffff8000u,0x7fffu};
    for (const Op& op:ops) {
        bool ok=true; u32 seed=0x350acc01;
        for (unsigned sample=0;sample<128 && ok;++sample) {
            Gpr a{},b{},hi{},lo{};
            for (unsigned n=0;n<4;++n) {
                put_word(a,n,sample<64 ? edges[(sample/8+n)%8] : random(seed));
                put_word(b,n,sample<64 ? edges[(sample+n*3)%8] : random(seed));
                put_word(hi,n,sample<8 ? edges[(sample+n)%8] : random(seed));
                put_word(lo,n,sample<8 ? edges[(sample+3+n)%8] : random(seed));
            }
            if (shift(op.kind)) { put_word(a,0,sample); put_word(a,2,127-sample); }
            for (unsigned mode=0;mode<(op.kind==Mfhl ? 5u : 1u) && ok;++mode)
                for (const auto& alias:aliases) if (!run_case(c,op,a,b,hi,lo,alias[0],alias[1],alias[2],mode)) {
                    char detail[180]; std::snprintf(detail,sizeof(detail),"Mismatch %s sample=%u mode=%u rs=%u rt=%u rd=%u",
                        op.name,sample,mode,alias[0],alias[1],alias[2]); emit(context,detail); ok=false; break;
                }
        }
        check(op.name,ok);
    }
    bool exhaustive=true;
    Gpr a{},b{},hi{},lo{};
    for(unsigned n=0;n<4;++n) put_word(a,n,edges[n+1]);
    for(unsigned divisor=0;divisor<65536 && exhaustive;++divisor) {
        put_half(b,0,divisor); exhaustive=run_case(c,ops[23],a,b,hi,lo);
    }
    check("PDIVBW all 65536 signed halfword divisors",exhaustive);

    // Explicit signed-accumulator overflow in both directions, both banks.
    bool wrap=true;
    for (unsigned bank=0;bank<2;++bank) for (unsigned negative=0;negative<2;++negative) {
        a={}; b={}; hi={}; lo={};
        put_word(a,0,1); put_word(b,0,negative ? 0xffffffffu : 1);
        put_word(hi,bank*2,negative ? 0x80000000u : 0x7fffffffu);
        put_word(lo,bank*2,negative ? 0 : 0xffffffffu);
        wrap &= run_case(c,ops[bank ? 2 : 0],a,b,hi,lo);
    }
    check("MADD/MADD1 signed limits wrap without host overflow",wrap);

    bool rejected=true;
    for (unsigned group: {0x30u,0x31u}) for (unsigned mode=group==0x30 ? 5u : 1u;mode<32;++mode) {
        restart(c,(0x1cu<<26)|(1u<<21)|(3u<<11)|(mode<<6)|group);
        c.HI=hi; c.LO=lo; c.GPR.r[1]=a; c.GPR.r[3]=b;
        rejected &= c.run(2)==Stop::Unsupported && c.fault_pc==base && !c.exception_count
            && same(c.HI,hi) && same(c.LO,lo) && same(c.GPR.r[3],b);
    }
    check("Reserved PMFHL/PMTHL selectors stop before writes",rejected);

    bool clamp=true;
    const u64 wide[]={0,1,0x7ffffffeULL,0x7fffffffULL,0x80000000ULL,0xffffffff7fffffffULL,
        0xffffffff80000000ULL,0xffffffff80000001ULL,0xffffffffffffffffULL,0x8000000000000000ULL};
    for (u64 value:wide) {
        hi={}; lo={};
        for (unsigned n=0;n<2;++n) { put_word(hi,n*2,u32(value>>32)); put_word(lo,n*2,u32(value)); }
        clamp &= run_case(c,ops[25],a,b,hi,lo,0,0,3,2);
    }
    const u32 narrow[]={0xffff7fffu,0xffff8000u,0xffff8001u,0,0x7ffeu,0x7fffu,0x8000u,0xffffffffu};
    for (unsigned n=0;n<4;++n) { put_word(hi,n,narrow[n]); put_word(lo,n,narrow[n+4]); }
    clamp &= run_case(c,ops[25],a,b,hi,lo,0,0,3,4);
    check("PMFHL SLW/SH exact saturation boundaries",clamp);

    bool incomplete=true;
    const u32 unsupported[]={ (0x1cu<<26)|9u, (0x1cu<<26)|(4u<<6)|9u,
        (0x1cu<<26)|(17u<<6)|9u, (0x1cu<<26)|(21u<<6)|9u, (0x1cu<<26)|(27u<<6)|0x28u };
    for (u32 op:unsupported) {
        restart(c,op|(1u<<21)|(2u<<16)|(3u<<11)); c.HI=hi; c.LO=lo; c.GPR.r[1]=a; c.GPR.r[2]=b;
        incomplete &= c.run(2)==Stop::Unsupported && c.fault_pc==base && !c.exception_count
            && same(c.HI,hi) && same(c.LO,lo) && same(c.GPR.r[1],a) && same(c.GPR.r[2],b)
            && c.GPR.r[3].UD[0]==0 && c.GPR.r[3].UD[1]==0;
    }
    check("PMADDW/PMSUBW/PHMADH/PHMSBH/QFSRV remain unsupported",incomplete);

    restart(c,(4u<<26)|2u); // BEQ zero,zero,+2; DIV1 executes in delay slot.
    c.write(base+4,4,encoding(ops[10],1,2,0,0)); c.write(base+8,4,0xffffffffu); c.write(base+12,4,13);
    c.GPR.r[1].UD[0]=u64(-7LL); c.GPR.r[2].UD[0]=3; c.HI={}; c.LO={};
    check("DIV1 executes in taken branch delay slot",c.run(8)==Stop::Break && c.instructions==3
        && c.fault_pc==base+12 && c.LO.UD[1]==u64(-2LL) && c.HI.UD[1]==u64(-1LL)
        && c.LO.UD[0]==0 && c.HI.UD[0]==0 && !c.exception_count);
    return stats;
}
} // namespace vitasx2

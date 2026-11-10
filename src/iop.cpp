// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop.hpp"
#include <cstring>
#include <new>

namespace vitasx2 {
namespace {
s64 signed32(u32 v){return s64(v)-((v&0x80000000u) ? 0x100000000LL : 0);}
u32 arithmetic_right(u32 v,unsigned n) {
    n &= 31;
    return n ? (v>>n)|((v&0x80000000u) ? ~u32(0)<<(32-n) : 0) : v;
}
}
IopCpu::IopCpu():ram_(new(std::nothrow) u8[ram_size]){reset();}
void IopCpu::reset(u32 entry) {
    std::memset(r,0,sizeof(r));hi=lo=code=fault_pc=fault_address=0;instructions=0;
    pc=entry;next_pc=entry+4;delay_slot=fault_delay=instruction_in_delay_=false;stop=Stop::Running;
    if(ram_)std::memset(ram_.get(),0,ram_size);
}
bool IopCpu::physical(u32 address,std::size_t count,u32& offset) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    if(address>=window_size)return false;
    offset=address&(ram_size-1);
    return count<=ram_size-offset; // Host spans may not wrap a backing-bank edge.
}
bool IopCpu::mapped(u32 address,std::size_t count) const {u32 offset;return ram_ && physical(address,count,offset);}
bool IopCpu::read(u32 address,unsigned bytes,u32& value) const {
    u32 offset;if((bytes!=1 && bytes!=2 && bytes!=4) || !ram_ || !physical(address,bytes,offset))return false;
    value=0;for(unsigned i=0;i<bytes;++i)value |= u32(ram_[offset+i])<<(8*i);return true;
}
bool IopCpu::write(u32 address,unsigned bytes,u32 value) {
    u32 offset;if((bytes!=1 && bytes!=2 && bytes!=4) || !ram_ || !physical(address,bytes,offset))return false;
    for(unsigned i=0;i<bytes;++i)ram_[offset+i]=u8(value>>(8*i));
    return true;
}
void IopCpu::fail(Stop reason,u32 at,u32 address) {
    stop=reason;fault_pc=at;fault_address=address;fault_delay=instruction_in_delay_;
}
bool IopCpu::step() {
    if(stop!=Stop::Running)return false;
    r[0]=0;const u32 at=pc;instruction_in_delay_=delay_slot;
    if((at&3) || !read(at,4,code)){code=0;fail(Stop::AddressError,at,at);return false;}
    const unsigned op=code>>26,rs=(code>>21)&31,rt=(code>>16)&31,rd=(code>>11)&31,sa=(code>>6)&31,fn=code&63;
    const u32 a=r[rs],b=r[rt],im=code&0xffff,sx=(im&0x8000) ? im|0xffff0000u : im;
    const bool branch=op==1 || op==2 || op==3 || (op>=4 && op<=7) || (op==0 && (fn==8 || fn==9));
    if(delay_slot && branch){fail(Stop::Unsupported,at);return false;}
    pc=next_pc;next_pc+=4;delay_slot=false;++instructions;
    auto put=[&](unsigned dst,u32 value){if(dst)r[dst]=value;};
    auto bad=[&](){fail(Stop::Unsupported,at);};
    auto branch_to=[&](bool taken,u32 target){delay_slot=true;if(taken)next_pc=target;};
    const u32 relative=at+4+(sx<<2);
    if(op==0) {
        switch(fn) {
        case 0: case 2: case 3:
            if(rs){bad();break;}
            put(rd,fn==0 ? b<<sa : fn==2 ? b>>sa : arithmetic_right(b,sa));break;
        case 4: case 6: case 7:
            if(sa){bad();break;}
            put(rd,fn==4 ? b<<(a&31) : fn==6 ? b>>(a&31) : arithmetic_right(b,a));break;
        case 8: case 9:
            if(rt || sa || (fn==8 && rd)){bad();break;}
            if(fn==9)put(rd,at+8);
            branch_to(true,a);break;
        case 0x0d: fail(Stop::Break,at);break; // Lab completion, not an IOP exception handler.
        case 0x10: case 0x12:
            if(rs || rt || sa){bad();break;}put(rd,fn==0x10 ? hi : lo);break;
        case 0x11: case 0x13:
            if(rt || rd || sa){bad();break;}if(fn==0x11)hi=a;else lo=a;break;
        case 0x18: case 0x19: {
            if(rd || sa){bad();break;}
            const u64 product=fn==0x18 ? u64(signed32(a)*signed32(b)) : u64(a)*b;
            lo=u32(product);hi=u32(product>>32);break;
        }
        case 0x1a: case 0x1b:
            if(rd || sa){bad();break;}
            if(!b){lo=fn==0x1a && (a&0x80000000u) ? 1 : ~u32(0);hi=a;}
            else if(fn==0x1a){lo=u32(signed32(a)/signed32(b));hi=u32(signed32(a)%signed32(b));}
            else {lo=a/b;hi=a%b;}break;
        case 0x21: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27: case 0x2a: case 0x2b:
            if(sa){bad();break;}
            switch(fn) {
            case 0x21:put(rd,a+b);break;case 0x23:put(rd,a-b);break;
            case 0x24:put(rd,a&b);break;case 0x25:put(rd,a|b);break;case 0x26:put(rd,a^b);break;case 0x27:put(rd,~(a|b));break;
            case 0x2a:put(rd,signed32(a)<signed32(b));break;case 0x2b:put(rd,a<b);break;
            }break;
        default:bad();break;
        }
    } else {
        switch(op) {
        case 1:
            if(rt!=0 && rt!=1 && rt!=16 && rt!=17){bad();break;}
            if(rt&16)put(31,at+8);
            branch_to((rt&1) ? signed32(a)>=0 : signed32(a)<0,relative);break;
        case 2:case 3:
            if(op==3)put(31,at+8);
            branch_to(true,((at+4)&0xf0000000u)|((code&0x03ffffffu)<<2));break;
        case 4:branch_to(a==b,relative);break;case 5:branch_to(a!=b,relative);break;
        case 6:case 7:
            if(rt){bad();break;}branch_to(op==6 ? signed32(a)<=0 : signed32(a)>0,relative);break;
        case 9:put(rt,a+sx);break;
        case 10:put(rt,signed32(a)<signed32(sx));break;case 11:put(rt,a<sx);break;
        case 12:put(rt,a&im);break;case 13:put(rt,a|im);break;case 14:put(rt,a^im);break;
        case 15:if(rs)bad();else put(rt,im<<16);break;
        case 0x20:case 0x24:case 0x21:case 0x25:case 0x23:case 0x28:case 0x29:case 0x2b: {
            const bool store=op==0x28 || op==0x29 || op==0x2b;
            const unsigned bytes=(op==0x20 || op==0x24 || op==0x28) ? 1 : (op==0x21 || op==0x25 || op==0x29) ? 2 : 4;
            const u32 address=a+sx;u32 value=0;
            if(address&(bytes-1)){fail(Stop::AddressError,at,address);break;}
            if(store){if(!write(address,bytes,b))fail(Stop::AddressError,at,address);}
            else if(!read(address,bytes,value))fail(Stop::AddressError,at,address);
            else {
                if(op==0x20 && (value&0x80))value|=0xffffff00u;
                if(op==0x21 && (value&0x8000))value|=0xffff0000u;
                put(rt,value); // Selected PCSX2-style immediate-load profile.
            }break;
        }
        default:bad();break;
        }
    }
    r[0]=0;return stop==Stop::Running;
}
Stop IopCpu::run(u64 budget) {
    if(stop==Stop::Budget)stop=Stop::Running;
    for(u64 n=0;n<budget && stop==Stop::Running;++n)step();
    if(stop==Stop::Running){stop=Stop::Budget;fault_pc=pc;fault_address=0;fault_delay=delay_slot;}
    return stop;
}
} // namespace vitasx2

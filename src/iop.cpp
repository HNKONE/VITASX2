// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop.hpp"
#include "vitasx2/sif.hpp"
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
    cp0={};exception={};exception_count=0;exception_mode=ExceptionMode::Stop;
    intc_status_=intc_mask_=intc_control_=0;
    pc=entry;next_pc=entry+4;delay_slot=fault_delay=instruction_in_delay_=false;stop=Stop::Running;
    if(ram_)std::memset(ram_.get(),0,ram_size);
    std::memset(local_,0,sizeof(local_));
}
bool IopCpu::reset_boot() {
    if(!ready() || !has_rom())return false;
    reset(boot_entry);cp0.status=status_bev;exception_mode=ExceptionMode::Vector;
    return true;
}
bool IopCpu::load_rom(const u8* bytes,std::size_t count) {
    if(!ready() || !bytes || count!=rom_size)return false;
    std::unique_ptr<u8[]> replacement(new(std::nothrow) u8[rom_size]);
    if(!replacement)return false;
    std::memcpy(replacement.get(),bytes,rom_size);rom_=std::move(replacement);return true;
}
bool IopCpu::physical(u32 address,std::size_t count,u32& offset) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    if(address>=window_size)return false;
    offset=address&(ram_size-1);
    return count<=ram_size-offset; // Host spans may not wrap a backing-bank edge.
}
bool IopCpu::rom_physical(u32 address,std::size_t count,u32& offset) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    if(address<rom_base || address>=rom_base+rom_size)return false;
    offset=address-rom_base;return count<=rom_size-offset;
}
bool IopCpu::mapped(u32 address,std::size_t count) const {
    u32 offset;return ram_ && (physical(address,count,offset) || local_physical(address,count,offset) || (rom_ && rom_physical(address,count,offset)));
}
bool IopCpu::writable_mapped(u32 address,std::size_t count) const {u32 offset;return ram_ && (physical(address,count,offset) || local_physical(address,count,offset));}
bool IopCpu::main_ram_mapped(u32 address,std::size_t count) const {u32 offset;return ram_ && physical(address,count,offset);}
bool IopCpu::copy_to_ram(u32 address,const u8* bytes,std::size_t count) {
    u32 offset;if(!ram_ || (!bytes && count) || !physical(address,count,offset))return false;
    if(count)std::memcpy(ram_.get()+offset,bytes,count);
    return true;
}
bool IopCpu::local_physical(u32 address,std::size_t count,u32& offset) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    if(address<local_base || address>=local_base+local_size)return false;
    offset=address-local_base;return count<=local_size-offset;
}
int IopCpu::intc_register(u32 address) {
    if(address>=0x80000000u && address<0xc0000000u)address &= 0x1fffffffu;
    if(address==intc_stat_address)return 0;
    if(address==intc_mask_address)return 1;
    if(address==intc_control_address)return 2;
    return -1;
}
void IopCpu::refresh_interrupt_line() {
    cp0.cause=(cp0.cause&~cause_ip2)|(intc_pending() ? cause_ip2 : 0);
}
bool IopCpu::request_intc(unsigned bit) {
    if(bit>=32)return false;
    intc_status_|=u32(1)<<bit;refresh_interrupt_line();return true;
}
bool IopCpu::read(u32 address,unsigned bytes,u32& value) const {
    const int reg=intc_register(address);
    if(reg<0) {
        if(read_memory(address,bytes,value))return true;
        return sif_ && sif_->read_iop(address,bytes,value);
    }
    if(!ready() || bytes!=4)return false;
    value=reg==0 ? intc_status_ : reg==1 ? intc_mask_ : intc_control_;return true;
}
bool IopCpu::bus_read(u32 address,unsigned bytes,u32& value) {
    if(!read(address,bytes,value))return false;
    if(intc_register(address)==2){intc_control_=0;refresh_interrupt_line();}
    return true;
}
bool IopCpu::read_memory(u32 address,unsigned bytes,u32& value) const {
    u32 offset;if((bytes!=1 && bytes!=2 && bytes!=4) || !ram_)return false;
    const u8* source=nullptr;
    if(physical(address,bytes,offset))source=ram_.get()+offset;
    else if(local_physical(address,bytes,offset))source=local_+offset;
    else if(rom_ && rom_physical(address,bytes,offset))source=rom_.get()+offset;
    else return false;
    value=0;for(unsigned i=0;i<bytes;++i)value |= u32(source[i])<<(8*i);return true;
}
bool IopCpu::write(u32 address,unsigned bytes,u32 value) {
    const int reg=intc_register(address);
    if(reg>=0) {
        if(!ready() || bytes!=4)return false;
        if(reg==0)intc_status_&=value; // IOP uses AND acknowledgement, unlike EE W1C.
        else if(reg==1)intc_mask_=value;
        else intc_control_=value;
        refresh_interrupt_line();return true;
    }
    u32 offset;if((bytes!=1 && bytes!=2 && bytes!=4) || !ram_)return false;
    u8* target=nullptr;
    if(physical(address,bytes,offset))target=ram_.get()+offset;
    else if(local_physical(address,bytes,offset))target=local_+offset;
    else return sif_ && sif_->write_iop(address,bytes,value);
    for(unsigned i=0;i<bytes;++i)target[i]=u8(value>>(8*i));
    return true;
}
void IopCpu::fail(Stop reason,u32 at,u32 address) {
    stop=reason;fault_pc=at;fault_address=address;fault_delay=instruction_in_delay_;
}
void IopCpu::raise(unsigned exception_code,u32 at,u32 address,Stop reason) {
    // R3000A has a three-level KU/IE stack, not the EE's EXL/ERL rules.
    cp0.cause=(cp0.cause&~0x8000007fu)|(exception_code<<2)|(instruction_in_delay_ ? 0x80000000u : 0);
    cp0.epc=instruction_in_delay_ ? at-4 : at;
    if(exception_code==4 || exception_code==5)cp0.bad_vaddr=address;
    const u32 vector=(cp0.status&status_bev) ? 0xbfc00180u : 0x80000080u;
    cp0.status=(cp0.status&~0x3fu)|((cp0.status&0xf)<<2);
    exception={true,cp0.cause,cp0.epc,cp0.bad_vaddr,vector,exception_mode==ExceptionMode::Vector};
    ++exception_count;
    fail(reason,at,address);
    // Discard a pending branch even for a fault in its delay slot.
    delay_slot=false;
    if(exception.dispatched){pc=vector;next_pc=vector+4;stop=Stop::Running;}
}
bool IopCpu::step() {
    if(stop!=Stop::Running)return false;
    r[0]=0;const u32 at=pc;instruction_in_delay_=delay_slot;
    // One latched SBUS source, admitted only when this CPU advances a boundary.
    if(sif_ && sif_->take_iop_request())request_intc(1);
    refresh_interrupt_line();
    // Selected instruction-boundary profile; no scheduler or peripheral latency.
    if(intc_pending() && (cp0.status&0x401)==0x401){code=0;raise(0,at);return stop==Stop::Running;}
    if(at&3){code=0;raise(4,at,at,Stop::AddressError);return stop==Stop::Running;}
    // Unknown devices/ROM are a lab boundary, not a fabricated CPU exception.
    if(!read_memory(at,4,code)){code=0;fail(Stop::AddressError,at,at);return false;}
    const unsigned op=code>>26,rs=(code>>21)&31,rt=(code>>16)&31,rd=(code>>11)&31,sa=(code>>6)&31,fn=code&63;
    const u32 a=r[rs],b=r[rt],im=code&0xffff,sx=(im&0x8000) ? im|0xffff0000u : im;
    const bool branch=op==1 || op==2 || op==3 || (op>=4 && op<=7) || (op==0 && (fn==8 || fn==9));
    if(delay_slot && branch){fail(Stop::Unsupported,at);return false;}
    pc=next_pc;next_pc+=4;delay_slot=false;++instructions;
    auto put=[&](unsigned dst,u32 value){if(dst)r[dst]=value;};
    auto bad=[&](){fail(Stop::Unsupported,at);};
    auto branch_to=[&](bool taken,u32 target){delay_slot=true;if(taken)next_pc=target;};
    auto checked=[&](unsigned dst,s64 value){
        if(value<(-0x7fffffffLL-1) || value>0x7fffffffLL)raise(12,at);
        else put(dst,u32(value));
    };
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
        case 0x0c: raise(8,at);break;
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
        case 0x20: case 0x22:
            if(sa){bad();break;}
            checked(rd,fn==0x20 ? signed32(a)+signed32(b) : signed32(a)-signed32(b));break;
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
        case 8:checked(rt,signed32(a)+signed32(sx));break;
        case 9:put(rt,a+sx);break;
        case 10:put(rt,signed32(a)<signed32(sx));break;case 11:put(rt,a<sx);break;
        case 12:put(rt,a&im);break;case 13:put(rt,a|im);break;case 14:put(rt,a^im);break;
        case 15:if(rs)bad();else put(rt,im<<16);break;
        case 0x10:
            if(code==0x42000010u) {
                // RFE changes Status only; JR's delay slot performs the return.
                cp0.status=(cp0.status&~0xfu)|((cp0.status&0x3c)>>2);
            } else if((rs==0 || rs==4) && !(code&0x7ff)) {
                if(rs==0) {
                    switch(rd) {
                    case 8:put(rt,cp0.bad_vaddr);break;case 12:put(rt,cp0.status);break;
                    case 13:put(rt,cp0.cause);break;case 14:put(rt,cp0.epc);break;
                    case 15:put(rt,prid);break;default:bad();break;
                    }
                } else {
                    // Restrict writes until interrupts/debug/cache control exist.
                    if(rd==12)cp0.status=b;else if(rd==14)cp0.epc=b;else bad();
                }
            } else bad();
            break;
        case 0x22:case 0x26:case 0x2a:case 0x2e: {
            const u32 address=a+sx,aligned=address&~u32(3);
            const unsigned shift=(address&3)*8;
            const bool store=op==0x2a || op==0x2e;
            u32 memory=0;
            // Merge transactions are backing-memory only. In particular, never
            // read a consuming MMIO register as part of a partial transaction.
            if((store && !writable_mapped(aligned,4)) || !read_memory(aligned,4,memory)) {
                fail(Stop::AddressError,at,address);break;
            }
            if(op==0x22)put(rt,(b&(0x00ffffffu>>shift))|(memory<<(24-shift)));
            else if(op==0x26)put(rt,(b&(0xffffff00u<<(24-shift)))|(memory>>shift));
            else {
                const u32 value=op==0x2a ? (b>>(24-shift))|(memory&(0xffffff00u<<shift))
                    : (b<<shift)|(memory&(0x00ffffffu>>(24-shift)));
                if(!write(aligned,4,value))fail(Stop::AddressError,at,address);
            }
            break;
        }
        case 0x20:case 0x24:case 0x21:case 0x25:case 0x23:case 0x28:case 0x29:case 0x2b: {
            const bool store=op==0x28 || op==0x29 || op==0x2b;
            const unsigned bytes=(op==0x20 || op==0x24 || op==0x28) ? 1 : (op==0x21 || op==0x25 || op==0x29) ? 2 : 4;
            const u32 address=a+sx;u32 value=0;
            if(address&(bytes-1)){raise(store ? 5 : 4,at,address,Stop::AddressError);break;}
            if(store){if(!write(address,bytes,b))fail(Stop::AddressError,at,address);}
            else if(!bus_read(address,bytes,value))fail(Stop::AddressError,at,address);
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

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/ee_timers.hpp"
namespace vitasx2 {
bool EeTimers::decode(u32 a,std::size_t bytes,unsigned& index,unsigned& reg){
    if(bytes!=4||(a&3))return false;
    if(a>=0x80000000u&&a<0xc0000000u)a&=0x1fffffffu;
    if(a<base||a>=base+0x2000)return false;
    const u32 offset=a-base;index=offset/0x800;reg=offset%0x800;
    return reg==0||reg==0x10||reg==0x20;
}
bool EeTimers::mapped(u32 a,std::size_t bytes){unsigned index,reg;return decode(a,bytes,index,reg);}
bool EeTimers::read(u32 a,unsigned bytes,u32& value) const {
    unsigned i,r;if(!decode(a,bytes,i,r))return false;
    const auto& c=counters_[i];value=r==0?c.count:r==0x10?c.mode:c.target;++reads_;return true;
}
bool EeTimers::write(u32 a,unsigned bytes,u32 value){
    unsigned i,r;if(!decode(a,bytes,i,r))return false;
    auto& c=counters_[i];
    if(r==0x10){
        // No h/v blank source or gate model yet. ZRET without compare IRQ has
        // differing reference descriptions; that combination is not selected.
        if((value&~0xfffu)||(value&4)||((value&3)==3)||((value&0x40)&&!(value&0x100)))return false;
        c.mode=u16((c.mode&0xc00&~value)|(value&0x3ff));
    }else if(r==0)c.count=u16(value);else c.target=u16(value);
    ++writes_;return true;
}
u32 EeTimers::next_irq(u32 enabled,u64& distance) const {
    u32 sources=0;u64 nearest=0;
    for(unsigned i=0;i<counters_.size();++i){
        const auto& c=counters_[i];const u32 bit=1u<<(9+i);
        if(!(enabled&bit)||!(c.mode&0x80))continue;
        const u32 target=c.target>c.count?c.target-c.count:0x10000u-c.count+c.target;
        const u32 wrap=0x10000u-c.count;
        u32 ticks=0;
        if((c.mode&0x100)&&!(c.mode&0x400))ticks=target;
        // ZRET at a nonzero target before wrap prevents later overflow,
        // including while the compare IRQ itself is already latched.
        if((c.mode&0x200)&&!(c.mode&0x800)&&(!(c.mode&0x40)||!c.target||wrap<=target))
            if(!ticks||wrap<ticks)ticks=wrap;
        if(!ticks)continue;
        const u32 divisor=(c.mode&3)==0?2:(c.mode&3)==1?32:512;
        const u64 delta=u64(ticks)*divisor-cycles_%divisor;
        if(!sources||delta<nearest){sources=bit;nearest=delta;}
        else if(delta==nearest)sources|=bit;
    }
    if(sources)distance=nearest;
    return sources;
}
u32 EeTimers::advance(u64 delta){
    u32 irq=0;
    for(unsigned i=0;i<counters_.size();++i){
        auto& c=counters_[i];if(!(c.mode&0x80))continue;
        const u32 divisor=(c.mode&3)==0?2:(c.mode&3)==1?32:512;
        const u64 ticks=delta/divisor+((cycles_%divisor+delta%divisor)/divisor);
        if(!ticks)continue;
        const u32 until_wrap=0x10000u-c.count;
        const u32 until_target=c.target>c.count?c.target-c.count:0x10000u-c.count+c.target;
        const bool hit=ticks>=until_target;
        bool overflow=ticks>=until_wrap;
        if((c.mode&0x40)&&hit){
            const u32 period=c.target?c.target:0x10000u;
            const u64 after=ticks-until_target;
            overflow=until_wrap<=until_target||(period==0x10000u&&after>=period);
            c.count=u16(after%period);
        }else c.count=u16(c.count+u32(ticks%0x10000u));
        if(hit&&(c.mode&0x100)&&!(c.mode&0x400)){c.mode|=0x400;irq|=u32(1)<<(9+i);++irq_events_;}
        if(overflow&&(c.mode&0x200)&&!(c.mode&0x800)){c.mode|=0x800;irq|=u32(1)<<(9+i);++irq_events_;}
    }
    cycles_+=delta;return irq;
}
} // namespace vitasx2

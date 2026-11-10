// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/iop_diagnostics.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <vector>

namespace vitasx2 {
namespace {
constexpr u32 base=IopCpu::lab_entry,local=IopCpu::local_base,size=IopCpu::local_size,brk=13;
u32 imm(unsigned op,unsigned rs,unsigned rt,int v){return (op<<26)|(rs<<21)|(rt<<16)|u16(v);}
u32 read(const IopCpu& c,u32 at,unsigned width=4){u32 v=0;c.read(at,width,v);return v;}
void program(IopCpu& c,std::initializer_list<u32> words) {
    std::memset(c.r,0,sizeof(c.r));c.hi=c.lo=c.code=c.fault_pc=c.fault_address=0;c.instructions=c.exception_count=0;
    c.cp0={};c.exception={};c.exception_mode=ExceptionMode::Stop;c.pc=base;c.next_pc=base+4;
    c.delay_slot=c.fault_delay=false;c.stop=Stop::Running;u32 at=base;for(u32 w:words){c.write(at,4,w);at+=4;}
}
u32 merge(unsigned op,unsigned off,u32 memory,u32 value) {
    u8 m[4],r[4];for(unsigned n=0;n<4;++n){m[n]=u8(memory>>(8*n));r[n]=u8(value>>(8*n));}
    if(op==0x22)for(unsigned n=0;n<=off;++n)r[3-off+n]=m[n];
    if(op==0x26)for(unsigned n=off;n<4;++n)r[n-off]=m[n];
    if(op==0x2a)for(unsigned n=0;n<=off;++n)m[n]=r[3-off+n];
    if(op==0x2e)for(unsigned n=off;n<4;++n)m[n]=r[n-off];
    const auto* p=op<0x28 ? r:m;u32 out=0;for(unsigned n=0;n<4;++n)out|=u32(p[n])<<(8*n);return out;
}
std::vector<u64> state(const IopCpu& c) {
    std::vector<u64> v={c.pc,c.next_pc,c.code,c.fault_pc,c.fault_address,c.instructions,u64(c.stop),c.delay_slot,c.fault_delay,
        c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,c.exception_count,c.hi,c.lo,c.has_rom(),c.intc_status(),c.intc_mask(),c.intc_control()};
    for(u32 r:c.r)v.push_back(r);
    for(u32 at:{local,local+4,local+size-36,local+size-32,local+size-28,local+size-24,local+size-20,local+size-4})v.push_back(read(c,at));
    return v;
}
}
void prepare_iop_local_smoke(IopCpu& c) {
    c.reset();program(c,{imm(15,0,29,0x1f80),imm(13,29,29,0xff0),imm(9,29,29,-16),imm(15,0,8,0x1234),imm(13,8,8,0x5678),
        imm(0x2b,29,8,4),(3u<<26)|((base+64)>>2),imm(0x2b,29,31,0),imm(0x23,29,31,0),imm(9,29,29,16),brk});
    const u32 function[]={imm(0x23,29,2,4),imm(9,2,2,1),imm(0x2b,29,2,8),(31u<<21)|8,imm(0x21,29,4,6)};
    for(unsigned n=0;n<5;++n)c.write(base+64+4*n,4,function[n]);
    c.write(local+0xfdc,4,0xa5a5a5a5);c.write(local+0xfec,4,0x5a5a5a5a);
}
bool verify_iop_local_smoke(const IopCpu& c) {
    return c.stop==Stop::Break && c.instructions==16 && c.fault_pc==base+40 && c.pc==base+44 && c.next_pc==base+48
        && c.code==brk && !c.fault_address && !c.fault_delay && !c.delay_slot && !c.r[0] && c.r[2]==0x12345679 && c.r[4]==0x1234
        && c.r[8]==0x12345678 && c.r[29]==local+0xff0 && c.r[31]==base+32 && !c.hi && !c.lo && !c.exception_count && !c.exception.valid
        && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.cp0.bad_vaddr && !c.intc_status() && !c.intc_mask() && !c.intc_control()
        && read(c,local+0xfdc)==0xa5a5a5a5 && read(c,local+0xfe0)==base+32 && read(c,local+0xfe4)==0x12345678
        && read(c,local+0xfe8)==0x12345679 && read(c,local+0xfec)==0x5a5a5a5a;
}
TestStats iop_local_tests(IopCpu& c,Emit emit,void* context,unsigned first_index) {
    TestStats stats;auto check=[&](const char* name,bool ok){++stats.total;stats.passed+=ok;char s[190];
        std::snprintf(s,sizeof(s),"%s IOP %02u %s",ok ? "PASS":"FAIL",first_index+stats.total,name);emit(context,s);};
    c.reset();c.clear_rom();bool zero=true;for(u32 n=0;n<size;n+=4)zero &= read(c,local+n)==0;
    check("Reset zeroes the complete selected 4 KiB IOP local page",zero);

    c.write(local,4,0x80ff7f01);bool widths=read(c,local,1)==1 && read(c,local+1,2)==0xff7f && read(c,local,4)==0x80ff7f01;
    for(unsigned n:{0u,3u,5u,8u,16u}){u32 v=0x12345678;widths &= !c.read(local,n,v) && v==0x12345678 && !c.write(local,n,0) && read(c,local)==0x80ff7f01;}
    check("Local host reads/writes support only 1/2/4 little-endian bytes",widths);

    bool aliases=true;for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        const u32 at=local|alias;aliases &= c.mapped(at,size) && c.writable_mapped(at,size) && c.mapped(at+size-1,1)
            && !c.mapped(at+size-1,2) && !c.mapped(at+size,0) && !c.mapped(at,std::numeric_limits<std::size_t>::max());
        c.write(at+16,4,at);aliases &= read(c,local+16)==at;
    }
    check("Physical/KSEG aliases share exactly one bounded writable local page",aliases);

    bool holes=true;c.write(local+size-4,4,0x89abcdef);
    for(u32 at:{local-1,local+size,0x3f800000u,0x5f800000u,0x7f800000u,0xdf800000u,0xff800000u}) {
        u32 v=0x12345678;holes &= !c.mapped(at,1) && !c.writable_mapped(at,1) && !c.read(at,1,v) && v==0x12345678 && !c.write(at,1,0);
    }
    holes &= !c.write(local+size-1,2,0) && read(c,local+size-4)==0x89abcdef;
    check("Neighbor pages, fake aliases and crossing spans reject atomically",holes);

    bool bytes=true;for(unsigned value=0;value<256;++value)for(u32 off:{0u,1u,size-2,size-1})for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        bytes &= c.write((local+off)|alias,1,value) && read(c,local+off,1)==value;
    }
    check("Every byte value survives all local aliases at both page edges",bytes);

    bool unaligned=true;for(unsigned width:{1u,2u,4u})for(unsigned off=0;off<4;++off) {
        c.write(local+32,4,0);c.write(local+36,4,0);unaligned &= c.write(local+32+off,width,0x89abcdef)
            && read(c,local+32+off,width)==(0x89abcdefu&(width==4 ? ~u32(0):((u32(1)<<(8*width))-1)));
    }
    check("Host inspection allows unaligned spans wholly inside the local page",unaligned);

    bool loads=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned op:{0x20u,0x24u,0x21u,0x25u,0x23u})for(unsigned rt:{0u,1u,2u}) {
        const unsigned width=op==0x20 || op==0x24 ? 1:op==0x21 || op==0x25 ? 2:4;
        program(c,{imm(op,1,rt,0),brk});c.r[1]=(local+64)|alias;c.write(local+64,4,0x80008080);
        const u32 want=op==0x20 ? 0xffffff80:op==0x24 ? 0x80:op==0x21 ? 0xffff8080:op==0x25 ? 0x8080:0x80008080;
        loads &= c.run(4)==Stop::Break && c.r[rt]==(rt ? want:0) && !c.exception_count && read(c,local+64,width)==(want&(width==4 ? ~u32(0):width==2 ? 0xffff:0xff));
    }
    check("Guest local scalar loads preserve sign/zero rules, r0 and repeated base registers",loads);

    bool stores=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned op:{0x28u,0x29u,0x2bu})for(unsigned rt:{0u,1u,2u}) {
        program(c,{imm(op,1,rt,0),brk});c.r[1]=(local+64)|alias;if(rt==2)c.r[rt]=0x89abcdef;c.write(local+64,4,0x76543210);
        const unsigned width=op==0x28 ? 1:op==0x29 ? 2:4;const u32 mask=width==4 ? ~u32(0):width==2 ? 0xffff:0xff;
        const u32 expected=(0x76543210u&~mask)|(c.r[rt]&mask);
        stores &= c.run(4)==Stop::Break && read(c,local+64)==expected && !c.exception_count;
    }
    check("Guest local stores preserve unrelated bytes and capture old source/base values",stores);

    bool align=true;for(unsigned op:{0x21u,0x23u,0x29u,0x2bu})for(unsigned rt:{0u,2u}) {
        program(c,{imm(4,0,0,2),imm(op,1,rt,1),brk,brk});c.r[1]=local+64;c.r[2]=0x12345678;c.write(local+64,4,0x89abcdef);
        align &= c.run(8)==Stop::AddressError && c.cp0.cause==(op>=0x28 ? 0x80000014u:0x80000010u) && c.cp0.epc==base
            && c.cp0.bad_vaddr==local+65 && c.fault_delay && read(c,local+64)==0x89abcdef;
    }
    check("Misaligned local scalar access keeps AdEL/AdES, r0 validation and delay EPC/BD",align);

    bool merges=true;for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned off=0;off<4;++off)
        for(unsigned op:{0x22u,0x26u,0x2au,0x2eu})for(u32 value:{0u,0xffffffffu,0x89abcdefu,0x76543210u}) {
            program(c,{imm(op,1,2,0),brk});c.r[1]=(local+64+off)|alias;c.r[2]=value;c.write(local+64,4,0x807f01ff);
            merges &= c.run(4)==Stop::Break && (op<0x28 ? c.r[2]==merge(op,off,0x807f01ff,value):read(c,local+64)==merge(op,off,0x807f01ff,value)) && !c.exception_count;
        }
    check("All four local merge commands agree with an independent byte-routing oracle",merges);

    program(c,{imm(0x26,1,2,0),imm(0x22,1,2,3),brk});c.r[1]=local+size-1;c.r[2]=0x11223344;c.write(local+size-4,4,0x89abcdef);
    bool edge=c.run(8)==Stop::AddressError && c.r[2]==0x11223389 && c.fault_address==local+size+2 && !c.exception_count;
    program(c,{imm(0x2e,1,2,0),imm(0x2a,1,2,3),brk});c.r[1]=local+size-1;c.r[2]=0x11223344;c.write(local+size-4,4,0x89abcdef);
    check("Local merge pairs retain a completed first half when the next page is absent",edge && c.run(8)==Stop::AddressError
        && read(c,local+size-4)==0x44abcdef && c.fault_address==local+size+2 && !c.exception_count);

    bool pairs=true;for(bool store:{false,true})for(bool reverse:{false,true})for(unsigned off=0;off<4;++off) {
        const u32 left=imm(store ? 0x2a:0x22,1,2,3),right=imm(store ? 0x2e:0x26,1,2,0);
        program(c,{reverse ? right:left,reverse ? left:right,brk});c.r[1]=local+64+off;c.r[2]=0x89abcdef;
        for(unsigned n=0;n<8;++n)c.write(local+64+n,1,store ? 0xa5:0x80+n);
        pairs &= c.run(8)==Stop::Break;
        if(!store)pairs &= c.r[2]==0x83828180u+off*0x01010101u;
        else for(unsigned n=0;n<8;++n)pairs &= read(c,local+64+n,1)==(n>=off && n<off+4 ? (0x89abcdefu>>(8*(n-off)))&255:0xa5);
    }
    check("Local paired loads/stores work in either order and preserve neighboring bytes",pairs);

    c.write(0,4,0x12345678);c.write(local,4,0x89abcdef);u32 missing=0x55555555;
    check("The local page is separate from main RAM and never extends into the neighboring device page",read(c,0)==0x12345678
        && read(c,local)==0x89abcdef && !c.read(local+size,4,missing) && missing==0x55555555 && !c.write(local+size,4,0));

    std::vector<u8> rom(IopCpu::rom_size,0);rom[0]=0xa5;bool reset=c.load_rom(rom.data(),rom.size());
    auto bridge=std::make_shared<SifRegisters>();const auto old=c.sif();c.attach_sif(bridge);bridge->write_ee(SifRegisters::ee_base,4,0x1234);
    c.write(local,4,~u32(0));c.write(local+size-4,4,~u32(0));c.reset();
    check("CPU reset clears local bytes while retaining installed ROM and the shared bus",reset && !read(c,local) && !read(c,local+size-4)
        && c.has_rom() && read(c,IopCpu::rom_base,1)==0xa5 && c.sif()==bridge && bridge->mscom()==0x1234);c.attach_sif(old);

    c.write(local,4,0x1234);bool boot=c.reset_boot() && !read(c,local) && c.pc==IopCpu::boot_entry && c.has_rom();
    c.clear_rom();c.write(local,4,0x5678);const auto saved=state(c);
    check("Boot reset clears local memory on success; absent-ROM rejection preserves it",boot && !c.reset_boot() && state(c)==saved && read(c,local)==0x5678);

    c.write(local+size-4,4,0x89abcdef);const auto before_rom=state(c);bool rom_copy=!c.load_rom(nullptr,rom.size()) && !c.load_rom(rom.data(),rom.size()-1) && state(c)==before_rom;
    rom_copy &= c.load_rom(rom.data(),rom.size()) && read(c,local)==0x5678 && read(c,local+size-4)==0x89abcdef;c.clear_rom();
    check("Rejected or successful ROM installation does not overwrite local memory",rom_copy && read(c,local+size-4)==0x89abcdef);

    bool isolated=c.load_rom(rom.data(),rom.size());c.write(64,4,0x12345678);c.write(local+64,4,0x89abcdef);
    isolated &= read(c,64)==0x12345678 && read(c,local+64)==0x89abcdef && read(c,IopCpu::rom_base,1)==0xa5;
    c.clear_rom();check("Main RAM, installed ROM and local backing retain independent payloads",isolated && read(c,64)==0x12345678 && read(c,local+64)==0x89abcdef);

    c.reset();c.attach_sif(bridge);bridge->reset();bridge->write_ee(SifRegisters::ee_base,4,0x1234);bridge->write_ee(SifRegisters::ee_base+0x40,4,SifRegisters::request_iop);
    c.request_intc(1);c.write(IopCpu::intc_mask_address,4,2);c.write(IopCpu::intc_control_address,4,1);bool mmio=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned width:{1u,2u,4u}) {
        mmio &= c.write((local+64)|alias,width,0x89abcdef) && c.bus_read((local+64)|alias,width,missing);
    }
    check("Local data accesses never consume I_CTRL, alter SIF words or admit a queued signal",mmio && c.intc_status()==2 && c.intc_mask()==2
        && c.intc_control()==1 && bridge->mscom()==0x1234 && bridge->iop_request_pending());c.attach_sif(old);

    c.reset();bool execute=true;for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        program(c,{brk});c.write(local+64,4,imm(9,0,2,42));c.write(local+68,4,brk);c.pc=(local+64)|alias;c.next_pc=c.pc+4;
        execute &= c.run(8)==Stop::Break && c.r[2]==42 && c.instructions==2 && c.fault_pc==((local+68)|alias) && !c.exception_count;
    }
    check("The selected interpreter fetch profile can execute page-0 backing through all aliases",execute);

    bool fetch_edge=true;for(u32 alias:{0u,0x80000000u,0xa0000000u}) {
        program(c,{brk});c.write(local+size-4,4,0);c.pc=(local+size-4)|alias;c.next_pc=c.pc+4;
        fetch_edge &= c.run(8)==Stop::AddressError && c.instructions==1 && c.fault_pc==((local+size)|alias) && !c.exception_count;
    }
    check("Fetch at the local page edge stops at the unmapped next page without wrap",fetch_edge);

    prepare_iop_local_smoke(c);c.run(100);check("Guest call uses a guarded local stack and returns correctly in 16 instructions",verify_iop_local_smoke(c));

    const auto expected=state(c);bool budgets=true;prepare_iop_local_smoke(c);auto initial=state(c);initial[3]=base;initial[6]=u64(Stop::Budget);c.run(0);budgets &= state(c)==initial;
    c.stop=Stop::Cancelled;const auto cancelled=state(c);budgets &= !c.step() && c.run(64)==Stop::Cancelled && state(c)==cancelled;
    for(u64 budget=1;budget<=24;++budget){prepare_iop_local_smoke(c);for(unsigned n=0;n<32 && (c.stop==Stop::Running || c.stop==Stop::Budget);++n)c.run(budget);
        budgets &= state(c)==expected && verify_iop_local_smoke(c);}
    prepare_iop_local_smoke(c);for(unsigned n=0;n<16;++n)c.step();
    check("Local stack smoke matches public step, zero/stopped work and budgets 1..24",budgets && state(c)==expected);

    c.reset();program(c,{imm(9,0,2,1),brk});c.r[29]=local+0xfe0;c.r[31]=0x12345678;c.r[8]=IopCpu::intc_stat_address;
    const u32 handler[]={0x401a7000,imm(0x2b,29,26,0),imm(0x2b,29,31,4),imm(9,0,27,-3),imm(0x2b,8,27,0),
        imm(0x23,29,26,0),imm(0x23,29,31,4),(26u<<21)|8,0x42000010};
    for(unsigned n=0;n<9;++n)c.write(0x80000080+4*n,4,handler[n]);
    c.write(IopCpu::intc_mask_address,4,2);c.write(IopCpu::intc_control_address,4,1);c.request_intc(1);c.cp0.status=0x401;c.exception_mode=ExceptionMode::Vector;
    check("An IRQ handler saves/restores through local stack while acknowledging INTC",c.run(64)==Stop::Break && c.instructions==11 && c.r[2]==1
        && c.r[31]==0x12345678 && read(c,local+0xfe0)==base && read(c,local+0xfe4)==0x12345678 && c.exception_count==1 && !c.intc_status() && !c.cp0.cause && c.cp0.status==0x401);

    prepare_iop_local_smoke(c);c.run(100);bool negative=verify_iop_local_smoke(c);--c.instructions;negative &= !verify_iop_local_smoke(c);++c.instructions;
    c.r[29]^=4;negative &= !verify_iop_local_smoke(c);c.r[29]^=4;c.write(local+0xfdc,4,0);negative &= !verify_iop_local_smoke(c);c.write(local+0xfdc,4,0xa5a5a5a5);
    c.write(local+0xfe0,4,0);negative &= !verify_iop_local_smoke(c);c.write(local+0xfe0,4,base+32);
    c.r[31]^=4;negative &= !verify_iop_local_smoke(c);c.r[31]^=4;
    check("Local smoke verifier rejects wrong work, SP, guard, saved return and restored RA",negative && verify_iop_local_smoke(c));
    return stats;
}
} // namespace vitasx2

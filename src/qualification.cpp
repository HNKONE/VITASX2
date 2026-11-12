// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/qualification.hpp"
#include <cstdio>
namespace vitasx2 {
Qualification qualify_elf(Cpu& c,u64 budget) {
    Qualification out;out.entry=c.pc;std::array<TraceEntry,32> ring{};unsigned next=0;
    if(c.stop==Stop::Budget)c.stop=Stop::Running;
    while(out.attempts<budget&&c.stop==Stop::Running){
        auto& t=ring[next];t.pc=c.pc;t.delay=c.delay_slot;t.service=c.GPR.r[3].UL[0];
        u64 op=0;t.fetched=c.main_ram_mapped(c.pc,4)&&c.read(c.pc,4,op);t.opcode=t.fetched?u32(op):0;
        next=(next+1)%ring.size();if(out.count<ring.size())++out.count;
        const u64 before=c.instructions;c.step();t.counted=c.instructions!=before;++out.attempts;
    }
    if(c.stop==Stop::Running)c.run(0); // Preserve normal budget stop diagnostics.
    const unsigned first=out.count==ring.size()?next:0;
    for(unsigned n=0;n<out.count;++n)out.trace[n]=ring[(first+n)%ring.size()];
    return out;
}
const char* qualification_stop(const Cpu& c) {
    switch(c.stop){
    case Stop::Exception:return ((c.cp0.cause>>2)&31)==8?"kernel_syscall":"guest_exception";
    case Stop::Unsupported:return "unsupported_instruction";
    case Stop::AddressError:return "address_or_device_access";
    case Stop::Budget:return "instruction_limit";
    case Stop::Break:return "diagnostic_break";
    case Stop::Cancelled:return "cancelled";
    default:return "running";
    }
}
bool write_qualification(const Cpu& c,const GifGs& g,const GifDma& d,const Qualification& q,const char* path,std::string& error) {
    error.clear();if(q.count>q.trace.size()){error="Invalid trace length";return false;}
    if(!path||!*path){error="Qualification output path is empty";return false;}
    FILE* f=std::fopen(path,"wb");if(!f){error="Cannot open qualification report";return false;}
    const bool syscall=c.stop==Stop::Exception&&((c.cp0.cause>>2)&31)==8;
    const u32 service=c.GPR.r[3].UL[0];
    std::fprintf(f,"{\n  \"schema\": 1,\n  \"compatibility\": \"not_established\",\n  \"stop\": \"%s\",\n  \"entry\": \"%08x\",\n  \"pc\": \"%08x\",\n  \"opcode\": \"%08x\",\n  \"instructions\": %llu,\n  \"attempts\": %llu,\n  \"fault_address\": \"%08x\",\n",qualification_stop(c),q.entry,c.fault_pc,c.code,(unsigned long long)c.instructions,(unsigned long long)q.attempts,c.fault_address);
    if(syscall)std::fprintf(f,"  \"syscall\": {\"id\": %u, \"name\": \"%s\"},\n",service,service==60?"SetupThread":"unimplemented");
    else std::fputs("  \"syscall\": null,\n",f);
    std::fprintf(f,"  \"cp0\": {\"status\": \"%08x\", \"cause\": \"%08x\", \"epc\": \"%08x\", \"bad_vaddr\": \"%08x\", \"events\": %llu, \"dispatched\": %s},\n",c.cp0.status,c.cp0.cause,c.cp0.epc,c.cp0.bad_vaddr,(unsigned long long)c.exception_count,c.exception.dispatched?"true":"false");
    std::fprintf(f,"  \"graphics\": {\"dma_transfers\": %llu, \"dma_qwords\": %llu, \"gif_packets\": %llu, \"pixel_writes\": %llu, \"color_hash\": \"%08x\", \"depth_hash\": \"%08x\"},\n",(unsigned long long)d.transfers(),(unsigned long long)d.qwords(),(unsigned long long)g.packets(),(unsigned long long)g.pixel_writes(),g.checksum(),g.depth_checksum());
    std::fputs("  \"gpr\": [\n",f);
    for(unsigned n=0;n<32;++n)std::fprintf(f,"    {\"index\": %u, \"low\": \"%016llx\", \"high\": \"%016llx\"}%s\n",n,(unsigned long long)c.GPR.r[n].UD[0],(unsigned long long)c.GPR.r[n].UD[1],n==31?"":",");
    std::fputs("  ],\n  \"trace\": [\n",f);
    for(unsigned n=0;n<q.count;++n){const auto& t=q.trace[n];std::fprintf(f,"    {\"pc\": \"%08x\", \"opcode\": \"%08x\", \"v1\": %u, \"delay\": %s, \"fetched\": %s, \"counted\": %s}%s\n",t.pc,t.opcode,t.service,t.delay?"true":"false",t.fetched?"true":"false",t.counted?"true":"false",n+1==q.count?"":",");}
    std::fputs("  ]\n}\n",f);
    const bool written=!std::ferror(f);const bool closed=std::fclose(f)==0;
    if(!written||!closed){error="Could not write complete qualification report";return false;}
    return true;
}
} // namespace vitasx2

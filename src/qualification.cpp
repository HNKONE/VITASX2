// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/qualification.hpp"
#include "vitasx2/bootstrap_kernel.hpp"
#include "vitasx2/sif0_dma.hpp"
#include "vitasx2/sif1_dma.hpp"
#include "vitasx2/sif.hpp"
#include <cstdio>
#include "vitasx2/gs_control.hpp"
#include "vitasx2/ee_tlb.hpp"
namespace vitasx2 {
Qualification qualify_elf(Cpu& c,u64 budget) {
    Qualification out;out.entry=c.pc;std::array<TraceEntry,32> ring{};unsigned next=0;
    if(c.stop==Stop::Budget)c.stop=Stop::Running;
    while(out.attempts<budget&&(c.stop==Stop::Running||c.stop==Stop::Blocked)){
        TraceEntry t{};t.pc=c.pc;t.delay=c.delay_slot;t.service=c.GPR.r[3].UL[0];
        u32 op=0;t.fetched=c.instruction_word(c.pc,op);t.opcode=t.fetched?op:0;
        const u64 before=c.instructions;c.step();t.counted=c.instructions!=before;
        if(!t.counted&&c.stop==Stop::Blocked)break; // Quiescent probe is no event.
        ring[next]=t;next=(next+1)%ring.size();if(out.count<ring.size())++out.count;
        ++out.attempts;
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
    case Stop::Blocked:return "no_runnable_thread";
    case Stop::Exited:return "process_exit";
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
    std::fprintf(f,"  \"execution_profile\": \"%s\",\n",c.bootstrap()?(c.bootstrap()->kernel_entry()?"kernel_entry_hle":"root_bootstrap_hle"):"raw");
    if(const auto k=c.bootstrap();k&&k->process_exit().enabled){const auto& e=k->process_exit();
        std::fprintf(f,"  \"process_exit\": {\"profile\": \"owned_root_terminal_lab\", \"complete\": %s, \"code\": \"%08x\", \"pc\": \"%08x\", \"instructions\": %llu, \"retired_threads\": %u, \"retired_semaphores\": %u, \"retired_handlers\": %u},\n",e.complete?"true":"false",e.code,e.pc,(unsigned long long)e.instructions,e.threads,e.semaphores,e.handlers);
    }
    if(const auto k=c.bootstrap()){
        const auto& r=k->root();const auto& h=k->heap();
        std::fprintf(f,"  \"bootstrap\": {\"handled_calls\": %llu, \"cache_syncs\": %llu, \"last_service\": %u, \"last_pc\": \"%08x\", \"argc\": %u, ",
            (unsigned long long)k->handled_calls(),(unsigned long long)k->cache_syncs(),k->last_service(),k->last_pc(),k->argc());
        std::fprintf(f,"\"root\": {\"active\": %s, \"id\": %u, \"gp\": \"%08x\", \"stack_base\": \"%08x\", \"stack_size\": \"%08x\", \"stack_top\": \"%08x\", \"initial_sp\": \"%08x\", \"args\": \"%08x\", \"exit\": \"%08x\", \"priority\": %u}, ",
            r.active?"true":"false",r.id,r.gp,r.stack_base,r.stack_size,r.stack_top,r.initial_sp,r.args,r.exit,r.priority);
        std::fprintf(f,"\"heap\": {\"active\": %s, \"begin\": \"%08x\", \"end\": \"%08x\"}},\n",h.active?"true":"false",h.begin,h.end);
    }else std::fputs("  \"bootstrap\": null,\n",f);
    if(const auto k=c.bootstrap()){
        std::fprintf(f,"  \"osd_config\": {\"word\": \"%08x\", \"reads\": %llu, \"writes\": %llu, \"extended_reads\": %llu, \"extended_writes\": %llu, \"extended\": \"",k->osd_config(),(unsigned long long)k->osd_reads(),(unsigned long long)k->osd_writes(),(unsigned long long)k->osd_extended_reads(),(unsigned long long)k->osd_extended_writes());
        for(u8 byte:k->osd_extended())std::fprintf(f,"%02x",unsigned(byte));
        std::fputs("\"},\n",f);
    }else std::fputs("  \"osd_config\": null,\n",f);
    if(const auto k=c.bootstrap()){
        const auto b=c.sif();const auto& sys=k->sif_system();
        std::fprintf(f,"  \"sif_registers\": {\"bound\": %s, \"reads\": %llu, \"writes\": %llu, \"last_register\": \"%08x\", \"system\": [\"%08x\",\"%08x\",\"%08x\"], \"mscom\": \"%08x\", \"smcom\": \"%08x\", \"msflag\": \"%08x\", \"smflag\": \"%08x\", \"control\": \"%08x\", \"iop_request_pending\": %s},\n",
            k->sif_attached(c)?"true":"false",(unsigned long long)k->sif_reads(),(unsigned long long)k->sif_writes(),k->sif_last_register(),sys[0],sys[1],sys[2],b?b->mscom():0,b?b->smcom():0,b?b->msflg():0,b?b->smflg():0,b?b->control():0,b&&b->iop_request_pending()?"true":"false");
    }else std::fputs("  \"sif_registers\": null,\n",f);
    if(const auto s=c.sif1_dma()){
        std::fprintf(f,"  \"sif1_dma\": {\"profile\": \"bounded_submission_lab\", \"bound\": %s, \"capacity\": %u, \"queued\": %u, \"next_id\": %u, \"last_completed\": %u, \"submissions\": %llu, \"completions\": %llu, \"submitted_bytes\": %llu, \"delivered_bytes\": %llu, \"status_queries\": %llu, \"batches\": [",
            s->attached(c)?"true":"false",Sif1Dma::capacity,s->queued(),s->next_id(),s->last_completed(),(unsigned long long)s->submissions(),(unsigned long long)s->completions(),(unsigned long long)s->submitted_bytes(),(unsigned long long)s->delivered_bytes(),(unsigned long long)s->status_queries());
        for(unsigned n=0;n<s->queued();++n){const auto b=s->summary(n);
            std::fprintf(f,"%s{\"id\": %u, \"logical_bytes\": %u, \"payload_bytes\": %u, \"hash\": \"%08x\", \"transfers\": [",n?",":"",b.id,b.logical_bytes,b.payload_bytes,b.hash);
            for(unsigned k=0;k<b.transfers;++k){const auto t=s->transfer(n,k);
                std::fprintf(f,"%s{\"source\": \"%08x\", \"destination\": \"%08x\", \"size\": %u, \"bytes\": %u, \"attributes\": \"%08x\"}",k?",":"",t->source,t->destination,t->size,t->bytes,t->attributes);
            }std::fputs("]}",f);
        }std::fputs("]},\n",f);
    }else std::fputs("  \"sif1_dma\": null,\n",f);
    if(d.dmac()->has_sif0()){
        std::fprintf(f,"  \"dmac_initialization\": {\"profile\": \"zero_reset_lab\", \"writes\": %llu},\n",(unsigned long long)d.dmac()->initialization_writes());
    }else std::fputs("  \"dmac_initialization\": null,\n",f);
    if(const auto s=c.sif0_dma()){
        const auto d=s->dmac();
        std::fprintf(f,"  \"sif0_dma\": {\"profile\": \"bounded_packet_lab\", \"chcr\": \"%08x\", \"madr\": \"%08x\", \"qwc\": %u, \"armed\": %s, \"reads\": %llu, \"writes\": %llu, \"starts\": %llu, \"stops\": %llu, \"packets\": %llu, \"tags\": %llu, \"qwords\": %llu, \"dmac_control\": \"%08x\", \"dmac_status\": \"%08x\", \"native_irq_routed\": %s},\n",
            s->chcr(),s->madr(),s->qwc(),s->armed()?"true":"false",(unsigned long long)s->reads(),(unsigned long long)s->writes(),(unsigned long long)s->starts(),(unsigned long long)s->stops(),(unsigned long long)s->packets(),(unsigned long long)s->tags(),(unsigned long long)s->qwords(),d?d->control():0,d?d->status():0,c.gif_dma()&&c.gif_dma()->dmac()==d&&d&&d->has_sif0()?"true":"false");
    }else std::fputs("  \"sif0_dma\": null,\n",f);
    if(const auto k=c.bootstrap()){
        u32 hash=2166136261u;
        for(u32 a=0x70000;a<0x90000;a+=4){u64 word=0;c.read(a,4,word);for(unsigned n=0;n<4;++n){hash^=u8(word>>(n*8));hash*=16777619u;}}
        std::fprintf(f,"  \"syscall_dispatch\": {\"updates\": %llu, \"calls\": %llu, \"returns\": %llu, \"depth\": %u, \"peak_depth\": %u, \"return_pc\": \"%08x\", \"work_begin\": \"00070000\", \"work_end\": \"00090000\", \"work_hash\": \"%08x\", \"handlers\": [",
            (unsigned long long)k->table_updates(),(unsigned long long)k->dispatches(),(unsigned long long)k->returns(),k->depth(),k->peak_depth(),BootstrapKernel::return_pc,hash);
        bool comma=false;for(unsigned id=0;id<BootstrapKernel::syscall_slots;++id)if(const u32 target=k->handler(id)){
            std::fprintf(f,"%s{\"id\": %u, \"address\": \"%08x\"}",comma?",":"",id,target);comma=true;
        }
        std::fputs("]},\n",f);
    }else std::fputs("  \"syscall_dispatch\": null,\n",f);
    if(const auto k=c.bootstrap()){
        std::fprintf(f,"  \"intc12_dispatch\": {\"handler\": \"%08x\", \"updates\": %llu, \"calls\": %llu, \"returns\": %llu, \"active\": %s, \"return_pc\": \"%08x\"},\n",
            k->intc12_handler(),(unsigned long long)k->interrupt_updates(),(unsigned long long)k->interrupts(),(unsigned long long)k->interrupt_returns(),k->timer3_active()?"true":"false",BootstrapKernel::interrupt_return_pc);
    }else std::fputs("  \"intc12_dispatch\": null,\n",f);
    if(const auto k=c.bootstrap()){
        std::fprintf(f,"  \"intc_dispatch\": {\"capacity\": %u, \"updates\": %llu, \"mask_changes\": %llu, \"irqs\": %llu, \"irq_returns\": %llu, \"callback_calls\": %llu, \"callback_returns\": %llu, \"active\": %s, \"cause\": \"%08x\", \"handlers\": [",
            BootstrapKernel::intc_slots,(unsigned long long)k->intc_updates(),(unsigned long long)k->intc_mask_changes(),(unsigned long long)k->list_interrupts(),(unsigned long long)k->list_returns(),(unsigned long long)k->list_callbacks(),(unsigned long long)k->list_callback_returns(),k->list_active()?"true":"false",k->list_active()?k->interrupt_cause():0xffffffffu);
        for(unsigned n=0;n<k->intc_size();++n){const auto h=k->intc_handler(k->intc_order()[n]);
            std::fprintf(f,"%s{\"id\": %u, \"cause\": %u, \"address\": \"%08x\", \"arg\": \"%08x\", \"gp\": \"%08x\"}",n?",":"",h->id,h->cause,h->address,h->arg,h->gp);
        }
        std::fputs("]},\n",f);
    }else std::fputs("  \"intc_dispatch\": null,\n",f);
    if(const auto k=c.bootstrap()){
        std::fprintf(f,"  \"dmac_dispatch\": {\"capacity\": %u, \"updates\": %llu, \"mask_changes\": %llu, \"irqs\": %llu, \"irq_returns\": %llu, \"callback_calls\": %llu, \"callback_returns\": %llu, \"active\": %s, \"channel\": \"%08x\", \"pending\": \"%08x\", \"handlers\": [",
            BootstrapKernel::dmac_slots,(unsigned long long)k->dmac_updates(),(unsigned long long)k->dmac_mask_changes(),(unsigned long long)k->dmac_interrupts(),(unsigned long long)k->dmac_returns(),(unsigned long long)k->dmac_callbacks(),(unsigned long long)k->dmac_callback_returns(),k->dmac_active()?"true":"false",k->dmac_active()?k->interrupt_cause():0xffffffffu,c.dmac_pending());
        for(unsigned n=0;n<k->dmac_size();++n){const auto h=k->dmac_handler(k->dmac_order()[n]);
            std::fprintf(f,"%s{\"id\": %u, \"channel\": %u, \"address\": \"%08x\", \"arg\": \"%08x\", \"gp\": \"%08x\"}",n?",":"",h->id,h->cause,h->address,h->arg,h->gp);
        }
        std::fputs("]},\n",f);
    }else std::fputs("  \"dmac_dispatch\": null,\n",f);
    if(const auto k=c.bootstrap()){
        std::fprintf(f,"  \"semaphores\": {\"capacity\": %u, \"updates\": %llu, \"queries\": %llu, \"records\": [",BootstrapKernel::semaphore_slots,(unsigned long long)k->semaphore_updates(),(unsigned long long)k->semaphore_queries());
        bool comma=false;for(const auto& s:k->semaphores())if(s.id){
            std::fprintf(f,"%s{\"id\": %u, \"count\": %u, \"maximum\": %u, \"initial\": %u, \"option\": \"%08x\"}",comma?",":"",s.id,s.count,s.maximum,s.initial,s.option);comma=true;
        }
        std::fputs("]},\n",f);
    }else std::fputs("  \"semaphores\": null,\n",f);
    if(const auto k=c.bootstrap()){
        std::fprintf(f,"  \"threads\": {\"capacity\": %u, \"current\": %u, \"switches\": %llu, \"blocks\": %llu, \"wakes\": %llu, \"blocked_stops\": %llu, \"records\": [",BootstrapKernel::thread_slots,k->current_thread(),(unsigned long long)k->context_switches(),(unsigned long long)k->thread_blocks(),(unsigned long long)k->thread_wakes(),(unsigned long long)k->blocked_stops());
        bool comma=false;for(const auto& t:k->threads())if(t.id){
            std::fprintf(f,"%s{\"id\": %u, \"state\": %u, \"entry\": \"%08x\", \"stack_base\": \"%08x\", \"stack_size\": %u, \"gp\": \"%08x\", \"initial_priority\": %u, \"priority\": %u, \"argument\": \"%08x\", \"wait_semaphore\": %u, \"runs\": %llu, \"blocks\": %llu, \"pc\": \"%08x\", \"sp\": \"%08x\"}",comma?",":"",t.id,u32(t.state),t.entry,t.stack_base,t.stack_size,t.gp,t.initial_priority,t.priority,t.argument,t.wait_semaphore,(unsigned long long)t.runs,(unsigned long long)t.blocks,t.id==k->current_thread()?c.pc:k->thread_saved_pc(t.id),t.id==k->current_thread()?c.GPR.r[29].UL[0]:k->thread_saved_sp(t.id));comma=true;
        }
        std::fputs("]},\n",f);
    }else std::fputs("  \"threads\": null,\n",f);
    std::fprintf(f,"  \"intc\": {\"status\": \"%08x\", \"mask\": \"%08x\"},\n",c.intc_status(),c.intc_mask());
    if(const auto t=c.timers()){
        std::fprintf(f,"  \"timers\": {\"clock\": \"%s\", \"ee_cycles\": %llu, \"reads\": %llu, \"writes\": %llu, \"irq_events\": %llu, \"counters\": [",
            c.bootstrap()&&c.bootstrap()->idle_timers()?"instruction_plus_idle_events_lab":"instruction_lab_1_ee_cycle",(unsigned long long)t->cycles(),(unsigned long long)t->reads(),(unsigned long long)t->writes(),(unsigned long long)t->irq_events());
        for(unsigned n=0;n<4;++n){const auto& r=t->counters()[n];std::fprintf(f,"{\"index\": %u, \"count\": %u, \"mode\": \"%08x\", \"target\": %u}%s",n,unsigned(r.count),unsigned(r.mode),unsigned(r.target),n==3?"":",");}
        std::fputs("]},\n",f);
    }else std::fputs("  \"timers\": null,\n",f);
    if(const auto k=c.bootstrap();k&&k->idle_timers()){
        std::fprintf(f,"  \"idle_clock\": {\"profile\": \"owned_timer_events_lab\", \"advances\": %llu, \"ee_cycles\": %llu},\n",(unsigned long long)k->idle_advances(),(unsigned long long)k->idle_cycles());
    }
    if(const auto t=c.tlb()){
        const auto& r=t->registers();
        std::fprintf(f,"  \"tlb_descriptors\": {\"profile\": \"indexed_storage_lab\", \"address_translation\": false, \"reads\": %llu, \"writes\": %llu, \"indexed_reads\": %llu, \"indexed_writes\": %llu, \"registers\": {\"index\": \"%08x\", \"mask\": \"%08x\", \"hi\": \"%08x\", \"lo0\": \"%08x\", \"lo1\": \"%08x\", \"wired\": \"%08x\"}, \"entries\": [",
            (unsigned long long)t->reads(),(unsigned long long)t->writes(),(unsigned long long)t->indexed_reads(),(unsigned long long)t->indexed_writes(),r.index,r.mask,r.hi,r.lo0,r.lo1,r.wired);
        for(unsigned n=0;n<t->entries().size();++n){const auto& e=t->entries()[n];std::fprintf(f,"{\"index\": %u, \"written\": %s, \"mask\": \"%08x\", \"hi\": \"%08x\", \"lo0\": \"%08x\", \"lo1\": \"%08x\"}%s",n,e.written?"true":"false",e.mask,e.hi,e.lo0,e.lo1,n+1==t->entries().size()?"":",");}
        std::fputs("]},\n",f);
    }
    if(const auto control=c.gs_control()){
        std::fprintf(f,"  \"gs_control\": {\"profile\": \"untimed_csr_imr_lab\", \"csr\": \"%08x\", \"imr\": \"%08x\", \"writes\": %llu, \"soft_resets\": %llu},\n",control->csr(),control->imr(),(unsigned long long)control->writes(),(unsigned long long)control->soft_resets());
    }
    if(const auto control=c.gs_control();control&&control->kernel_imr_enabled()){
        std::fprintf(f,"  \"gs_imr_syscalls\": {\"profile\": \"retained_imr_exchange_lab\", \"gets\": %llu, \"puts\": %llu},\n",(unsigned long long)control->imr_gets(),(unsigned long long)control->imr_puts());
    }
    if(const auto control=c.gs_control();control&&control->kernel_crt_enabled()){
        const auto& state=control->crt();
        std::fprintf(f,"  \"gs_crt\": {\"profile\": \"untimed_tv_pcrtc_lab\", \"configured\": %s, \"interlace\": %u, \"mode\": %u, \"field\": %u, \"component\": %u, \"sets\": %llu, \"mmio_writes\": %llu, \"registers\": [",state.configured?"true":"false",state.interlace,state.mode,state.field,state.component,(unsigned long long)control->crt_sets(),(unsigned long long)control->crt_writes());
        for(unsigned n=0;n<state.registers.size();++n)std::fprintf(f,"%s\"%016llx\"",n?",":"",(unsigned long long)state.registers[n]);
        std::fputs("]},\n",f);
    }
    if(const auto control=c.gs_control();control&&control->display_enabled()){
        std::fprintf(f,"  \"gs_display\": {\"profile\": \"untimed_display_registers_lab\", \"mmio_writes\": %llu, \"registers\": [",(unsigned long long)control->display_writes());
        const auto& registers=control->display().registers;
        for(unsigned n=0;n<registers.size();++n)std::fprintf(f,"%s\"%016llx\"",n?",":"",(unsigned long long)registers[n]);
        std::fputs("]},\n",f);
    }
    if(const auto memory=g.local_memory()){
        std::fprintf(f,"  \"gs_vram\": {\"profile\": \"shared_ct32_ct24_z32_lab\", \"bytes\": %u, \"hash\": \"%08x\", \"frame\": \"%016llx\", \"zbuf\": \"%016llx\", \"gif_qwords\": %llu, \"gif_writes\": %llu, \"depth_writes\": %llu},\n",GsVram32::byte_size,memory->checksum(),(unsigned long long)g.registers()[0x4c],(unsigned long long)g.registers()[0x4e],(unsigned long long)g.qwords(),(unsigned long long)g.writes(),(unsigned long long)g.depth_writes());
    }
    if(g.shared_uploads()){
        std::fprintf(f,"  \"gs_upload\": {\"profile\": \"host_to_shared_ct32_ct24_lab\", \"active\": %s, \"bp\": %u, \"bw\": %u, \"psm\": %u, \"remaining_pixels\": %u, \"partial_bytes\": %u, \"partial_rgb\": %u, \"image_qwords\": %llu, \"uploaded_pixels\": %llu, \"uploads\": %llu},\n",g.upload_active()?"true":"false",g.upload_bp(),g.upload_bw(),g.upload_psm(),g.upload_remaining(),g.upload_pending_bytes(),g.upload_pending_rgb(),(unsigned long long)g.image_qwords(),(unsigned long long)g.uploaded_pixels(),(unsigned long long)g.vram_uploads());
    }
    const char* name="unimplemented";
    switch(service){case 112:name="GsGetIMR";break;case 113:name="GsPutIMR";break;case u32(-112):name="iGsGetIMR";break;case u32(-113):name="iGsPutIMR";break;case 2:name="SetGsCrt";break;case 18:name="AddDmacHandler";break;case 19:name="RemoveDmacHandler";break;case 22:name="EnableDmac";break;case 23:name="DisableDmac";break;case u32(-28):name="iEnableDmac";break;case u32(-29):name="iDisableDmac";break;case 118:name="sceSifDmaStat";break;case u32(-118):name="isceSifDmaStat";break;case u32(-119):name="isceSifSetDma";break;case 119:name="sceSifSetDma";break;case 120:name="sceSifSetDChain";break;case u32(-120):name="isceSifSetDChain";break;case 16:name="AddIntcHandler2";break;case 17:name="RemoveIntcHandler";break;case 20:name="EnableIntc";break;case 21:name="DisableIntc";break;case 74:name="SetOsdConfigParam";break;case 75:name="GetOsdConfigParam";break;case 110:name="SetOsdConfigParam2";break;case 111:name="GetOsdConfigParam2";break;case 121:name="sceSifSetReg";break;case 122:name="sceSifGetReg";break;case 32:name="CreateThread";break;case 33:name="DeleteThread";break;case 34:name="StartThread";break;case 35:name="ExitThread";break;case 41:name="ChangeThreadPriority";break;case 43:name="RotateThreadReadyQueue";break;case u32(-47):name="iGetThreadId";break;case 64:name="CreateSema";break;case 65:name="DeleteSema";break;case 66:name="SignalSema";break;case 68:name="WaitSema";break;case 69:name="PollSema";break;case 71:name="ReferSemaStatus";break;case u32(-67):name="iSignalSema";break;case u32(-70):name="iPollSema";break;case u32(-72):name="iReferSemaStatus";break;case u32(-73):name="iDeleteSema";break;case 60:name="SetupThread";break;case 61:name="SetupHeap";break;case 62:name="EndOfHeap";break;case 47:name="GetThreadId";break;case 100:name="FlushCache";break;case 116:name="SetSyscall";break;case 127:name="GetMemorySize";break;}
    if(syscall)std::fprintf(f,"  \"syscall\": {\"id\": %u, \"name\": \"%s\"},\n",service,name);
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

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/gs_control.hpp"
#include "vitasx2/gif.hpp"
#include "vitasx2/gif_dma.hpp"
#include "vitasx2/ee_timers.hpp"
#include <cstdio>
#include <vector>
using namespace vitasx2;
namespace {
constexpr u32 entry=0x100000;
std::vector<u64> state(const Cpu& c){
    std::vector<u64> out;
    for(const auto& r:c.GPR.r){out.push_back(r.UD[0]);out.push_back(r.UD[1]);}
    for(u64 v:{u64(c.pc),u64(c.next_pc),c.instructions,c.exception_count,u64(c.cp0.status),u64(c.cp0.cause),u64(c.cp0.epc),u64(c.delay_slot),u64(c.stop)})out.push_back(v);
    if(const auto g=c.gs_control()){out.push_back(g->csr());out.push_back(g->imr());out.push_back(g->writes());out.push_back(g->soft_resets());}
    if(const auto t=c.timers())out.push_back(t->cycles());
    return out;
}
}
int main(){
    Cpu c;if(!c.ready())return 2;
    unsigned passed=0,total=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s GS CONTROL %02u %s\n",ok?"PASS":"FAIL",total,label);};
    auto control=std::make_shared<GsControl>();
    auto program=[&](const std::vector<u32>& words,bool attach=true){
        c.reset(entry);control->reset();if(attach)c.attach_gs_control(control);
        for(unsigned n=0;n<words.size();++n)c.write(entry+n*4,4,words[n]);
        c.GPR.r[8].UD[0]=GsControl::csr_address;c.GPR.r[9].UD[0]=0x200;
        c.GPR.r[9].UD[1]=0xabcdef0123456789ULL;
    };
    u64 value=~u64(0);
    check("Raw CPU has no CSR/IMR mapping",!c.mapped(GsControl::csr_address,8)&&!c.write(GsControl::csr_address,8,0x200)&&!c.read(GsControl::csr_address,8,value)&&value==~u64(0));
    c.attach_gs_control(control);
    check("Initial empty FIFO identity and all masks match selected PCSX2 profile",control->csr()==0x551b4000&&control->imr()==0x7f00&&!control->writes()&&!control->soft_resets());
    bool ok=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(u32 reg:{GsControl::csr_address,GsControl::imr_address})for(unsigned bytes:{4u,8u}){
        value=~u64(0);ok &= c.mapped(reg|alias,bytes)&&c.writable_mapped(reg|alias,bytes)&&c.read(reg|alias,bytes,value)&&value==0x551b4000;
    }
    check("Selected widths and KSEG aliases read CSR including IMR mirror",ok&&!control->writes());
    ok=true;
    for(u32 bits=0;bits<65536;++bits){
        ok &= c.write(GsControl::imr_address,8,0xdeadbeef00000000ULL|bits)&&control->imr()==((bits&0x1f00)|0x6000);
        value=0;ok &= c.read(GsControl::imr_address,8,value)&&value==0x551b4000;
    }
    check("All 65536 masks discard reserved/high bits and force bits13/14",ok&&control->writes()==65536&&!control->soft_resets());
    ok=true;
    for(u32 alias:{0u,0x80000000u,0xa0000000u})for(unsigned bytes:{4u,8u}){
        c.write(GsControl::imr_address,4,0);
        ok &= c.write(GsControl::csr_address|alias,bytes,0x200)&&control->imr()==0x7f00&&control->csr()==0x551b4000;
    }
    check("RESET through every selected width/alias restores IMR and self-clears",ok&&control->soft_resets()==6);
    ok=true;control->reset();c.write(GsControl::imr_address,4,0x500);
    for(u32 command=0;command<65536;++command)if(!(command&0x200))ok &= c.write(GsControl::csr_address,8,0xffffffff00000000ULL|command)&&control->imr()==0x6500&&control->csr()==0x551b4000;
    check("Other CSR bits do not fabricate events or retain commands",ok&&!control->soft_resets());
    ok=true;const auto before=state(c);
    for(u32 address:{0x12000000u,0x12000ff0u,0x12001004u,0x12001008u,0x12001014u,0x12001018u,0x12001020u,0x12001080u,0x12002000u,0x32001000u,0xd2001000u,0xffffffffu})for(unsigned bytes:{0u,1u,2u,3u,4u,8u,16u}){
        value=0x12345678;ok &= !c.mapped(address,bytes)&&!c.writable_mapped(address,bytes)&&!c.read(address,bytes,value)&&value==0x12345678&&!c.write(address,bytes,0x200);
    }
    for(u32 reg:{GsControl::csr_address,GsControl::imr_address})for(unsigned bytes:{0u,1u,2u,3u,5u,7u,16u}){
        value=0x12345678;ok &= !c.mapped(reg,bytes)&&!c.writable_mapped(reg,bytes)&&!c.read(reg,bytes,value)&&value==0x12345678&&!c.write(reg,bytes,0x200);
    }
    check("Unselected addresses, widths and lanes reject atomically",ok&&state(c)==before);
    for(u32 store:{0xad090000u,0xfd090000u}){
        program({store,0x8d0a0010,0xdd0b0000,13});c.GPR.r[10].UD[1]=99;c.GPR.r[11].UD[1]=100;c.run(10);
        check(store==0xad090000?"Decoded SW/LW/LD preserve upper GPR lanes":"Decoded SD/LW/LD preserve upper GPR lanes",c.stop==Stop::Break&&c.instructions==4&&!c.exception_count&&control->writes()==1&&control->soft_resets()==1&&c.GPR.r[10].UD[0]==0x551b4000&&c.GPR.r[11].UD[0]==0x551b4000&&c.GPR.r[10].UD[1]==99&&c.GPR.r[11].UD[1]==100);
    }
    program({0x0c040004,0xfd090000,13,0,0x03e00008,0});c.run(10);
    check("JAL commits RESET in delay slot and executes target/JR naturally",c.stop==Stop::Break&&c.instructions==5&&c.GPR.r[31].UD[0]==entry+8&&control->soft_resets()==1&&!c.exception_count);
    program({0x54000001,0xfd090000,13});c.run(10);
    check("Annulled likely slot issues no RESET",c.stop==Stop::Break&&c.instructions==2&&!control->writes());
    program({0xfd090000,13},false);c.run(4);
    check("Raw decoded SD retains previous device-access stop",c.stop==Stop::AddressError&&c.fault_pc==entry&&c.fault_address==GsControl::csr_address&&c.instructions==1&&!c.exception_count&&!control->writes());
    ok=true;
    for(u32 op:{0xb9090000u,0xa9090000u,0xa9090001u,0xb5090000u,0xb1090000u,0x7d090000u,0x790a0000u}){
        program({op,13});c.run(4);ok &= c.stop==Stop::AddressError&&c.instructions==1&&!control->writes()&&!control->soft_resets()&&!c.exception_count;
    }
    check("Merge and quadword commands reject before side effects",ok);
    ok=true;
    for(u32 op:{0xfd090001u,0xad090002u,0xdd0a0004u}){
        program({0x10000001,op,13});c.run(5);ok &= c.stop==Stop::AddressError&&c.exception_count==1&&c.cp0.epc==entry&&(c.cp0.cause&0x80000000u)&&!control->writes();
    }
    check("Misaligned slot faults retain native EPC/BD without GS writes",ok);
    auto g=std::make_shared<GifGs>();auto dma=std::make_shared<GifDma>();c.attach_gif(g);c.attach_gif_dma(dma);
    auto ad=[&](unsigned reg,u64 data){return g->push((u64(1)<<60)|0x8001,0xe)&&g->push(data,reg);};
    ok=ad(0x47,0x30000)&&ad(0x4e,2)&&ad(1,0x80abcdef)&&ad(5,u64(32)|(u64(48)<<16)|(u64(123)<<32));
    ok &= ad(0x50,(u64(128)<<32)|(u64(1)<<48))&&ad(0x51,0)&&ad(0x52,1|(u64(1)<<32))&&ad(0x53,0);
    ok &= g->push((u64(2)<<58)|0x8001,0)&&g->push(0x12345678,0);
    ok &= ad(0,6)&&ad(5,0)&&g->vertex_pending();
    ok &= g->push((u64(1)<<60)|0x8002,0xe)&&g->push(0x80abcdef,1);
    ok &= g->packet_open()&&g->remaining()==1&&g->pixels()[3*64+2]==0x80abcdef&&g->depth()[3*64+2]==123&&g->texture()[0]==0x12345678;
    const auto pixels=g->pixels(),depth=g->depth(),texture=g->texture();
    const auto counts=std::vector<u64>{g->qwords(),g->tags(),g->packets(),g->writes(),g->vertices(),g->primitives(),g->pixel_writes(),g->depth_writes(),g->uploaded_pixels(),g->texture_uploads()};
    program({0xfd090000,13});c.write(GifDma::madr_address,4,0x200000);c.write(GifDma::qwc_address,4,7);c.write(GifDma::ctrl_address,4,1);c.run(5);GifGs fresh;
    check("RESET clears packet/vertices and restores lab render defaults",ok&&c.stop==Stop::Break&&!g->packet_open()&&!g->vertex_pending()&&!g->upload_active()&&!g->remaining()&&g->registers()==fresh.registers());
    check("RESET preserves every target word and cumulative counters",g->pixels()==pixels&&g->depth()==depth&&g->texture()==texture&&counts==std::vector<u64>{g->qwords(),g->tags(),g->packets(),g->writes(),g->vertices(),g->primitives(),g->pixel_writes(),g->depth_writes(),g->uploaded_pixels(),g->texture_uploads()});
    check("RESET preserves DMA addresses/control and pending work",dma->madr()==0x200000&&dma->qwc()==7&&dma->control()==1&&!dma->transfers());
    ok=g->push((u64(1)<<60)|0x8002,0xe)&&g->push(0xaabbccdd,1);
    const auto old_regs=g->registers();const auto old_qwords=g->qwords();
    ok &= c.write(GsControl::csr_address,4,0x11f)&&c.write(GsControl::imr_address,8,0);
    check("Acknowledgement, FLUSH and masks preserve partial GIF packet",ok&&g->packet_open()&&g->remaining()==1&&g->qwords()==old_qwords&&g->registers()==old_regs&&g->pixels()==pixels&&g->texture()==texture);
    g->reset();
    ok=ad(0x50,(u64(128)<<32)|(u64(1)<<48)|(u64(1)<<56))&&ad(0x51,0)&&ad(0x52,6|(u64(1)<<32))&&ad(0x53,0);
    ok &= g->push((u64(2)<<58)|0x8002,0)&&g->push(0x0807060504030201ULL,0x100f0e0d0c0b0a09ULL);
    ok &= g->upload_active()&&g->upload_pending_bytes()==1&&g->uploaded_pixels()==5&&g->remaining()==1;
    const auto prefix=g->texture();const auto image_count=g->image_qwords();const auto qwords=g->qwords();
    ok &= !c.write(GsControl::csr_address+4,4,0x200)&&g->upload_pending_bytes()==1&&g->remaining()==1;
    ok &= c.write(GsControl::csr_address,8,0x200);
    check("Soft reset cancels partial IMAGE24 bytes but preserves committed texels",ok&&!g->upload_active()&&!g->upload_pending_bytes()&&!g->upload_pending_rgb()&&!g->remaining()&&!g->packet_open()&&g->texture()==prefix&&g->uploaded_pixels()==5&&g->image_qwords()==image_count&&g->qwords()==qwords);
    c.attach_gif({});c.attach_gif_dma({});c.write(GsControl::imr_address,4,0);const auto saved=control->writes();c.reset();
    check("CPU reset detaches bank without mutating external device",!c.gs_control()&&!c.mapped(GsControl::csr_address,8)&&control->writes()==saved&&control->imr()==0x6000);
    auto execute=[&](u64 chunk,bool step,bool timed){
        program({0xad090010,0x0c040005,0xfd090000,0x8d0a0010,13,0x03e00008,0});
        if(timed)c.attach_timers(std::make_shared<EeTimers>());
        c.write(Cpu::intc_mask_address,4,1);c.cp0.status=0x10401;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(chunk);
        return state(c);
    };
    ok=true;
    for(bool timed:{false,true}){
        const auto expected=execute(100,false,timed);ok &= c.stop==Stop::Break&&!c.exception_count&&!c.intc_status()&&c.instructions==7&&control->writes()==2&&control->soft_resets()==1&&control->imr()==0x7f00;
        for(u64 chunk:{1u,2u,3u,4u,7u})ok &= execute(chunk,false,timed)==expected;
        ok &= execute(1,true,timed)==expected;
    }
    check("Step, timed/fast runs and split budgets agree without GS IRQs",ok);
    control->reset();check("Explicit device reset restores masks and counters",control->imr()==0x7f00&&!control->writes()&&!control->soft_resets());
    std::printf("GS CONTROL %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include "vitasx2/gs_present.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
bool ppm(const std::vector<u32>& pixels,u32 width,u32 height,const char* path){FILE* f=std::fopen(path,"wb");if(!f)return false;bool ok=std::fprintf(f,"P6\n%u %u\n255\n",width,height)>0;for(u32 p:pixels){const u8 rgb[]={u8(p),u8(p>>8),u8(p>>16)};ok &= std::fwrite(rgb,1,3,f)==3;}return std::fclose(f)==0&&ok;}
std::vector<u64> state(const Cpu& c,const SdkSession& s){std::vector<u64> v{c.instructions,u64(c.pc),u64(c.next_pc),u64(c.stop),c.exception_count,s.replies(),s.graphics().kernel()->handled_calls(),s.graphics().kernel()->dmac_returns(),s.graphics().gs()->vram_uploads(),s.graphics().gs()->qwords(),s.graphics().gs()->uploaded_pixels(),s.graphics().dma()->transfers(),s.graphics().dma()->qwords(),c.timers()->cycles()};for(const auto& r:c.GPR.r){v.push_back(r.UD[0]);v.push_back(r.UD[1]);}return v;}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    Cpu c;std::vector<u32> reference_memory;std::vector<u64> reference_state;std::string error;unsigned passed=0,total=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SDK PRESENT %02u %s\n",ok?"PASS":"FAIL",total,label);};
    {SdkSession empty(c);auto stop=c.stop;check("Unloaded session rejects without touching CPU",empty.run(1,error)==stop&&!error.empty()&&!empty.loaded());}
    for(u64 budget:{4096u,1u,7u}){
        SdkSession session(c);if(!session.load_file(argv[1],error)){std::printf("LOAD FAIL %s\n",error.c_str());return 1;}
        const auto initial=state(c,session);session.run(0,error);check("Zero budget preserves loaded CPUs and transport",state(c,session)==initial&&error.empty());
        for(u64 attempts=0;attempts<1000000;attempts+=budget){auto stop=session.run(budget,error);if(!error.empty())break;if(stop!=Stop::Running&&stop!=Stop::Budget)break;}
        const auto& g=*session.graphics().gs();const auto& dma=*session.graphics().dma();const auto final=state(c,session);
        check("Generic queue-driven session reaches the original complete SDK frame",error.empty()&&c.stop==Stop::Blocked&&c.pc==0x1058b8&&c.instructions==113201&&!c.exception_count&&session.replies()==5&&g.vram_uploads()==94&&dma.transfers()==189&&dma.qwords()==2083&&g.local_memory()->checksum()==0xb91cc705);
        if(!error.empty()){std::printf("RUN FAIL %s\n",error.c_str());return 1;}
        session.run(100,error);check("Parked run remains stable without fabricated time or wakeup",state(c,session)==final&&error.empty());
        auto control=session.control();const auto memory=g.local_memory()->words();const auto registers=g.registers();
        check("Rejected reload preserves the active SDK scene and CPU",!session.load_file("",error)&&state(c,session)==final&&session.control()==control&&session.graphics().gs()->local_memory()->words()==memory);
        if(reference_memory.empty()){reference_memory=memory;reference_state=final;}else check("Budget partitions preserve every VRAM word and CPU/register/transport count",memory==reference_memory&&final==reference_state);
        if(budget!=4096)continue;
        check("Display capture reads the original framebuffer through DISPFB/DISPLAY",write_display_ppm(g,*control,argv[2],error));
        std::vector<u32> screen(960*544,0xff203040);check("Vita viewport renders through the same portable function",present_display(g,*control,{screen.data(),screen.size(),960,544,960},{0,112,960,336},error));
        bool ok=g.registers()==registers&&g.local_memory()->words()==memory;
        for(u32 y=0;y<544;++y)for(u32 x=0;x<960;++x){const u32 expected=y>=112&&y<448?0xff000000|(g.frame_pixel(x*640/960,(y-112)*224/336)&0xffffff):0xff203040;ok &= screen[y*960+x]==expected;}
        check("Every scaled destination pixel/letterbox and complete GS state matches",ok);
        std::string output=argv[2];const auto slash=output.find_last_of("/\\");const auto dir=slash==std::string::npos?std::string():output.substr(0,slash+1);
        if(!ppm(screen,960,544,(dir+"sdk-viewport.ppm").c_str()))return 1;
        FILE* report=std::fopen((dir+"sdk-session.json").c_str(),"wb");if(!report)return 1;
        std::fprintf(report,"{\n  \"success\": true,\n  \"profile\": \"queue_driven_empty_rom_sdk_lab\",\n  \"instructions\": %llu,\n  \"pc\": \"%08x\",\n  \"replies\": %llu,\n  \"uploads\": %llu,\n  \"dma_transfers\": %llu,\n  \"dma_qwords\": %llu,\n  \"vram_hash\": \"%08x\",\n  \"view\": [640,224],\n  \"viewport\": [0,112,960,336],\n  \"physical_test\": \"pending\"\n}\n",(unsigned long long)c.instructions,c.pc,(unsigned long long)session.replies(),(unsigned long long)g.vram_uploads(),(unsigned long long)dma.transfers(),(unsigned long long)dma.qwords(),g.local_memory()->checksum());
        if(std::fclose(report))return 1;
    }
    check("Session teardown detaches the selected GS control",!c.gs_control());
    std::printf("SDK PRESENT %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

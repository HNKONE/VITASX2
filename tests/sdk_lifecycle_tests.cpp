// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include "vitasx2/gs_present.hpp"
#include <algorithm>
#include <cstdio>
using namespace vitasx2;
namespace {
bool ppm(const std::vector<u32>& pixels,const char* path){
    FILE* f=std::fopen(path,"wb");if(!f)return false;
    bool ok=std::fprintf(f,"P6\n960 544\n255\n")>0;
    for(u32 p:pixels){const u8 rgb[]={u8(p),u8(p>>8),u8(p>>16)};ok &= std::fwrite(rgb,1,3,f)==3;}
    return std::fclose(f)==0&&ok;
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    Cpu c;std::string error;unsigned total=0,passed=0;
    auto check=[&](const char* label,bool ok){++total;passed+=ok;std::printf("%s SDK LIFECYCLE %02u %s\n",ok?"PASS":"FAIL",total,label);};
    std::vector<u32> reference;
    // The same explicit policy, 2048-attempt chunks and total cap as Vita.
    for(unsigned replay=0;replay<2;++replay){
        SdkSession s(c,SdkSession::Clock::IdleEvents,SdkSession::Tlb::Descriptors,SdkSession::Exit::Process);
        if(!s.load_file(argv[1],error))return 1;
        if(!replay){
            s.run(2048,error);c.stop=Stop::Cancelled;
            const auto count=c.instructions,ticks=c.timers()->cycles();s.run(2048,error);
            check("Cancellation stays terminal without manufacturing completion",error.empty()&&c.stop==Stop::Cancelled&&c.instructions==count&&c.timers()->cycles()==ticks&&!s.graphics().kernel()->process_exit().complete);
            check("Reload after cancellation creates a fresh process",s.load_file(argv[1],error)&&!c.instructions&&c.stop==Stop::Running);
        }
        u64 remaining=4000000;
        while(remaining){const u64 chunk=std::min<u64>(2048,remaining);const auto stop=s.run(chunk,error);remaining-=chunk;if(!error.empty()||(stop!=Stop::Running&&stop!=Stop::Budget))break;}
        const auto k=s.graphics().kernel();const auto& e=k->process_exit();const auto& g=*s.graphics().gs();
        check("Device-sized chunks finish both sleeps and genuine KExit(0) within cap",error.empty()&&remaining&&c.stop==Stop::Exited&&e.complete&&!e.code&&e.pc==0x1078d4&&e.instructions==2614043&&c.instructions==e.instructions&&!c.exception_count&&k->thread_wakes()==2&&c.tlb()->indexed_writes()==48);
        check("Completed process retains the second frame and retires its resources",!k->root().active&&!k->heap().active&&!k->current_thread()&&e.threads==2&&e.semaphores==10&&e.handlers==14&&s.replies()==5&&g.vram_uploads()==3394&&g.local_memory()->checksum()==0xa0a1acbc);
        GsDisplayView view;check("Terminal frame still decodes the original SDK display",decode_display(g,*s.control(),view,error)&&view.circuit==2&&view.width==640&&view.height==224);
        const auto memory=g.local_memory()->words();const auto registers=g.registers();
        if(!replay)reference=memory;else check("Rerun after teardown reproduces every VRAM word",reference==memory);
        // Use a padded real-device-shaped surface; compare each pixel and canary.
        constexpr u32 pitch=1024;std::vector<u32> screen(pitch*544,0xff203040);
        check("Completed frame presents through the Vita viewport",present_display(g,*s.control(),{screen.data(),screen.size(),960,544,pitch},{0,112,960,336},error));
        bool pixels=true;const auto snapshot=c.instructions,cycles=c.timers()->cycles();
        for(u32 y=0;y<544;++y)for(u32 x=0;x<pitch;++x){const u32 expected=x<960&&y>=112&&y<448?0xff000000|(g.local_memory()->read(view.bp,view.bw,view.x+x*640/960,view.y+(y-112)*224/336)&0xffffff):0xff203040;pixels &= screen[y*pitch+x]==expected;}
        check("All scaled pixels, pitch padding, letterbox and GS state remain exact",pixels&&memory==g.local_memory()->words()&&registers==g.registers());
        for(u64 budget:{0u,1u,2048u})s.run(budget,error);
        check("Final display survives repeated terminal runs without more time",error.empty()&&c.stop==Stop::Exited&&c.instructions==snapshot&&c.timers()->cycles()==cycles&&memory==g.local_memory()->words());
        if(!replay){
            const std::string prefix=argv[2];std::vector<u32> packed;packed.reserve(960*544);for(u32 y=0;y<544;++y)packed.insert(packed.end(),screen.begin()+y*pitch,screen.begin()+y*pitch+960);
            if(!ppm(packed,(prefix+"-viewport.ppm").c_str())||!write_display_ppm(g,*s.control(),(prefix+"-display.ppm").c_str(),error))return 1;
            FILE* f=std::fopen((prefix+".vram.bin").c_str(),"wb");if(!f)return 1;bool ok=true;for(u32 p:memory){const u8 b[]={u8(p),u8(p>>8),u8(p>>16),u8(p>>24)};ok &= std::fwrite(b,1,4,f)==4;}if(std::fclose(f)||!ok)return 1;
            f=std::fopen((prefix+".json").c_str(),"wb");if(!f)return 1;
            std::fprintf(f,"{\"success\":true,\"profile\":\"vita_sdk_lifecycle\",\"instructions\":%llu,\"exit_code\":%u,\"exit_pc\":\"%08x\",\"wakes\":%llu,\"tlb_writes\":%llu,\"uploads\":%llu,\"vram_hash\":\"%08x\",\"viewport\":[0,112,960,336],\"physical_test\":\"pending\"}\n",(unsigned long long)c.instructions,e.code,e.pc,(unsigned long long)k->thread_wakes(),(unsigned long long)c.tlb()->indexed_writes(),(unsigned long long)g.vram_uploads(),g.local_memory()->checksum());
            if(std::fclose(f))return 1;
        }
    }
    check("Teardown releases the display and descriptor attachments",!c.gs_control()&&!c.tlb());
    std::printf("SDK LIFECYCLE %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

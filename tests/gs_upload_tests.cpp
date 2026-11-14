// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/graphics_elf.hpp"
#include "vitasx2/gs_control.hpp"
#include <cstdio>
using namespace vitasx2;
namespace {
bool ad(GifGs& g,u64 value,u32 reg){return g.push(0x1000000000008001ULL,0xe)&&g.push(value,reg);}
bool begin(GifGs& g,u32 bp,u32 bw,u32 psm,u32 x,u32 y,u32 w,u32 h){return ad(g,(u64(bp)<<32)|(u64(bw)<<48)|(u64(psm)<<56),0x50)&&ad(g,(u64(x)<<32)|(u64(y)<<48),0x51)&&ad(g,w|(u64(h)<<32),0x52)&&ad(g,0,0x53);}
bool image(GifGs& g,const std::vector<u8>& bytes){
    const unsigned count=unsigned((bytes.size()+15)/16);if(!g.push((u64(2)<<58)|0x8000|count,0))return false;
    for(unsigned q=0;q<count;++q){u64 lo=0,hi=0;for(unsigned n=0;n<16;++n){const unsigned at=q*16+n;const u64 b=at<bytes.size()?bytes[at]:0xcd;if(n<8)lo|=b<<(n*8);else hi|=b<<((n-8)*8);}if(!g.push(lo,hi))return false;}return true;
}
std::vector<u8> bytes(const std::vector<u32>& pixels,unsigned bpp){std::vector<u8> out;for(u32 p:pixels)for(unsigned n=0;n<bpp;++n)out.push_back(u8(p>>(n*8)));return out;}
std::vector<u64> state(const GifGs& g){
    std::vector<u64> v(g.registers().begin(),g.registers().end());for(u64 x:{g.qwords(),g.tags(),g.packets(),g.writes(),g.pixel_writes(),g.depth_writes(),g.image_qwords(),g.uploaded_pixels(),g.vram_uploads(),g.texture_uploads(),u64(g.upload_active()),u64(g.upload_remaining()),u64(g.upload_pending_bytes()),u64(g.upload_pending_rgb()),u64(g.remaining()),u64(g.packet_open()),u64(g.upload_bp()),u64(g.upload_bw()),u64(g.upload_psm())})v.push_back(x);return v;
}
}
int main(){
    unsigned passed=0,total=0;auto check=[&](const char* name,bool ok){++total;passed+=ok;std::printf("%s GS UPLOAD %02u %s\n",ok?"PASS":"FAIL",total,name);};
    GifGs g(GifGs::Profile::SharedUpload32);bool ok=g.shared_vram()&&g.shared_uploads()&&!g.upload_active()&&!g.vram_uploads();
    for(auto profile:{GifGs::Profile::Lab64,GifGs::Profile::Shared32}){GifGs old(profile);old.push(0x1000000000008001ULL,0xe);ok &= !old.push(u64(10)<<48,0x50)&&!old.shared_uploads();}
    check("Explicit selection inherits VRAM and preserves earlier upload-register stops",ok);
    std::vector<u32> pixels;for(u32 n=0;n<15;++n)pixels.push_back(0x80010203+n*0x10203);
    ok=begin(g,1,10,0,7,7,5,3)&&image(g,bytes(pixels,4));std::vector<u32> expected(GsVram32::word_count);
    for(unsigned n=0;n<15;++n)expected[GsVram32::address(1,10,7+n%5,7+n/5)]=pixels[n];
    check("32-bit byte order, arbitrary block base/stride and cross-row qwords match exact memory",ok&&g.local_memory()->words()==expected&&g.uploaded_pixels()==15&&g.image_qwords()==4&&g.vram_uploads()==1&&!g.texture_uploads()&&!g.pixel_writes()&&!g.depth_writes()&&!g.upload_active());
    g.reset();ok=begin(g,16383,63,0,7,31,5,3)&&image(g,bytes(pixels,4));expected.assign(GsVram32::word_count,0);
    for(unsigned n=0;n<15;++n)expected[GsVram32::address(16383,63,7+n%5,31+n/5)]=pixels[n];
    check("Uploads wrap physical 4 MiB across pages without writing final-qword padding",ok&&g.local_memory()->words()==expected&&g.uploaded_pixels()==15);
    g.reset();std::vector<u32> seed(9,0xab123456),rgb;for(u32 n=0;n<9;++n)rgb.push_back(0x654321+n*0x10001);
    ok=begin(g,0,10,0,100,80,3,3)&&image(g,bytes(seed,4))&&begin(g,0,10,1,100,80,3,3);
    auto packed=bytes(rgb,3);std::vector<u8> first(packed.begin(),packed.begin()+16),second(packed.begin()+16,packed.end());ok &= image(g,first);
    check("24-bit RGB packing retains a partial pixel across IMAGE tags",ok&&g.upload_active()&&g.upload_pending_bytes()==1&&g.upload_remaining()==4&&g.uploaded_pixels()==14&&g.vram_uploads()==1);
    ok=image(g,second);expected.assign(GsVram32::word_count,0);for(unsigned n=0;n<9;++n)expected[GsVram32::address(0,10,100+n%3,80+n/3)]=0xab000000|rgb[n];
    check("24-bit completion preserves alpha and discards only final padding",ok&&g.local_memory()->words()==expected&&!g.upload_pending_bytes()&&!g.upload_active()&&g.uploaded_pixels()==18&&g.vram_uploads()==2);
    g.reset();ad(g,0,0x4e);ad(g,(u64(0xffffffff)<<32)|0x10000,0x4c);ad(g,0,0x40);ad(g,0,0x47);
    ok=begin(g,0,1,0,32,16,1,1)&&image(g,bytes({0xdeadbeef},4));
    check("Upload bypasses fragment mask/scissor/tests and is visible through color/Z aliases",ok&&g.frame_pixel(32,16)==0xdeadbeef&&g.depth_pixel(0,0)==0xdeadbeef&&!g.pixel_writes()&&!g.depth_writes());
    g.reset();begin(g,0,10,0,0,0,8,8);const auto saved=state(g);const auto memory=g.local_memory()->words();ok=true;
    for(auto pair:std::vector<std::pair<u32,u64>>{{0x50,u64(1)<<48},{0x51,0},{0x52,8|(u64(8)<<32)},{0x53,0}}){GifGs t=g;const auto before=t.registers();t.push(0x1000000000008001ULL,0xe);ok &= !t.push(pair.second,pair.first)&&t.registers()==before&&t.local_memory()->words()==memory&&t.upload_remaining()==64;}
    check("Busy configuration rejects before changing the latched transfer or committed prefix",ok&&state(g)==saved);
    ok=true;for(auto pair:std::vector<std::pair<u32,u64>>{{0x50,0},{0x50,(u64(1)<<48)|1},{0x50,(u64(1)<<48)|(u64(2)<<56)},{0x50,(u64(1)<<48)|(u64(1)<<46)},{0x51,1},{0x51,u64(1)<<59},{0x52,0},{0x52,2049|(u64(1)<<32)},{0x53,1},{0x53,2},{0,0x110}}){GifGs t(GifGs::Profile::SharedUpload32);const auto before=t.registers();t.push(0x1000000000008001ULL,0xe);ok &= !t.push(pair.second,pair.first)&&t.registers()==before&&!t.upload_active()&&!t.uploaded_pixels();}
    check("Unselected directions, source fields, formats, dimensions and texturing reject",ok);
    ok=true;for(bool axis:{false,true}){GifGs t(GifGs::Profile::SharedUpload32);ad(t,u64(10)<<48,0x50);ad(t,u64(2047)<<(axis?48:32),0x51);ad(t,2|(u64(2)<<32),0x52);const auto before=t.registers();t.push(0x1000000000008001ULL,0xe);ok &= !t.push(0,0x53)&&t.registers()==before&&!t.upload_active()&&!t.upload_bp()&&!t.upload_bw();}
    check("Rectangles crossing coordinate 2048 reject transactionally at TRXDIR",ok);
    g.reset();begin(g,0,1,0,2047,2047,1,1);ok=image(g,bytes({0x11223344},4));
    check("Last coordinate and a one-pixel padded qword complete within bounds",ok&&g.local_memory()->read(0,1,2047,2047)==0x11223344&&g.uploaded_pixels()==1);
    g.reset();begin(g,0,10,0,0,0,1,1);const auto before_header=state(g);ok=true;
    for(auto q:std::vector<std::pair<u64,u64>>{{(u64(2)<<58)|0x8002,0},{(u64(2)<<58)|0x8001,1},{(u64(2)<<58)|0x10001,0},{(u64(3)<<58)|0x8001,0}}){GifGs t=g;ok &= !t.push(q.first,q.second)&&state(t)==before_header&&t.local_memory()->words()==g.local_memory()->words();}
    check("Oversized/malformed IMAGE headers reject with no cursor or parser effects",ok);
    g.reset();begin(g,0,10,1,0,0,3,3);image(g,first);const auto prefix=g.local_memory()->words();const auto count=g.uploaded_pixels();ok=ad(g,3,0x53)&&!g.upload_active()&&!g.upload_pending_bytes()&&!g.vram_uploads()&&g.local_memory()->words()==prefix;
    ok &= begin(g,0,10,0,20,20,1,1)&&image(g,bytes({0x87654321},4))&&g.uploaded_pixels()==count+1&&g.vram_uploads()==1;
    check("Cancel retains completed pixels and clears partial bytes before a fresh upload",ok);
    auto held=g.local_memory()->words();const auto completed=g.vram_uploads();g.soft_reset();ok=g.local_memory()->words()==held&&g.vram_uploads()==completed&&!g.upload_active()&&!g.upload_bp()&&!g.upload_bw();g.reset();for(u32 w:g.local_memory()->words())ok &= w==0;
    check("Soft reset preserves uploaded memory/counters; full reset clears all",ok&&!g.vram_uploads()&&!g.uploaded_pixels());
    Cpu c;auto target=std::make_shared<GifGs>(GifGs::Profile::SharedUpload32);c.attach_gif(target);auto dma=std::make_shared<GifDma>();c.attach_gif_dma(dma);dma->write(GifDma::ctrl_address,4,1,c);
    begin(*target,0,10,0,0,0,1,1);const auto before_dma=*target;
    auto send=[&](const std::vector<std::pair<u64,u64>>& q){for(unsigned n=0;n<q.size();++n){c.write(0x300000+n*16,8,q[n].first);c.write(0x300000+n*16+8,8,q[n].second);}dma->write(GifDma::madr_address,4,0x300000,c);dma->write(GifDma::qwc_address,4,u32(q.size()),c);return dma->write(GifDma::chcr_address,4,0x101,c);};
    const std::vector<std::pair<u64,u64>> malformed{{(u64(2)<<58)|0x8001,0},{0xabcdef01,0},{0x1000000000008001ULL,0xe},{1,0x45}};
    check("Late DMA failure rolls back upload memory, cursor and completion counters",!send(malformed)&&target->local_memory()->words()==before_dma.local_memory()->words()&&state(*target)==state(before_dma)&&!dma->transfers()&&dma->qwc()==4);
    check("Valid DMA commits an IMAGE upload and its normal completion once",send({{(u64(2)<<58)|0x8001,0},{0xabcdef01,0}})&&target->frame_pixel(0,0)==0xabcdef01&&target->vram_uploads()==1&&target->uploaded_pixels()==1&&dma->transfers()==1&&dma->qwc()==0);
    auto control=std::make_shared<GsControl>();c.attach_gs_control(control);held=target->local_memory()->words();c.write(GsControl::csr_address,8,0x200);
    check("CPU CSR reset preserves the uploaded bank and cumulative upload observations",target->local_memory()->words()==held&&target->vram_uploads()==1&&!target->upload_active()&&!target->packet_open());
    auto run=[&](u64 budget,bool step,bool timed){
        c.reset();target=std::make_shared<GifGs>(GifGs::Profile::SharedUpload32);c.attach_gif(target);dma=std::make_shared<GifDma>();c.attach_gif_dma(dma);dma->write(GifDma::ctrl_address,4,1,c);begin(*target,0,10,0,100,100,1,1);ad(*target,10u<<16,0x4c);
        if(timed)c.attach_timers(std::make_shared<EeTimers>());
        c.write(0x300000,8,(u64(2)<<58)|0x8001);c.write(0x300008,8,0);c.write(0x300010,8,0x12345678);c.write(0x300018,8,0);
        c.GPR.r[8].UD[0]=GifDma::chcr_address;c.GPR.r[9].UD[0]=2;c.GPR.r[10].UD[0]=0x300000;c.GPR.r[11].UD[0]=0x101;
        u32 at=0x100000;for(u32 w:{0xad090020u,0xad0a0010u,0xad0b0000u,13u}){c.write(at,4,w);at+=4;}c.pc=0x100000;c.next_pc=c.pc+4;
        if(step){while(c.step()){}}else while(c.stop==Stop::Running||c.stop==Stop::Budget)c.run(budget);
        auto out=state(*target);for(u32 w:target->local_memory()->words())out.push_back(w);for(const auto& r:c.GPR.r){out.push_back(r.UD[0]);out.push_back(r.UD[1]);}
        for(u64 w:{u64(c.pc),u64(c.stop),c.instructions,c.exception_count,u64(dma->status()),c.timers()?c.timers()->cycles():0})out.push_back(w);
        return out;
    };
    ok=true;for(bool timed:{false,true}){auto expected_run=run(100,false,timed);ok &= c.stop==Stop::Break&&target->frame_pixel(100,100)==0x12345678;for(u64 budget:{1u,2u,3u})ok &= run(budget,false,timed)==expected_run;ok &= run(1,true,timed)==expected_run;}
    check("EE upload stores preserve full state across step/timed/fast and split budgets",ok);
    std::printf("GS UPLOAD %u/%u %s\n",passed,total,passed==total?"PASS":"FAIL");return passed==total?0:1;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/sdk_session.hpp"
#include <new>
namespace vitasx2 {
SdkSession::~SdkSession(){if(loaded()&&cpu_.gs_control()==control_)cpu_.attach_gs_control(prior_control_);if(tlb_&&cpu_.tlb()==tlb_)cpu_.attach_tlb(prior_tlb_);}
bool SdkSession::load_file(const char* path,std::string& error){
    std::unique_ptr<IopCpu> iop;std::unique_ptr<GifGs> gs;std::shared_ptr<GsControl> control;std::shared_ptr<EeTlb> tlb;
    try{iop=std::make_unique<IopCpu>();gs=std::make_unique<GifGs>(GifGs::Profile::SharedUpload32);control=std::make_shared<GsControl>(GsControl::Profile::KernelDisplay);if(tlb_mode_==Tlb::Descriptors)tlb=std::make_shared<EeTlb>();}
    catch(const std::bad_alloc&){error="SDK lab allocation failed";return false;}
    if(!iop->ready()){error="IOP RAM allocation failed";return false;}
    if(!graphics_.load_file(path,ExceptionMode::Stop,error,true,{},BootstrapProfile::KernelEntry))return false;
    graphics_.kernel()->set_idle_timers(clock_==Clock::IdleEvents);
    graphics_.kernel()->set_process_exit(exit_mode_==Exit::Process);
    tlb_=std::move(tlb);if(tlb_)cpu_.attach_tlb(tlb_);
    *graphics_.gs()=std::move(*gs);control_=std::move(control);cpu_.attach_gs_control(control_);
    iop_=std::move(iop);iop_->attach_sif(cpu_.sif());iop_->attach_sif1_dma(cpu_.sif1_dma());pending_.clear();callback_pending_=false;replies_=0;
    if(!iop_rpc::install(*iop_,iop_rpc::Mode::EmptyRomFileIo)||!iop_rpc::resume(*iop_)){error="IOP peer boot failed";return false;}
    error.clear();return true;
}
bool SdkSession::service(std::string& error){
    const auto kernel=graphics_.kernel();
    if(callback_pending_){
        if(kernel->dmac_returns()==callback_before_||kernel->dmac_active())return true;
        callback_pending_=false;
    }
    if(!pending_.empty()){
        if(!cpu_.sif0_dma()->armed())return true;
        callback_before_=kernel->dmac_returns();
        if(!cpu_.sif0_dma()->receive(cpu_,pending_)){error="SDK SIF0 delivery rejected";return false;}
        pending_.clear();callback_pending_=true;++replies_;return true;
    }
    if(!cpu_.sif1_dma()->queued())return true;
    Sif1Dma::Receipt receipt{};
    if(!cpu_.sif1_dma()->receive(cpu_,*iop_,receipt)||!iop_rpc::resume(*iop_)||iop_->r[2]){error="SDK IOP request rejected";return false;}
    u32 phase=0,length=0,calls=0;
    if(!iop_->read(iop_rpc::state+4,4,phase)||!iop_->read(iop_rpc::state+8,4,calls)||!iop_->read(iop_rpc::state+16,4,length)){error="SDK IOP state unreadable";return false;}
    const unsigned qwords=phase==2?3:phase==3?(calls?length:5):0;
    if(qwords&&!iop_rpc::read_reply(*iop_,qwords,pending_)){error="SDK IOP reply rejected";return false;}
    return true;
}
bool SdkSession::quiet() const {return cpu_.stop==Stop::Blocked&&pending_.empty()&&!callback_pending_&&!cpu_.sif1_dma()->queued();}
Stop SdkSession::run(u64 attempts,std::string& error){
    error.clear();if(!loaded()){error="SDK lab not loaded";return cpu_.stop;}
    if(!attempts)return cpu_.stop;
    while(attempts--){
        if(cpu_.stop!=Stop::Running&&cpu_.stop!=Stop::Budget&&cpu_.stop!=Stop::Blocked)return cpu_.stop;
        if(!service(error))return cpu_.stop;
        if(quiet()){
            if(clock_!=Clock::IdleEvents)return cpu_.stop;
            if(cpu_.intc_pending()||cpu_.dmac_pending()){
                cpu_.run(1);if(cpu_.stop==Stop::Blocked)return cpu_.stop;continue;
            }
            u64 delta=0;if(!graphics_.kernel()->advance_idle(cpu_,~u64(0),delta))return cpu_.stop;
            continue;
        }
        if(cpu_.stop==Stop::Budget)cpu_.stop=Stop::Running;
        if(cpu_.stop!=Stop::Running&&cpu_.stop!=Stop::Blocked)return cpu_.stop;
        cpu_.run(1);
        if(quiet()&&clock_!=Clock::IdleEvents)return cpu_.stop;
    }
    return quiet()&&clock_==Clock::IdleEvents?Stop::Budget:cpu_.stop;
}
} // namespace vitasx2

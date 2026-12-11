#include "LiveRuntime.h"
#include "LiveStartupSchedule.h"
#include "LiveManager.h"
#include "BackgroundWorkers.h"
#include "LifecycleLog.h"
#include "RuntimeLifetime.h"
#include <chrono>
#include <mutex>
#include <memory>

namespace AlterEgo::Live::RuntimeHost {
namespace {
using Clock=std::chrono::steady_clock;
struct Owner {
    std::mutex mutex;
    std::unique_ptr<Manager> manager;
    Snapshot snapshot;
    std::optional<StartupSchedule> schedule;
    bool prepared=false,coreReady=false,initialCheckFinished=false;
    Clock::time_point prepareRetry{};
};
AlterEgo::Runtime::Slot<Owner> owner;
// This function is intentionally unprovisioned. A separate reviewed host
// release must supply the independently pinned production root/floor and
// approve the distribution channel. No local configuration or download can
// enable trust; regression fixtures do not call this production factory.
struct ProvisionedTrust {TrustFloor trust;SignedMetadata bootstrap;};
std::optional<ProvisionedTrust> ProductionTrust(){return std::nullopt;}

Snapshot FromManager(const ManagerStatus& status){
    Snapshot view;
    view.provisioned=true;view.installed=status.installed;view.active=status.active;view.enabled=status.enabled;
    view.restartRequired=status.restartRequired;view.updateAvailable=status.updateAvailable;
    view.rollbackAvailable=status.rollbackAvailable;view.offline=status.offline;view.revoked=status.revoked;
    view.rollbackIdentity=status.rollbackIdentity;
    view.candidate=status.candidate;view.availableVersion=status.availableVersion;view.message=status.message;
    return view;
}
enum class Work { Prepare,Check,Install,Remove,Rollback,Enable,Disable };
void Publish(Owner& state,Work work,bool failed,const std::string& message={}){
    auto view=FromManager(state.manager->Status());
    if(!message.empty())view.message=message;
    std::lock_guard<std::mutex> lock(state.mutex);
    state.snapshot=std::move(view);
    if(work==Work::Prepare){
        state.prepared=!failed;
        if(failed)state.prepareRetry=Clock::now()+std::chrono::minutes(5);
    }else if(work==Work::Check){
        state.initialCheckFinished=true;
        state.schedule->Complete(Clock::now(),!failed);
    }
}
bool Schedule(Owner& state,Work work,const std::optional<Identity>& approved,bool automatic){
    if(Background::Workers().Stopping())return false;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if(state.snapshot.busy||!state.manager)return false;
        if(work==Work::Prepare){
            if(state.prepared||Clock::now()<state.prepareRetry)return false;
        }else{
            if(!state.coreReady||!state.prepared)return false;
            if(work==Work::Check){
                if(automatic&&!state.schedule->Ready(Clock::now(),state.coreReady,state.prepared))return false;
                // Manual check cannot bypass the initial startup fence.
                if(!state.initialCheckFinished&&!state.schedule->InitialDelayElapsed(Clock::now(),state.coreReady,state.prepared))return false;
            }else if(!state.initialCheckFinished)return false;
        }
        if(work==Work::Install&&(!approved||!state.snapshot.candidate||
            !(*approved==*state.snapshot.candidate)))return false;
        if(work==Work::Remove&&!state.snapshot.installed)return false;
        if(work==Work::Enable&&state.snapshot.enabled)return false;
        if(work==Work::Disable&&!state.snapshot.enabled)return false;
        if(work==Work::Rollback&&(!approved||!state.snapshot.rollbackIdentity||
            !(*approved==*state.snapshot.rollbackIdentity)))return false;
        state.snapshot.busy=true;
    }
    auto failure=[&state,work]{
        std::lock_guard<std::mutex> lock(state.mutex);
        state.snapshot.busy=false;
        state.snapshot.message="Companion operation unavailable";
        if(work==Work::Prepare)state.prepareRetry=Clock::now()+std::chrono::minutes(5);
        else if(work==Work::Check)state.schedule->Complete(Clock::now(),false);
    };
    return Background::Workers().Launch([&state,work,approved]{
        const Manager::Cancel cancel=[] {return Background::Workers().Stopping();};
        if(cancel())throw Background::Cancelled{};
        try{
            switch(work){
            case Work::Prepare:state.manager->Prepare();break;
            case Work::Check:state.manager->Check(cancel);break;
            case Work::Install:state.manager->Install(*approved,cancel);break;
            case Work::Remove:state.manager->Remove();break;
            case Work::Rollback:state.manager->Rollback(*approved);break;
            case Work::Enable:state.manager->SetEnabled(true);break;
            case Work::Disable:state.manager->SetEnabled(false);break;
            }
            Publish(state,work,false);
        }catch(const std::exception& e){
            LifecycleLog::Mark("Live companion operation failed; ordinary addon unaffected");
            Publish(state,work,true,e.what());
        }
    },failure);
}
}
void Begin(const std::string& storageRoot,std::chrono::steady_clock::time_point launched) noexcept{
    try{
        auto trust=ProductionTrust();
        if(!trust)return;
        auto& state=owner.Get();
        state.manager=std::make_unique<Manager>(std::filesystem::u8path(storageRoot),
            std::move(trust->trust),std::move(trust->bootstrap),[](const std::string& url,const Manager::Cancel& cancel){
                return Skinventory::HttpClient::GetLiveAsset(url,cancel);
            });
        state.snapshot.provisioned=true;
        state.snapshot.message="Waiting for startup update check";
        state.schedule.emplace(launched);
        Schedule(state,Work::Prepare,{},false);
    }catch(...){LifecycleLog::Mark("Live companion preparation unavailable");}
}
void Tick() noexcept{
    try{
        if(auto* state=owner.Peek()){
            bool prepared=false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->coreReady=true; // invoked only after core host activation
                prepared=state->prepared;
            }
            Schedule(*state,prepared?Work::Check:Work::Prepare,{},true);
        }
    }catch(...){}
}
Snapshot Status(){
    if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);return state->snapshot;
    }
    Snapshot view;view.message="Not available — publisher trust has not been provisioned.";return view;
}
bool Submit(Action action,const std::optional<Identity>& approved) noexcept{
    try{
        auto* state=owner.Peek();if(!state)return false;
        switch(action){
        case Action::Check:return Schedule(*state,Work::Check,{},false);
        case Action::Install:return Schedule(*state,Work::Install,approved,false);
        case Action::Remove:return Schedule(*state,Work::Remove,{},false);
        case Action::Rollback:return Schedule(*state,Work::Rollback,approved,false);
        case Action::Enable:return Schedule(*state,Work::Enable,{},false);
        case Action::Disable:return Schedule(*state,Work::Disable,{},false);
        }
    }catch(...){}
    return false;
}
void ShutdownAfterDrain() noexcept{
    auto* state=owner.Peek();if(!state)return;
    try{if(state->manager)state->manager->Shutdown();}
    catch(...){LifecycleLog::Mark("Live companion retained until process exit");}
    owner.Release();
}
}

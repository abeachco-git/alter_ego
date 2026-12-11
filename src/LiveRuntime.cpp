#include "LiveRuntime.h"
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
    Clock::time_point nextCheck{};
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
    view.provisioned=true;view.installed=status.installed;view.active=status.active;
    view.restartRequired=status.restartRequired;view.updateAvailable=status.updateAvailable;
    view.rollbackAvailable=status.rollbackAvailable;view.offline=status.offline;view.revoked=status.revoked;
    view.candidate=status.candidate;view.availableVersion=status.availableVersion;view.message=status.message;
    return view;
}
void Publish(Owner& state,bool failed,const std::string& message={}){
    auto view=FromManager(state.manager->Status());
    if(!message.empty())view.message=message;
    std::lock_guard<std::mutex> lock(state.mutex);
    state.snapshot=std::move(view);
    state.nextCheck=Clock::now()+(failed?std::chrono::hours(1):std::chrono::hours(24));
}
enum class Work { Activate,Check,Install,Remove,Rollback };
bool Schedule(Owner& state,Work work,const std::optional<Identity>& approved,bool automatic){
    if(Background::Workers().Stopping())return false;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if(state.snapshot.busy||!state.manager)return false;
        if(automatic&&Clock::now()<state.nextCheck)return false;
        if(work==Work::Install&&(!approved||!state.snapshot.candidate||
            !(*approved==*state.snapshot.candidate)))return false;
        if(work==Work::Remove&&!state.snapshot.installed)return false;
        if(work==Work::Rollback&&!state.snapshot.rollbackAvailable)return false;
        state.snapshot.busy=true;
    }
    auto failure=[&state]{
        std::lock_guard<std::mutex> lock(state.mutex);
        state.snapshot.busy=false;
        state.snapshot.message="Companion operation unavailable";
        state.nextCheck=Clock::now()+std::chrono::hours(1);
    };
    return Background::Workers().Launch([&state,work,approved]{
        const Manager::Cancel cancel=[] {return Background::Workers().Stopping();};
        if(cancel())throw Background::Cancelled{};
        try{
            switch(work){
            case Work::Activate:state.manager->Activate();break;
            case Work::Check:state.manager->Check(cancel);break;
            case Work::Install:state.manager->Install(*approved,cancel);break;
            case Work::Remove:state.manager->Remove();break;
            case Work::Rollback:state.manager->Rollback();break;
            }
            Publish(state,false);
            if(work==Work::Activate){
                std::lock_guard<std::mutex> lock(state.mutex);
                state.nextCheck=Clock::now()+std::chrono::seconds(30);
            }
        }catch(const std::exception& e){
            // Never expose transport URLs, paths or credentials in logs.
            LifecycleLog::Mark("Live companion operation failed; ordinary addon unaffected");
            Publish(state,true,e.what());
        }
    },failure);
}
}
void Begin(const std::string& storageRoot) noexcept{
    try{
        auto trust=ProductionTrust();
        if(!trust)return;
        auto& state=owner.Get();
        state.manager=std::make_unique<Manager>(std::filesystem::u8path(storageRoot),
            std::move(trust->trust),std::move(trust->bootstrap),[](const std::string& url,const Manager::Cancel& cancel){
                return Skinventory::HttpClient::GetLiveAsset(url,cancel);
            });
        state.snapshot.provisioned=true;
        Schedule(state,Work::Activate,{},false);
    }catch(...){LifecycleLog::Mark("Live companion preparation unavailable");}
}
void Tick() noexcept{
    try{if(auto* state=owner.Peek())Schedule(*state,Work::Check,{},true);}catch(...){}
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
        case Action::Rollback:return Schedule(*state,Work::Rollback,{},false);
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

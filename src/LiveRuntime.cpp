#include "LiveRuntime.h"
#include "LiveStartupSchedule.h"
#include "LiveManager.h"
#include "BackgroundWorkers.h"
#include "LifecycleLog.h"
#include "RuntimeLifetime.h"
#include "NativeAccounts.h"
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
    GameplayContext gameplay;
    uint64_t managementRevision=0;
    std::optional<StartupSchedule> schedule;
    bool prepared=false,coreReady=false,initialCheckFinished=false,loadingCharacter=false;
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
    view.capabilities=view.active&&view.enabled?state.manager->Capabilities():0;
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
        if(state.snapshot.busy||state.loadingCharacter||!state.manager)return false;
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
        if(state.managementRevision==(std::numeric_limits<uint64_t>::max)())return false;
        ++state.managementRevision;
        state.gameplay.Invalidate();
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
// Called only within existing host worker ownership. Manager destruction
// follows worker drain; management operations close the independent module
// gate before unloading. Never hold the snapshot mutex across provider code.
template<class Row,class Read>
Observation<Row> ReadOnWorker(const CurrentContext& current,Read&& read){
    if(!current||Background::Workers().Stopping())return {};
    auto* state=owner.Peek();if(!state)return {};
    Manager* manager=nullptr;
    uint64_t managementRevision=0;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.busy)return {};
        manager=state->manager.get();managementRevision=state->managementRevision;
    }
    if(!manager)return {};
    auto result=read(*manager);
    if(Background::Workers().Stopping())return {};
    // A management transition may have happened while the read was admitted.
    // Recheck the host admission snapshot before returning staged observations.
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.busy||
           state->managementRevision!=managementRevision)return {};
    }
    return result;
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
void ObserveGameplay(const std::optional<CharacterIdentity::Address>& address,const std::string& name,
    uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization) noexcept{
    try{
        if(auto* state=owner.Peek()){
            std::lock_guard<std::mutex> lock(state->mutex);
            state->gameplay.Observe(address,name,map,profession,race,specialization,Clock::now());
        }
    }catch(...){InvalidateGameplay();}
}
void InvalidateGameplay() noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);state->gameplay.Invalidate();
    }}catch(...){}
}
void InvalidateChangedGameplay(const std::string& name,uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization) noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        state->gameplay.InvalidateChanged(name,map,profession,race,specialization);
    }}catch(...){}
}
std::optional<GameplayContext::Sample> CurrentGameplay(){
    if(Background::Workers().Stopping())return {};
    auto* state=owner.Peek();if(!state)return {};
    std::optional<GameplayContext::Sample> sample;
    uint64_t managementRevision=0;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.busy)return {};
        sample=state->gameplay.Current(Clock::now());managementRevision=state->managementRevision;
    }
    if(!sample)return {};
    // Reuse the existing unique observed-name mapping and credential
    // generation check; the final domain owner must additionally use its
    // durable binding/credential publication gate. No SQL or HTTP here.
    const auto revision=NativeAccounts::SelectionRevision();
    if(!revision.ready||revision.credentials!=sample->address.credentialGeneration)return {};
    const auto current=NativeAccounts::ResolveObservedCharacter(sample->address.name);
    NativeAccounts::LinkedAccount account;account.id=sample->address.account;account.generation=sample->address.credentialGeneration;
    if(!current||!CharacterIdentity::SameAddress(*current,sample->address)||!NativeAccounts::Current(account))return {};
    std::lock_guard<std::mutex> lock(state->mutex);
    const auto latest=state->gameplay.Current(Clock::now());
    if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.busy||
       state->managementRevision!=managementRevision||!latest||
       !gwl_contract::same_context(latest->wire,sample->wire))return {};
    return latest;
}
std::optional<GWL_Request> NewGameplayRequest(const GameplayContext::Sample& expected){
    const auto sample=CurrentGameplay();
    if(!sample||!gwl_contract::same_context(sample->wire,expected.wire)||
       !CharacterIdentity::SameAddress(sample->address,expected.address))return {};
    auto* state=owner.Peek();if(!state)return {};
    std::lock_guard<std::mutex> lock(state->mutex);
    if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.busy)return {};
    return state->gameplay.Request(expected,Clock::now());
}
bool HasCapability(uint64_t capability) noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        return capability&&state->snapshot.active&&state->snapshot.enabled&&!state->snapshot.busy&&
            (state->snapshot.capabilities&capability)==capability;
    }}catch(...){}
    return false;
}
GWL_Status ManualLoad(const GameplayContext::Sample& approved,const CharacterIdentity::Address& target){
    if(target.account!=approved.address.account||
       target.credentialGeneration!=approved.address.credentialGeneration||
       target.name==approved.address.name)return GWL_INELIGIBLE;
    auto* state=owner.Peek();
    if(!state||!HasCapability(GWL_CAP_FAST_LOAD))return GWL_UNAVAILABLE;
    const auto roster=NewGameplayRequest(approved);
    const auto action=NewGameplayRequest(approved);
    if(!roster||!action)return GWL_CONTEXT_CHANGED;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(state->snapshot.busy||state->loadingCharacter||!state->manager)return GWL_BUSY;
        state->loadingCharacter=true;
    }
    struct Finish {
        Owner& state;
        ~Finish(){
            std::lock_guard<std::mutex> lock(state.mutex);
            state.loadingCharacter=false;
        }
    } finish{*state};
    const auto current=[&]()->std::optional<GWL_Context>{
        const auto sample=CurrentGameplay();
        if(!sample||!CharacterIdentity::SameAddress(approved.address,sample->address))return {};
        const auto verified=NativeAccounts::ResolveObservedCharacter(target.name);
        if(!verified||!CharacterIdentity::SameAddress(target,*verified))return {};
        return sample->wire;
    };
    return state->manager->ManualLoad(*roster,*action,target.name,current);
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
Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_BuildRow>(current,[&](Manager& manager){return manager.ReadBuild(issued,scope,capacity,current);});
}
Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_EquipmentRow>(current,[&](Manager& manager){return manager.ReadEquipment(issued,scope,capacity,current);});
}
Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ItemRow>(current,[&](Manager& manager){return manager.ReadInventory(issued,capacity,current);});
}
Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ItemRow>(current,[&](Manager& manager){return manager.ReadSharedInventory(issued,capacity,current);});
}
Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ItemRow>(current,[&](Manager& manager){return manager.ReadBank(issued,capacity,current);});
}
Observation<GWL_MaterialRow> ReadMaterials(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_MaterialRow>(current,[&](Manager& manager){return manager.ReadMaterials(issued,capacity,current);});
}
Observation<GWL_CollectionRow> ReadCollections(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_CollectionRow>(current,[&](Manager& manager){return manager.ReadCollections(issued,capacity,current);});
}
Observation<GWL_WalletRow> ReadWallet(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_WalletRow>(current,[&](Manager& manager){return manager.ReadWallet(issued,capacity,current);});
}
Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_VaultRow>(current,[&](Manager& manager){return manager.ReadVault(issued,capacity,current);});
}
Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_PetRow>(current,[&](Manager& manager){return manager.ReadPets(issued,capacity,current);});
}
void ShutdownAfterDrain() noexcept{
    auto* state=owner.Peek();if(!state)return;
    try{if(state->manager)state->manager->Shutdown();}
    catch(...){LifecycleLog::Mark("Live companion retained until process exit");}
    owner.Release();
}
}

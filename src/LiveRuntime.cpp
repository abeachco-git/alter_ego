#include "LiveRuntime.h"
#include "LiveAcquisition.h"
#include "Clears.h"
#include "GW2API.h"
#include "SkinCache.h"
#include "LiveConfigurationPersistence.h"
#include "ObservationTime.h"
#include "LiveStartupSchedule.h"
#include "LiveManager.h"
#include "LiveFailurePolicy.h"
#include "BackgroundWorkers.h"
#include "LifecycleLog.h"
#include "RuntimeLifetime.h"
#include "NativeAccounts.h"
#include "PublicCatalog.h"
#include "Geography.h"
#include "LiveLocationDemand.h"
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <memory>
#include <shellapi.h>

namespace AlterEgo::Live::RuntimeHost {
namespace {
using Clock=std::chrono::steady_clock;
struct Owner {
    std::mutex mutex;
    std::unique_ptr<Manager> manager;
    std::string storageRoot; // immutable after startup
    Snapshot snapshot;
    CaptureQueue capture;
    FailurePolicy failures; // lifetime of the current activated provider
    GameplayContext gameplay;
    Diagnostic::History diagnosticHistory;
    GWL_Context configurationContext{};
    RefreshEngine::ActiveConfigurationCadence configurationCadence;
    Clock::time_point buildReceived{},equipmentReceived{},inactiveReceived{},inactiveBuildReceived{},configurationDemandSince{};
    uint64_t configurationRevision=0,configurationVersion=0,compatibilityVersion=0;
    std::shared_ptr<const Character> configurationBaseline;
    Configuration::RetrievedCompatibility compatibility;
    std::shared_ptr<const Character> compatibilityTarget;
    uint64_t configurationPending=0;
    Configuration::Conflicts configurationConflicts;
    Configuration::Persistence::ScopeReceipt buildScope,equipmentScope;
    std::shared_ptr<const BuildTemplate> activeBuild,inactiveBuild;
    uint64_t inactiveBuildSerial=0;
    int inactiveBuildTab=0;
    ConfigurationDemand inactiveBuildDemand;
    uint64_t buildSerial=0,equipmentSerial=0;
    int buildSelection=0,equipmentSelection=0;
    std::shared_ptr<const Character> activeEquipment,inactiveEquipment;
    // One retained configuration owner per exact character. Its browsing
    // history never extends a current gameplay lease.
    std::map<CharacterIdentity::Ref,RetainedConfigurationObservation> retainedConfiguration;
    int inactiveTab=0;
    ConfigurationDemand inactiveDemand;
    LocationDemand location;
    bool locationPending=false,locationAcquiring=false,manualPending=false,mapMetadataPending=false;
    LocationMapNames mapNames;
    uint64_t managementRevision=0;
    std::optional<StartupSchedule> schedule;
    bool prepared=false,coreReady=false,initialCheckFinished=false,activationFinished=false,loadingCharacter=false;
    Clock::time_point prepareRetry{};
    std::atomic<bool> cancelCheck{false};
    std::optional<bool> pendingEnabled;
};
using DS=Diagnostic::Stage;
void TraceLifecycle(Owner& state,DS stage,uint64_t mask=0){
    Diagnostic::Event e;e.at=Clock::now();e.stage=stage;
    e.current=state.gameplay.Diagnostics().generation;e.management=state.managementRevision;e.mask=mask;
    state.diagnosticHistory.Lifecycle(e);
}
void TraceRead(Owner& state,DS stage,uint64_t capability,const GWL_Request& issued,GWL_Status status,
    int64_t waitMs=0,int64_t readMs=0){
    Diagnostic::Event e;e.at=Clock::now();e.stage=stage;e.capability=capability;
    e.request=issued.request_id;e.issued=issued.context.session_generation;e.current=state.gameplay.Diagnostics().generation;
    e.management=state.managementRevision;e.status=status;e.waitMs=waitMs;e.readMs=readMs;
    e.mask=state.failures.Cooling(e.at);
    if(e.mask&capability){
        unsigned index=0;for(auto bit=capability;bit>1;bit>>=1)++index;
        if(index<state.failures.Entries().size())
            e.retryMs=std::chrono::duration_cast<std::chrono::milliseconds>(state.failures.Entries()[index].retry-e.at).count();
    }
    state.diagnosticHistory.Read(e);
}
void TraceInvalidation(Owner& state,GameplayContext::DiagnosticState before,DS stage){
    const auto after=state.gameplay.Diagnostics();
    if((before.valid&&!after.valid)||(before.acquisitionBound&&!after.acquisitionBound))TraceLifecycle(state,stage);
}
void ClearBuildEvidence(Owner& state){
    state.configurationConflicts.build={};state.activeBuild.reset();state.inactiveBuild.reset();
    state.inactiveBuildTab=0;state.buildSelection=0;state.buildReceived={};state.inactiveBuildReceived={};state.buildScope={};
}
void ClearEquipmentEvidence(Owner& state){
    state.configurationConflicts.equipment={};state.activeEquipment.reset();state.inactiveEquipment.reset();
    state.inactiveTab=0;state.equipmentSelection=0;state.equipmentReceived={};state.inactiveReceived={};state.equipmentScope={};
}
AlterEgo::Runtime::Slot<Owner> owner;
// Render-thread bookkeeping only: no worker, polling, or additional cadence.
thread_local ConfigurationFrameVisibility configurationVisibility;
thread_local bool locationSeen=false;
Snapshot FromManager(const Manager& manager){
    const auto& status=manager.Status();
    Snapshot view;
    view.provisioned=true;view.installed=status.installed;view.active=status.active;view.enabled=status.enabled;
    view.updateAvailable=status.updateAvailable;view.offline=status.offline;
    view.manualSelected=status.selected&&status.selected->Manual();
    view.selectedIdentity=status.selected;view.mappedIdentity=manager.MappedIdentity();
    view.runningInfo=manager.RunningInfo();view.abiMinor=manager.RunningAbiMinor();
    view.candidate=status.candidate;view.availableVersion=status.availableVersion;view.message=status.message;
    view.activationFailure=status.activationFailure;
    return view;
}
void ScheduleConfiguration(Owner& state);
enum class Work { Prepare,Activate,Check,Install,ImportManual,OpenFolder,Remove,Enable,Disable };
std::optional<bool> Publish(Owner& state,Work work,bool failed,const std::string& message={}){
    auto view=FromManager(*state.manager);
    view.capabilities=view.active&&view.enabled?state.manager->Capabilities():0;
    if(!message.empty())view.message=message;
    std::lock_guard<std::mutex> lock(state.mutex);
    if(view.active&&view.enabled&&(work==Work::Enable||work==Work::Activate||
        ((work==Work::Install||work==Work::ImportManual)&&!failed)))state.failures={};
    state.snapshot=std::move(view);
    if(work==Work::Prepare){
        state.prepared=!failed;
        if(failed)state.prepareRetry=Clock::now()+std::chrono::minutes(5);
    }else if(work==Work::Activate){
        state.activationFinished=true;
    }else if(work==Work::Check){
        state.initialCheckFinished=true;
        state.schedule->Complete(Clock::now(),!failed);
        if(state.pendingEnabled){
            const auto pending=state.pendingEnabled;state.pendingEnabled.reset();
            state.snapshot.busy=true;
            if(!*pending){state.snapshot.enabled=false;state.snapshot.capabilities=0;}
            return pending;
        }
    }
    return {};
}
bool Schedule(Owner& state,Work work,const Approval& approved,bool automatic){
    if(Background::Workers().Stopping())return false;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if(state.snapshot.busy){
            if(state.snapshot.checking&&!state.snapshot.togglePending&&(work==Work::Enable||work==Work::Disable)){
                if(state.managementRevision==(std::numeric_limits<uint64_t>::max)())return false;
                ++state.managementRevision;state.retainedConfiguration.clear();state.failures.RetireClaims();state.location.Cancel();state.gameplay.Invalidate();TraceLifecycle(state,DS::ManagementFence);
                state.pendingEnabled=work==Work::Enable;state.snapshot.togglePending=true;
                if(work==Work::Disable){state.snapshot.enabled=false;state.snapshot.capabilities=0;}
                state.cancelCheck.store(true);return true;
            }
            return false;
        }
        if((state.loadingCharacter&&work!=Work::Disable)||!state.manager)return false;
        if(work==Work::Prepare){
            if(state.prepared||Clock::now()<state.prepareRetry)return false;
        }else{
            if(!state.coreReady||!state.prepared)return false;
            if(work==Work::Activate){
                if(state.activationFinished)return false;
            }else if(work==Work::Check){
                if(!state.activationFinished)return false;
                if(automatic&&!state.schedule->Ready(Clock::now(),state.coreReady,state.prepared))return false;
                if(!state.initialCheckFinished&&!state.schedule->InitialDelayElapsed(Clock::now(),state.coreReady,state.prepared))return false;
            }
        }
        const auto* offer=std::get_if<ReleaseOffer>(&approved);
        if(work==Work::Install&&(!offer||!state.snapshot.candidate||
            *offer!=*state.snapshot.candidate))return false;
        if(work==Work::Remove&&!state.snapshot.installed)return false;
        if(work==Work::Enable&&state.snapshot.enabled)return false;
        if(work==Work::Disable&&!state.snapshot.enabled)return false;
        if(work!=Work::Check&&work!=Work::OpenFolder){
            if(state.managementRevision==(std::numeric_limits<uint64_t>::max)())return false;
            ++state.managementRevision;
            state.retainedConfiguration.clear();
            state.failures.RetireClaims();
            state.location.Cancel();
            state.gameplay.Invalidate();TraceLifecycle(state,DS::ManagementFence);
        }
        state.snapshot.busy=true;
        state.snapshot.checking=work==Work::Check;state.cancelCheck.store(false);
    }
    auto failure=[&state,work]{
        std::lock_guard<std::mutex> lock(state.mutex);
        state.snapshot.busy=false;state.snapshot.checking=false;state.snapshot.togglePending=false;state.pendingEnabled.reset();
        state.snapshot.message="Companion operation unavailable";
        if(work==Work::Prepare)state.prepareRetry=Clock::now()+std::chrono::minutes(5);
        else if(work==Work::Check)state.schedule->Complete(Clock::now(),false);
    };
    return Background::Workers().Launch([&state,work,approved]{
        const Manager::Cancel cancel=[&state,work] {return Background::Workers().Stopping()||(work==Work::Check&&state.cancelCheck.load());};
        if(Background::Workers().Stopping())throw Background::Cancelled{};
        auto finish=[&](bool failed,const std::string& message={}){
            auto pending=Publish(state,work,failed,message);
            if(pending&&!Background::Workers().Stopping()){
                const auto toggle=*pending?Work::Enable:Work::Disable;
                try{state.manager->SetEnabled(*pending);Publish(state,toggle,false);}
                catch(const std::exception& e){Publish(state,toggle,true,e.what());}
            }
        };
        try{
            switch(work){
            case Work::Prepare:state.manager->Prepare();break;
            case Work::Activate:state.manager->Activate(cancel);break;
            case Work::Check:state.manager->Check(cancel);break;
            case Work::Install:state.manager->Install(std::get<ReleaseOffer>(approved),cancel);break;
            case Work::ImportManual:state.manager->ImportManual(cancel);break;
            case Work::OpenFolder:{
                const auto folder=state.manager->CompanionFolder();
                Require(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32,"companion_folder_open");
                break;
            }
            case Work::Remove:state.manager->Remove();break;
            case Work::Enable:state.manager->SetEnabled(true);break;
            case Work::Disable:state.manager->SetEnabled(false);break;
            }
            finish(false);
            if(work==Work::Activate)ScheduleConfiguration(state);
        }catch(const std::exception& e){
            LifecycleLog::Mark("Live companion operation failed; ordinary addon unaffected");
            finish(true,e.what());
        }
    },failure);
}
// Called only within existing host worker ownership. Manager destruction
// follows worker drain; management operations close the independent module
// gate before unloading. Never hold the snapshot mutex across provider code.
template<class Row,class Read>
Observation<Row> ReadOnWorker(uint64_t capability,const GWL_Request& issued,const CurrentContext& current,Read&& read){
    if(!current||Background::Workers().Stopping())return {};
    auto* state=owner.Peek();if(!state)return {};
    const auto queued=Clock::now();
    CaptureQueue::Lease capture(state->capture,capability);
    const auto waitMs=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-queued).count();
    if(Background::Workers().Stopping())return {};
    // No provider claim while character selection or loading prevents a
    // fresh gameplay sample; the established account alone is insufficient.
    const auto before=current();
    if(!before||!gwl_contract::same_context(issued.context,*before)){
        std::lock_guard<std::mutex> lock(state->mutex);TraceRead(*state,DS::BeforeCallerContext,capability,issued,GWL_CONTEXT_CHANGED,waitMs);
        return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
    }
    Manager* manager=nullptr;
    uint64_t managementRevision=0;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay()){
            TraceRead(*state,DS::HostUnavailable,capability,issued,GWL_UNAVAILABLE,waitMs);return {};
        }
        if(!state->gameplay.Matches(issued.context,Clock::now())){
            TraceRead(*state,DS::BeforeHostLease,capability,issued,GWL_CONTEXT_CHANGED,waitMs);
            return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
        }
        manager=state->manager.get();managementRevision=state->managementRevision;
        if(!manager||!(state->snapshot.capabilities&capability)){TraceRead(*state,DS::HostUnavailable,capability,issued,GWL_UNAVAILABLE,waitMs);return {};}
        const auto admission=state->failures.Claim(capability,Clock::now());
        if(admission!=GWL_OK){TraceRead(*state,DS::ClaimDenied,capability,issued,admission,waitMs);return {ReadDisposition::Unavailable,admission,{},{}};}
    }
    // Always release the domain claim, including exception/cancellation.
    struct Finish {
        Owner& state;uint64_t bit,revision;const GWL_Request& request;bool pending=true;
        ~Finish(){if(pending){std::lock_guard<std::mutex> lock(state.mutex);
            if(state.managementRevision==revision){state.failures.Finish(bit,GWL_BUSY,Clock::now(),false,GWL_CONTEXT_CHANGED);
                TraceRead(state,DS::WorkerCancelled,bit,request,GWL_CONTEXT_CHANGED);}}}
    } finish{*state,capability,managementRevision,issued};
    const auto started=Clock::now();
    auto result=read(*manager);
    const auto readMs=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count();
    if(Background::Workers().Stopping())return {};
    // A management transition may have happened while the read was admitted.
    // Recheck the host admission snapshot before returning staged observations.
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay()||
           state->managementRevision!=managementRevision){TraceRead(*state,DS::AfterManagementFence,capability,issued,result.status,waitMs,readMs);return {};}
        if(!state->gameplay.Matches(issued.context,Clock::now())){
            TraceRead(*state,DS::AfterHostLease,capability,issued,result.status,waitMs,readMs);
            return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
        }
        // Only admitted provider outcomes count. Host validation errors,
        // context transitions and contention do not poison the capability.
        const auto outcome=result.malformedReply?GWL_UNAVAILABLE:
            (result.disposition==ReadDisposition::Accepted||
             result.disposition==ReadDisposition::ProviderStatus)?result.status:GWL_BUSY;
        state->failures.Finish(capability,outcome,Clock::now(),result.malformedReply,result.status);
        const auto stage=result.disposition==ReadDisposition::Accepted?DS::Recovery:
            result.disposition==ReadDisposition::ProviderStatus?DS::ProviderStatus:
            result.disposition==ReadDisposition::InvalidPayload?DS::InvalidPayload:
            result.disposition==ReadDisposition::ContextChanged?DS::WireContextChanged:DS::ModuleUnavailable;
        // No history work for ordinary successful reads unless a previous read failed.
        if(stage!=DS::Recovery||(state->diagnosticHistory.failed&capability))
            TraceRead(*state,stage,capability,issued,result.status,waitMs,readMs);
        constexpr uint64_t tracked=GWL_CAP_BUILD|GWL_CAP_EQUIPMENT|GWL_CAP_INVENTORY|
            GWL_CAP_BANK|GWL_CAP_SHARED_INVENTORY|GWL_CAP_MATERIALS|GWL_CAP_WALLET|GWL_CAP_RANGER_PETS|GWL_CAP_VAULT|GWL_CAP_ACHIEVEMENTS|GWL_CAP_LEGENDARY_ARMORY;
        if((capability&tracked)&&result.disposition==ReadDisposition::Accepted)
            state->failures.AwaitAdmission(capability,issued.request_id);
        finish.pending=false;
        if(state->failures.SharedSuspended()){
            state->gameplay.Invalidate();TraceLifecycle(*state,DS::SharedSuspended);
            return {ReadDisposition::ProviderStatus,GWL_INCOMPATIBLE_SHARED_LAYOUT,{},{}};
        }
    }
    return result;
}
}
void Begin(const std::string& storageRoot,std::chrono::steady_clock::time_point launched) noexcept{
    try{
        auto& state=owner.Get();
        state.storageRoot=storageRoot;
        state.manager=std::make_unique<Manager>(std::filesystem::u8path(storageRoot),
            [](const std::string& url,const Manager::Cancel& cancel){
                return Skinventory::HttpClient::GetLiveAsset(url,cancel);
            });
        state.snapshot.provisioned=true;
        state.snapshot.message="Preparing local companion storage";
        state.schedule.emplace(launched);
        Schedule(state,Work::Prepare,{},false);
    }catch(...){LifecycleLog::Mark("Live companion preparation unavailable");}
}
void Tick() noexcept{
    try{
        if(auto* state=owner.Peek()){
            bool prepared=false,activated=false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->coreReady=true; // invoked only after core host activation
                prepared=state->prepared;activated=state->activationFinished;
            }
            Schedule(*state,!prepared?Work::Prepare:!activated?Work::Activate:Work::Check,{},true);
        }
    }catch(...){}
}
namespace {
struct EquipmentCatalog {
    static auto GetItemInfo(uint32_t id){return GW2API::GetItemInfo(id);}
    static auto GetItemStatInfo(uint32_t id){return GW2API::GetItemStatInfo(id);}
    static auto GetSkinInfo(uint32_t id){return Skinventory::SkinCache::GetSkin(id);}
    static auto GetDyeColor(int id){return GW2API::GetDyeColor(id);}
    static std::string UpgradeKind(const ItemInfo& info){
        try{return PublicCatalog::Kind(nlohmann::json{{"type",info.type},{"details",info.details}});}
        catch(const std::exception&){return {};}
    }
};
struct ConfigurationWork {
    GWL_Context expected{};
    uint64_t bits=0,revision=0;
    ConfigurationDemand::Issued equipmentDemand,buildDemand;
};
std::optional<ConfigurationWork> ClaimConfiguration(Owner& state,uint64_t requested,
    const CharacterIdentity::Address* manualTarget=nullptr){
    if(Background::Workers().Stopping())return {};
    const auto now=Clock::now();
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto available=state.failures.Available(state.snapshot.capabilities&requested,now);
    if(!available||!state.snapshot.enabled||!state.snapshot.active||state.snapshot.BlocksGameplay()||
       state.loadingCharacter||state.configurationPending)return {};
    const auto sample=state.gameplay.Current(now);
    if(!sample||(manualTarget&&!CharacterIdentity::SameAddress(sample->address,*manualTarget)))return {};
    const auto expected=sample->wire;
    const auto revision=state.managementRevision;
    const bool same=state.configurationRevision==revision&&
        gwl_contract::same_context(expected,state.configurationContext);
    if(!same){state.configurationCadence={};state.configurationDemandSince=now;}
    const auto due=state.configurationCadence.Claim((available&GWL_CAP_BUILD)!=0,
        (available&GWL_CAP_EQUIPMENT)!=0,manualTarget!=nullptr,now);
    const uint64_t bits=(due.build?GWL_CAP_BUILD:0)|(due.equipment?GWL_CAP_EQUIPMENT:0);
    if(!bits)return {};
    state.configurationPending=bits;
    state.configurationContext=expected;state.configurationRevision=revision;
    if(!same){
        ClearBuildEvidence(state);ClearEquipmentEvidence(state);state.configurationBaseline.reset();
        state.configurationVersion=state.compatibilityVersion=0;state.compatibilityTarget.reset();
    }
    return ConfigurationWork{expected,bits,revision,
        state.inactiveDemand.Issue(!manualTarget,expected,revision,now),
        state.inactiveBuildDemand.Issue(!manualTarget,expected,revision,now)};
}
void FinishConfiguration(Owner& state){
    std::lock_guard<std::mutex> lock(state.mutex);
    state.configurationPending=0;
}
void RunConfiguration(Owner& state,const ConfigurationWork& work){
    const auto& expected=work.expected;
    const auto bits=work.bits,revision=work.revision;
    const auto sample=CurrentGameplay();
    if(!sample||!gwl_contract::same_context(expected,sample->wire))return;
    const auto& address=sample->address;
    const auto access=NativeAccounts::InspectCharacterAccess(address.account,address.name);
    if(!access.linked||!access.verified||
       access.generation!=address.credentialGeneration)return;
    uint64_t version=0;
    const auto characters=GW2API::GetCharactersWithRevision(version);
    const auto retrieved=std::find_if(characters->begin(),characters->end(),[&](const auto& row){
        const auto identity=CharacterIdentity::Normalize({row.created,row.profession,row.race});
        return row.name==address.name&&row.account_name==address.account&&
            identity&&*identity==address.binding.evidence;
    });
    // The verified gameplay address supplies the independent identity.
    // Retrieved fields are optional supplementation, not a prerequisite.
    Character identity;
    identity.name=address.name;identity.account_name=address.account;
    identity.profession=address.binding.evidence.profession;
    identity.race=address.binding.evidence.race;identity.created=address.binding.evidence.created;
    const auto* ch=retrieved==characters->end()?&identity:&*retrieved;
    const auto current=[]()->std::optional<GWL_Context>{
        const auto fresh=CurrentGameplay();
        return fresh?std::optional<GWL_Context>(fresh->wire):std::nullopt;
    };
    Configuration::EquipmentObservation differences,inactiveDifferences;
    Configuration::Differences activeBuildDifferences,inactiveBuildDifferences;
    std::shared_ptr<const BuildTemplate> projected,projectedInactiveBuild;
    std::shared_ptr<const Character> projectedEquipment,projectedInactive;
    std::shared_ptr<const std::vector<GWL_EquipmentInstanceRow>> projectedInstances;
    bool instancesAdmitted=false,instancePositionsComplete=false;
    int activeTab=0,inactiveTab=0,activeBuildTab=0,inactiveBuildTab=0;
    bool observed=false,buildAttempted=false,equipmentAttempted=false;
    bool buildDeferred=false,equipmentDeferred=false;
    int64_t buildStamp=0,equipmentStamp=0;
    uint64_t buildAdmissionRequest=0,equipmentAdmissionRequest=0;
    Clock::time_point buildReceived{},equipmentReceived{};
    std::vector<Cache::LiveConfigurationStore::Field> buildFields,equipmentFields;
    Configuration::Persistence::ScopeReceipt buildScope,equipmentScope;
    if(bits&GWL_CAP_BUILD)if(const auto request=NewGameplayRequest(*sample)){
        buildAttempted=true;
        buildStamp=Cache::ObservationTime();
        // A queued claim may outlive the view. Preserve its active acquisition,
        // but do not ask for inactive bodies if the issued interval has retired.
        auto issued=work.buildDemand;
        if(issued.tab){
            std::lock_guard<std::mutex> lock(state.mutex);
            issued=state.inactiveBuildDemand.Revalidate(issued,expected,revision,Clock::now());
        }
        const auto scope=issued.Scope();
        const auto extendedBuild=ReadExtendedBuild(*request,scope,scope==GWL_CONFIGURATION_ALL?GWL_MAX_TEMPLATES:1,current);
        buildReceived=Clock::now(); // read completion, not queue admission or later database publication
        buildDeferred=ConfigurationReadDeferred(extendedBuild);
        if(CaptureDeferred(extendedBuild)){
            std::lock_guard<std::mutex> lock(state.mutex);
            if(state.configurationRevision==revision&&state.managementRevision==revision&&gwl_contract::same_context(state.configurationContext,expected))
                state.configurationCadence.Deferred(true,buildReceived);
        }
        if(extendedBuild.disposition==ReadDisposition::Accepted)buildAdmissionRequest=request->request_id;
        const auto build=ProjectObservation<GWL_BuildRow>(extendedBuild,[](const auto& row){return row.build;});
        inactiveBuildTab=issued.tab;
        if(build.disposition==ReadDisposition::Accepted&&
           gwl_contract::scoped_build(scope,build.rows.data(),static_cast<uint32_t>(build.rows.size()))){
            const auto active=std::find_if(build.rows.begin(),build.rows.end(),[](const auto& row){return row.active.value!=0;});
            if(active!=build.rows.end()){
                buildScope.all=scope==GWL_CONFIGURATION_ALL;
                buildScope.stamp=buildStamp;buildScope.received=buildReceived;
                for(const auto& row:build.rows)buildScope.members|=uint32_t{1}<<row.index;
                observed=true;
                activeBuildTab=static_cast<int>(active->index)+1;
                // Drive the established coalesced public reference owners
                // before projection. Never require an already visible ID
                // to request the definitions needed to qualify it.
                const auto metadata=Configuration::BuildMetadata(extendedBuild.rows,extendedBuild.extensionCapabilities,scope,activeBuildTab,inactiveBuildTab,true);
                if(metadata.specializations){
                    GW2API::FetchProfessionInfoAsync(ch->profession);
                    const auto ids=GW2API::GetProfessionSpecIds(ch->profession);
                    if(!ids.empty())GW2API::FetchSpecDetailsAsync(ids);
                }
                if(!metadata.skills.empty()&&(ch->profession!="Revenant"||!metadata.legends.empty()))
                    GW2API::FetchSkillDetailsAsync(metadata.skills);
                if(!metadata.pets.empty()||!metadata.legends.empty()){
                    const auto catalog=PublicCatalog::Get();
                    if(std::any_of(metadata.pets.begin(),metadata.pets.end(),[&](uint32_t id){
                        return !PublicCatalog::FindPet(catalog->pets,id);}))GW2API::FetchPetsAsync();
                    if(std::any_of(metadata.legends.begin(),metadata.legends.end(),[&](uint32_t id){
                        return !PublicCatalog::FindLegend(catalog->legends,id);}))GW2API::FetchLegendsAsync();
                }
                const auto catalog=PublicCatalog::Get();
                const auto legendIdentifier=[&](uint32_t id){
                    const auto* legend=PublicCatalog::FindLegend(catalog->legends,id);
                    return legend&&legend->code==id?legend->apiId:std::string{};
                };
                const auto legendCode=[&](const std::string& id){return PublicCatalog::LegendCode(catalog->legends,id);};
                activeBuildDifferences=Configuration::BuildDifferences<GW2API>(*ch,*active);
                if(auto qualified=Configuration::ProjectExtendedBuildTab<GW2API>(extendedBuild.rows,
                    extendedBuild.extensionCapabilities,ch->profession,scope,activeBuildTab,legendIdentifier)){
                    Configuration::Persistence::CompareExtendedBuild(activeBuildDifferences,*ch,*qualified,legendCode);
                    projected=std::make_shared<const BuildTemplate>(std::move(*qualified));
                }
                buildFields=Configuration::Persistence::BuildFields(activeBuildTab,projected.get());
                if(inactiveBuildTab==activeBuildTab)inactiveBuildTab=0;
                if(inactiveBuildTab>0){
                    const auto row=std::find_if(build.rows.begin(),build.rows.end(),[&](const auto& candidate){
                        return static_cast<int>(candidate.index)+1==inactiveBuildTab;
                    });
                    if(row!=build.rows.end()){
                        inactiveBuildDifferences=Configuration::BuildDifferences<GW2API>(*ch,*row,false);
                        if(auto qualified=Configuration::ProjectExtendedBuildTab<GW2API>(extendedBuild.rows,
                            extendedBuild.extensionCapabilities,ch->profession,scope,inactiveBuildTab,legendIdentifier)){
                            Configuration::Persistence::CompareExtendedBuild(inactiveBuildDifferences,*ch,*qualified,legendCode);
                            projectedInactiveBuild=std::make_shared<const BuildTemplate>(std::move(*qualified));
                        }
                        const auto fields=Configuration::Persistence::BuildFields(inactiveBuildTab,projectedInactiveBuild.get(),false);
                        buildFields.insert(buildFields.end(),fields.begin(),fields.end());
                    }
                }
                // ALL is already acquired for an inactive inspection. Preserve
                // every independently qualified returned template, without
                // converting another inactive template into a current receipt.
                if(scope==GWL_CONFIGURATION_ALL)for(const auto& row:build.rows){
                    const int tab=static_cast<int>(row.index)+1;
                    if(tab==activeBuildTab||tab==inactiveBuildTab)continue;
                    if(auto body=Configuration::ProjectExtendedBuildTab<GW2API>(extendedBuild.rows,
                        extendedBuild.extensionCapabilities,ch->profession,scope,tab,legendIdentifier)){
                        const auto fields=Configuration::Persistence::BuildFields(tab,&*body,false);
                        buildFields.insert(buildFields.end(),fields.begin(),fields.end());
                    }
                }
            }
        }
    }
    if(bits&GWL_CAP_EQUIPMENT)if(const auto request=NewGameplayRequest(*sample)){
        equipmentAttempted=true;
        equipmentStamp=Cache::ObservationTime();
        auto issued=work.equipmentDemand;
        if(issued.tab){
            std::lock_guard<std::mutex> lock(state.mutex);
            issued=state.inactiveDemand.Revalidate(issued,expected,revision,Clock::now());
        }
        // A single equipment read supplies both configuration and instance
        // equivalence. ALL is necessary for cross-template equivalence; the
        // existing cadence and legacy active-only path remain unchanged.
        const auto scope=HasCapability(GWL_CAP_EQUIPMENT_INSTANCES)?GWL_CONFIGURATION_ALL:issued.Scope();
        const auto instanceGear=ReadEquipmentInstances(*request,scope,scope==GWL_CONFIGURATION_ALL?GWL_MAX_EQUIPMENT_ROWS:GWL_MAX_EQUIPMENT_ROWS/GWL_MAX_TEMPLATES,current);
        const auto extendedGear=ProjectObservation<GWL_ExtendedEquipmentRow>(instanceGear,[](const auto& row){return row.equipment;});
        if(instanceGear.disposition==ReadDisposition::Accepted&&scope==GWL_CONFIGURATION_ALL&&
           (instanceGear.extensionCapabilities&GWL_CAP_EQUIPMENT_INSTANCES)){
            projectedInstances=std::make_shared<const std::vector<GWL_EquipmentInstanceRow>>(instanceGear.rows);
            instancePositionsComplete=Configuration::CompleteEquipmentPositions(instanceGear.status,*projectedInstances);
            std::set<uint32_t> ids;
            for(const auto& instance:*projectedInstances){
                const auto& row=instance.equipment.appearance.equipment;
                if(row.state!=GWL_SLOT_OCCUPIED)continue;
                if(row.item_id.state==GWL_VALUE_KNOWN&&row.item_id.value)ids.insert(row.item_id.value);
                for(const auto& item:row.upgrades)if(item.state==GWL_VALUE_KNOWN&&item.value)ids.insert(item.value);
                for(const auto& item:row.infusions)if(item.state==GWL_VALUE_KNOWN&&item.value)ids.insert(item.value);
            }
            GW2API::FetchMissingItemDetailsAsync(std::vector<uint32_t>(ids.begin(),ids.end()));
        }
        equipmentReceived=Clock::now();
        equipmentDeferred=ConfigurationReadDeferred(extendedGear);
        if(CaptureDeferred(extendedGear)){
            std::lock_guard<std::mutex> lock(state.mutex);
            if(state.configurationRevision==revision&&state.managementRevision==revision&&gwl_contract::same_context(state.configurationContext,expected))
                state.configurationCadence.Deferred(false,equipmentReceived);
        }
        if(extendedGear.disposition==ReadDisposition::Accepted)equipmentAdmissionRequest=request->request_id;
        const auto gear=ProjectObservation<GWL_EquipmentAppearanceRow>(extendedGear,[](const auto& row){return row.appearance;});
        inactiveTab=issued.tab;
        if(gear.disposition==ReadDisposition::Accepted&&!gear.rows.empty()){
            const auto active=std::find_if(gear.rows.begin(),gear.rows.end(),[](const auto& row){return row.equipment.active.state==GWL_VALUE_KNOWN&&row.equipment.active.value;});
            if(active!=gear.rows.end()){
                equipmentScope.all=scope==GWL_CONFIGURATION_ALL;
                equipmentScope.stamp=equipmentStamp;equipmentScope.received=equipmentReceived;
                for(const auto& row:gear.rows)equipmentScope.members|=uint32_t{1}<<row.equipment.template_index;
                observed=true;
                const int tab=static_cast<int>(active->equipment.template_index)+1;
                activeTab=tab;
                if(inactiveTab==tab)inactiveTab=0;
                // Missing public definitions can otherwise prevent the row
                // from ever becoming visible enough to request its metadata.
                // Existing coalesced public owners handle all requests; the
                // next ordinary configuration poll re-evaluates the row.
                const auto metadata=Configuration::EquipmentMetadata(gear.rows,scope,tab,inactiveTab,true);
                GW2API::FetchMissingItemDetailsAsync(metadata.items);
                if(!metadata.stats.empty())GW2API::FetchItemStatDetailsAsync(metadata.stats);
                if(!metadata.skins.empty())GW2API::FetchSkinDetailsAsync(metadata.skins);
                for(const auto& appearance:gear.rows){
                    const auto& row=appearance.equipment;
                    const bool isActive=row.active.value!=0;
                    if(!isActive&&(inactiveTab<=0||static_cast<int>(row.template_index)+1!=inactiveTab))continue;
                    auto& observation=isActive?differences:inactiveDifferences;
                    Configuration::EquipmentDifferences(*ch,row,observation,isActive);
                    Configuration::ProtectChangedEquipmentSkin(*ch,row,observation,isActive,[](const EquipmentItem& item){
                        return Configuration::EffectiveRetrievedSkin(item,EquipmentCatalog::GetItemInfo);
                    });
                }
                if(auto qualified=Configuration::ProjectExtendedEquipmentTab<EquipmentCatalog>(extendedGear.rows,extendedGear.extensionCapabilities,*ch,scope,tab))
                    projectedEquipment=std::make_shared<const Character>(std::move(*qualified));
                equipmentFields=Configuration::Persistence::EquipmentFields(tab,projectedEquipment.get(),true,true);
                if(inactiveTab>0){
                    if(auto qualified=Configuration::ProjectExtendedEquipmentTab<EquipmentCatalog>(extendedGear.rows,extendedGear.extensionCapabilities,*ch,scope,inactiveTab))
                        projectedInactive=std::make_shared<const Character>(std::move(*qualified));
                    const auto fields=Configuration::Persistence::EquipmentFields(inactiveTab,projectedInactive.get(),false,true);
                    equipmentFields.insert(equipmentFields.end(),fields.begin(),fields.end());
                }
                // The ABI 1.7 operation already acquired the whole observed
                // scope. Admit every qualified configuration body through
                // the same typed persistence gate as active/selected tabs.
                if(scope==GWL_CONFIGURATION_ALL){
                    std::set<int> tabs;
                    for(const auto& row:gear.rows)tabs.insert(static_cast<int>(row.equipment.template_index)+1);
                    for(int other:tabs){
                        if(other==tab||other==inactiveTab)continue;
                        if(auto body=Configuration::ProjectExtendedEquipmentTab<EquipmentCatalog>(extendedGear.rows,
                            extendedGear.extensionCapabilities,*ch,scope,other)){
                            const auto fields=Configuration::Persistence::EquipmentFields(other,&*body,false,true);
                            equipmentFields.insert(equipmentFields.end(),fields.begin(),fields.end());
                        }
                    }
                }
            }
        }
    }
    const auto latest=current();
    if((!observed&&!buildAttempted&&!equipmentAttempted)||!latest||!gwl_contract::same_context(*latest,expected))return;
    // Persist under the existing credential/identity gate, without
    // holding the Live owner mutex across SQLite. Each domain uses
    // its actual read-start watermark. A stale or rejected receipt
    // cannot replace current API values.
    Cache::LiveConfigurationStore::Receipt buildReceipt,equipmentReceipt;
    std::vector<Cache::LiveConfigurationStore::Retained> configurationHistory;
    // Read protective history after the last applicable domain commit,
    // even when the attempted read has no fresh body.
    bool recoverHistory=buildAttempted||equipmentAttempted;
    {std::lock_guard<std::mutex> lock(state.mutex);
        recoverHistory=recoverHistory||state.configurationVersion!=version;}
    if(!buildFields.empty()||!equipmentFields.empty()||recoverHistory){
        NativeAccounts::LinkedAccount linked;
        linked.id=address.account;linked.generation=address.credentialGeneration;
        const auto stillCurrent=[&]{
            const auto fresh=current();
            return fresh&&gwl_contract::same_context(*fresh,expected);
        };
        NativeAccounts::CommitIfCharacterCurrent(linked,address,[&]{
            if(buildAttempted||!buildFields.empty())
                buildReceipt=Cache::LiveConfigurationStore::CaptureFields(state.storageRoot,address,buildStamp,buildFields,stillCurrent,
                    equipmentAttempted?nullptr:&configurationHistory);
            if(equipmentAttempted||(!buildAttempted&&recoverHistory))
                equipmentReceipt=Cache::LiveConfigurationStore::CaptureFields(state.storageRoot,address,equipmentStamp,equipmentFields,stillCurrent,&configurationHistory);
            instancesAdmitted=projectedInstances&&stillCurrent();
            return instancesAdmitted||!buildReceipt.fields.empty()||!equipmentReceipt.fields.empty()||!configurationHistory.empty();
        });
    }
    // Coverage is measured from this exact admitted transaction. A partial
    // projection is still authoritative for its independently observed fields.
    buildScope.selection=buildReceipt.Selection(Cache::LiveConfigurationStore::Kind::BuildSelection)>0;
    equipmentScope.selection=equipmentReceipt.Selection(Cache::LiveConfigurationStore::Kind::EquipmentSelection)>0;
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab){
        const auto bit=uint32_t{1}<<(tab-1);
        if((buildScope.members&bit)&&Configuration::Persistence::CompleteBuildFields(buildReceipt,tab,ch->profession))
            buildScope.complete|=bit;
        if((equipmentScope.members&bit)&&Configuration::Persistence::CompleteEquipmentFields<EquipmentCatalog>(equipmentReceipt,*ch,tab))
            equipmentScope.complete|=bit;
    }
    // Do not let a failed cache admission erase an already known
    // contradiction or promote API fallback to a verified match.
    // Keep only protective contradiction signals from the failed
    // receipt, never an apparent agreement or a fresh projection.
    if(projected){
        auto admitted=Configuration::Persistence::AdmittedBuild(*projected,buildReceipt);
        projected=admitted?std::make_shared<const BuildTemplate>(std::move(*admitted)):nullptr;
    }
    if(projectedInactiveBuild){
        auto admitted=Configuration::Persistence::AdmittedBuild(*projectedInactiveBuild,buildReceipt);
        projectedInactiveBuild=admitted?std::make_shared<const BuildTemplate>(std::move(*admitted)):nullptr;
    }
    if(projectedEquipment){
        auto admitted=Configuration::Persistence::AdmittedEquipment(*projectedEquipment,equipmentReceipt);
        projectedEquipment=admitted?std::make_shared<const Character>(std::move(*admitted)):nullptr;
    }
    if(projectedInactive){
        auto admitted=Configuration::Persistence::AdmittedEquipment(*projectedInactive,equipmentReceipt);
        projectedInactive=admitted?std::make_shared<const Character>(std::move(*admitted)):nullptr;
    }
    // Catalog resolution and historical reconstruction happen outside
    // the publication mutex. Only immutable resolved identities enter it.
    std::map<const EquipmentItem*,uint32_t> resolvedSkins;
    if(equipmentAttempted||!configurationHistory.empty()||recoverHistory)
        for(const auto& item:ch->equipment)
            if(item.tab>0&&!item.physical_supplement)
                resolvedSkins.emplace(&item,Configuration::EffectiveRetrievedSkin(item,EquipmentCatalog::GetItemInfo));
    const auto effectiveSkin=[&](const EquipmentItem& item){
        const auto it=resolvedSkins.find(&item);
        return it==resolvedSkins.end()?0u:it->second;
    };
    Configuration::BuildConflicts historicalBuildProtection;
    const auto companionCatalog=PublicCatalog::Get();
    Configuration::Persistence::RetainBuildProtection(historicalBuildProtection,*ch,configurationHistory,[&](const std::string& id){
        return PublicCatalog::LegendCode(companionCatalog->legends,id);
    });
    Configuration::EquipmentConflicts historicalProtection;
    Configuration::Persistence::RetainEquipmentBaseProtection(historicalProtection,*ch,configurationHistory);
    Configuration::Persistence::RetainEquipmentAttributeProtection(historicalProtection,*ch,configurationHistory);
    Configuration::Persistence::RetainDyeProtection(historicalProtection,*ch,configurationHistory,effectiveSkin);
    // Prepare independent receipt deltas against the immutable retrieved
    // generation before taking the publication mutex. The final merge alone
    // may touch the retained owner, after context/revision/demand checks.
    if(buildAttempted){
        Configuration::Persistence::RestrictBuildAgreement(activeBuildDifferences,buildReceipt,activeBuildTab,true);
        Configuration::Persistence::RestrictBuildAgreement(inactiveBuildDifferences,buildReceipt,inactiveBuildTab,false);
    }
    if(equipmentAttempted){
        differences=Configuration::Persistence::PrepareEquipmentReceipt(*ch,differences,equipmentReceipt,activeTab,true,projectedEquipment.get(),effectiveSkin);
        inactiveDifferences=Configuration::Persistence::PrepareEquipmentReceipt(*ch,inactiveDifferences,equipmentReceipt,inactiveTab,false,projectedInactive.get(),effectiveSkin);
    }
    auto baseline=std::make_shared<const Character>(*ch);
    int64_t sessionLogin=0;
    {
        std::lock_guard<std::mutex> activityLock(CharacterActivity::Mutex());
        sessionLogin=CharacterActivity::State().LastLogin({address.account,address.name});
    }
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto check=state.gameplay.Current(Clock::now());
    if(!check||!gwl_contract::same_context(check->wire,expected)||state.managementRevision!=revision)return;
    if(state.configurationVersion!=version){
        const auto compatible=Configuration::CompatibleRetrievedConfiguration(state.configurationBaseline.get(),*baseline,state.configurationConflicts);
        // Only comparison-derived protection belongs to the retrieved baseline.
        // An API publication must not clear a provider receipt or its age.
        const auto now=Clock::now();
        if(!compatible.build){
            state.configurationConflicts.build={};
            const bool activeFresh=RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::ActiveBuild,state.buildReceived,now);
            const bool inactiveFresh=RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::InactiveBuild,state.inactiveBuildReceived,now);
            // The other domain may be the only scheduled read, or this read
            // may be deferred. Reconcile already-current evidence rather
            // than waiting for another acquisition to restore its comparisons.
            if(!buildAttempted||buildDeferred)
                Configuration::Persistence::CompareCurrentBuild(state.configurationConflicts.build,*ch,
                    activeFresh?state.buildSelection:0,activeFresh?state.activeBuild.get():nullptr,
                    inactiveFresh?state.inactiveBuild.get():nullptr,[&](const std::string& id){
                        return PublicCatalog::LegendCode(companionCatalog->legends,id);
                    });
        }
        if(!compatible.equipment){
            state.configurationConflicts.equipment={};
            const bool activeFresh=RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::ActiveEquipment,state.equipmentReceived,now);
            const bool inactiveFresh=RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::InactiveEquipment,state.inactiveReceived,now);
            if(!equipmentAttempted||equipmentDeferred)
                Configuration::Persistence::CompareCurrentEquipment(state.configurationConflicts.equipment,*ch,
                    activeFresh?state.equipmentSelection:0,activeFresh?state.activeEquipment.get():nullptr,
                    inactiveFresh?state.inactiveEquipment.get():nullptr,effectiveSkin);
        }
        state.configurationBaseline=std::move(baseline);
        state.configurationVersion=version;
    }
    state.compatibilityVersion=0;state.compatibilityTarget.reset(); // comparison cache only
    // History only adds protection. Current receipt agreements and
    // dependency retirement below can settle the exact observed fields.
    state.configurationConflicts.build.selection.Reconcile(historicalBuildProtection.selection);
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)
        state.configurationConflicts.build.bodies[tab].Reconcile(historicalBuildProtection.bodies[tab]);
    // A deferral is not a new observation. Keep the previously admitted body,
    // marker and original receipt age; CurrentConfiguration still enforces
    // the hard age bound, identity, capability and revision fences.
    // The current job owns both domains. Publish a separate historical
    // projection from exact admitted receipts; Busy/no facts do not replace
    // any historical coordinate or advance its original observation stamp.
    RetainedConfigurationObservation* retainedOwner=nullptr;
    if(!buildReceipt.fields.empty()||!equipmentReceipt.fields.empty()||instancesAdmitted){
        for(auto it=state.retainedConfiguration.begin();it!=state.retainedConfiguration.end();)
            if(it->second.address.credentialGeneration!=address.credentialGeneration)
                it=state.retainedConfiguration.erase(it);
            else ++it;
        auto& retained=state.retainedConfiguration[address.Reference()];
        if(!CharacterIdentity::SameAddress(retained.address,address)||
           (sessionLogin>0&&retained.sessionLogin>0&&sessionLogin!=retained.sessionLogin))retained={};
        retained.address=address;
        if(sessionLogin>0)retained.sessionLogin=sessionLogin;
        if(!buildReceipt.fields.empty()||!equipmentReceipt.fields.empty()){
            auto history=retained.history?*retained.history:Configuration::Persistence::BrowsingHistory{};
            if(!buildReceipt.fields.empty())retained.buildScope.Observe(buildScope);
            if(!equipmentReceipt.fields.empty())retained.equipmentScope.Observe(equipmentScope);
            history.Observe(buildReceipt,buildStamp);
            history.Observe(equipmentReceipt,equipmentStamp);
            auto bodies=history.Project(ch->profession,[&](uint32_t code){
                const auto* legend=PublicCatalog::FindLegend(companionCatalog->legends,code);
                return legend&&legend->code==code?legend->apiId:std::string{};
            });
            retained.history=std::make_shared<const Configuration::Persistence::BrowsingHistory>(std::move(history));
            retained.bodies=std::make_shared<const Configuration::Persistence::BrowsingBodies>(std::move(bodies));
        }
        retainedOwner=&retained;
    }
    if(buildAttempted&&!buildDeferred){
        state.buildScope.Observe(buildScope);
        state.configurationConflicts.build.Reconcile(activeBuildTab,activeBuildDifferences,true);
        state.activeBuild=std::move(projected);state.buildReceived=buildReceived;++state.buildSerial;
        state.buildSelection=buildReceipt.Selection(Cache::LiveConfigurationStore::Kind::BuildSelection);
        if(state.inactiveBuildDemand.Admits(work.buildDemand.tab,work.buildDemand.generation,expected,revision,Clock::now())){
            state.inactiveBuildTab=inactiveBuildTab;
            state.configurationConflicts.build.Reconcile(inactiveBuildTab,inactiveBuildDifferences,false);
            state.inactiveBuild=std::move(projectedInactiveBuild);
            state.inactiveBuildReceived=buildReceived;++state.inactiveBuildSerial;
        }
    }
    if(equipmentAttempted&&!equipmentDeferred){
        state.equipmentScope.Observe(equipmentScope);
        state.configurationConflicts.equipment.Reconcile(activeTab,differences.body,differences.equipmentTab);
        state.activeEquipment=std::move(projectedEquipment);state.equipmentReceived=equipmentReceived;++state.equipmentSerial;
        state.equipmentSelection=equipmentReceipt.Selection(Cache::LiveConfigurationStore::Kind::EquipmentSelection);
        // A failed/unobserved response cannot replace the last qualified
        // body. The active marker is independently observed.
        if(retainedOwner&&(state.activeEquipment||state.equipmentSelection>0||instancesAdmitted)){
            auto& retained=*retainedOwner;
            retained.serial=state.equipmentSerial;
            if(instancesAdmitted){
                retained.instances=projectedInstances;retained.instanceObservedUs=equipmentStamp;
                retained.instancePositionsComplete=instancePositionsComplete;
                retained.instanceContext=expected;retained.instanceReceived=equipmentReceived;
            }
            if(state.equipmentSelection>0){
                if(retained.body&&retained.body->active_equipment_tab!=state.equipmentSelection){
                    retained.body.reset();retained.observedUs=0;
                }
                retained.selection=state.equipmentSelection;retained.selectionObservedUs=equipmentStamp;
            }
            if(state.activeEquipment){
                if(retained.selection>0&&retained.selection!=state.activeEquipment->active_equipment_tab){
                    retained.selection=0;retained.selectionObservedUs=0;
                }
                retained.body=state.activeEquipment;retained.observedUs=equipmentStamp;
            }
        }
        // Active-only preflight does not acquire, refresh or erase a
        // separately demanded body. A completed obsolete demand cannot publish.
        if(state.inactiveDemand.Admits(work.equipmentDemand.tab,work.equipmentDemand.generation,expected,revision,Clock::now())){
            state.inactiveTab=inactiveTab;
            state.configurationConflicts.equipment.Reconcile(inactiveTab,inactiveDifferences.body,inactiveDifferences.equipmentTab);
            state.inactiveEquipment=std::move(projectedInactive);
            state.inactiveReceived=equipmentReceived;
        }
    }
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)
        if(historicalProtection.BodyProtected(tab))
            state.configurationConflicts.equipment.bodies[tab].RetainProtection(*historicalProtection.BodyFor(tab));
    using H=FailurePolicy::HostAdmission;
    const auto admission=[&](uint64_t bit,uint64_t request,H outcome){
        if(!request)return;
        state.failures.ReportAdmission(bit,request,outcome);
        if(outcome==H::NoFacts||outcome==H::Withheld)
            TraceRead(state,outcome==H::NoFacts?DS::HostNoFacts:DS::HostWithheld,bit,
                GWL_Request{sizeof(GWL_Request),0,request,expected},GWL_OK);
    };
    admission(GWL_CAP_BUILD,buildAdmissionRequest,!buildReceipt.fields.empty()?H::Admitted:buildFields.empty()?H::NoFacts:H::Withheld);
    admission(GWL_CAP_EQUIPMENT,equipmentAdmissionRequest,!equipmentReceipt.fields.empty()?H::Admitted:equipmentFields.empty()?H::NoFacts:H::Withheld);
}
// Public geography metadata runs on the existing owned location job, after
// the companion lease returns. A batch is independent of roster acquisition.
void RetireUndemandedMapNames(Owner& state,std::set<uint32_t>& ids){
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto now=Clock::now();
    const auto sample=state.gameplay.Current(now);
    const auto wanted=sample&&state.snapshot.active&&state.snapshot.enabled&&!state.snapshot.BlocksGameplay()&&
        !state.manualPending&&!state.loadingCharacter?
        state.location.KnownMaps(*sample,state.managementRevision,now):std::set<uint32_t>{};
    for(auto it=ids.begin();it!=ids.end();){
        if(!wanted.count(*it)){state.mapNames.ReleaseUnstarted(*it);it=ids.erase(it);}
        else ++it;
    }
}
void ResolveMapNames(Owner& state,std::set<uint32_t> ids){
    RetireUndemandedMapNames(state,ids);
    if(ids.empty())return;
    std::map<uint32_t,std::string> names;
    try{
        const auto path=Storage::Paths(state.storageRoot).PublicCache();
        if(!state.storageRoot.empty()&&std::filesystem::exists(path)){
            std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
            Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](auto& db){
                for(auto id:ids){
                    const auto facts=Geography::Read(db,Geography::Scope{"map",id,0});
                    for(const auto& entry:facts)
                        if(entry.fact.kind=="map"&&entry.fact.map==id&&entry.fact.name&&
                           !entry.fact.name->empty()&&entry.fact.name->size()<=1024)
                            names[id]=*entry.fact.name;
                }
            });
        }
    }catch(...){}
    // Publish local names before any network wait; public metadata never
    // publishes or extends a character-location receipt.
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.mapNames.Publish(ids,names);
    }
    std::set<uint32_t> missing;
    for(auto id:ids)if(!names.count(id))missing.insert(id);
    RetireUndemandedMapNames(state,missing);
    if(missing.empty())return;
    Background::Checkpoint();
    for(auto it=missing.begin();it!=missing.end();){
        std::string query;
        std::set<int64_t> batch;
        while(it!=missing.end()&&batch.size()<RefreshEngine::PublicBulkIdLimit){
            if(!query.empty())query+=",";
            query+=std::to_string(*it);batch.insert(*it++);
        }
        const auto response=Skinventory::HttpClient::GetEx("https://api.guildwars2.com/v2/maps?lang=en&ids="+query);
        if(response.status_code!=200&&response.status_code!=206)continue;
        const auto rows=nlohmann::json::parse(response.body,nullptr,false);
        if(!rows.is_array()||rows.size()>batch.size())continue;
        const auto normalized=PublicSource::Normalize("map",&batch,rows,[](const nlohmann::json& row){
            return *Geography::NumericIndex(nlohmann::json::array({row})).begin();
        },[](const nlohmann::json& row){return row;});
        std::map<uint32_t,std::string> acquired;
        for(const auto& row:normalized.rows){
            if(row.contains("name")&&row["name"].is_string()){
                const auto id=row.at("id").get<uint32_t>();
                if(batch.count(id))acquired.emplace(id,row["name"].get<std::string>());
            }
        }
        Background::Checkpoint();
        std::lock_guard<std::mutex> lock(state.mutex);
        state.mapNames.Publish(ids,acquired);
    }
}
void ScheduleLocation(Owner& state){
    const auto now=Clock::now();
    std::optional<LocationDemand::Issued> work;
    std::set<uint32_t> metadata;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if(state.locationPending||state.loadingCharacter||state.manualPending||
           state.snapshot.BlocksGameplay()||!state.snapshot.active||!state.snapshot.enabled||
           !(state.snapshot.capabilities&GWL_CAP_CHARACTER_LOCATION))return;
        const auto sample=state.gameplay.Current(now);
        if(!sample)return;
        const auto admission=state.failures.Admission(GWL_CAP_CHARACTER_LOCATION,now);
        if(admission==GWL_INCOMPATIBLE_LAYOUT||admission==GWL_INCOMPATIBLE_SHARED_LAYOUT)return;
        if(admission==GWL_OK)work=state.location.Issue(*sample,state.managementRevision,now);
        // Cached maps may need metadata even when the five-second provider
        // cadence does not admit another roster read.
        if(!work&&!state.mapMetadataPending)metadata=state.mapNames.Claim(state.location.KnownMaps(*sample,state.managementRevision,now),now);
        if(!work&&metadata.empty())return;
        state.locationPending=true;
    }
    const auto finish=[&state]{
        std::lock_guard<std::mutex> lock(state.mutex);
        state.locationAcquiring=false;state.locationPending=false;
    };
    Background::Workers().Launch([&state,work,metadata=std::move(metadata),finish]() mutable{
        if(work){
            const auto current=[&]()->std::optional<GWL_Context>{
                const auto sample=CurrentGameplay();
                if(!sample)return {};
                std::lock_guard<std::mutex> lock(state.mutex);
                if(state.manualPending||state.loadingCharacter||
                   !state.location.Admits(*work,*sample,state.managementRevision,Clock::now()))return {};
                return sample->wire;
            };
            const auto sample=CurrentGameplay();
            const auto issued=sample&&current()?NewGameplayRequest(*sample):std::nullopt;
            if(!issued){finish();return;}
            const auto bindings=NativeAccounts::ObservedCharacterBindings(sample->address,GWL_MAX_ROSTER);
            if(!CharacterIdentity::AdmittedBinding(bindings,sample->address.name,sample->address.binding)){
                finish();return;
            }
            bool admitted=false;
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                if(!state.manualPending&&!state.loadingCharacter&&
                   state.location.Admits(*work,*sample,state.managementRevision,Clock::now())){
                    state.locationAcquiring=true;admitted=true;
                }
            }
            if(!admitted){finish();return;}
            const auto result=ReadOnWorker<GWL_LocationRow>(GWL_CAP_CHARACTER_LOCATION,*issued,current,
                [&](Manager& manager){return manager.ReadLocations(*issued,GWL_MAX_ROSTER,current);});
            const auto bindingRevision=NativeAccounts::SelectionRevision();
            const auto currentBindings=NativeAccounts::ObservedCharacterBindings(sample->address,GWL_MAX_ROSTER);
            {
                std::lock_guard<std::mutex> lock(state.mutex);
                state.locationAcquiring=false;
                const auto observed=Clock::now();
                const auto latest=state.gameplay.Current(observed);
                const auto revision=NativeAccounts::SelectionRevision();
                if(latest&&revision==bindingRevision&&revision.ready&&revision.credentials==latest->address.credentialGeneration&&
                   !state.manualPending&&!state.loadingCharacter&&!state.snapshot.BlocksGameplay()&&state.snapshot.enabled&&state.snapshot.active&&
                   !state.failures.SharedSuspended()&&state.location.Admits(*work,*latest,state.managementRevision,observed)){
                    if(CaptureDeferred(result))state.location.Deferred(*work,*latest,state.managementRevision,observed);
                    else state.location.Publish(*work,*latest,state.managementRevision,
                        result.disposition==ReadDisposition::Accepted?result.rows:std::vector<GWL_LocationRow>{},
                        bindings,currentBindings,observed);
                    if(!state.mapMetadataPending)metadata=state.mapNames.Claim(state.location.KnownMaps(*latest,state.managementRevision,observed),observed);
                }
            }
        }
        if(!metadata.empty()){
            {std::lock_guard<std::mutex> lock(state.mutex);state.mapMetadataPending=true;}
            const auto done=[&state]{std::lock_guard<std::mutex> lock(state.mutex);state.mapMetadataPending=false;};
            Background::Workers().Launch([&state,metadata=std::move(metadata),done]{ResolveMapNames(state,metadata);done();},done);
        }
        finish();
    },finish);
}
void ScheduleConfiguration(Owner& state){
    const auto work=ClaimConfiguration(state,GWL_CAP_BUILD|GWL_CAP_EQUIPMENT);
    if(!work)return;
    const auto finish=[&state]{FinishConfiguration(state);};
    Background::Workers().Launch([&state,work,finish]{
        RunConfiguration(state,*work);finish();
    },finish);
}
}
void RefreshConfigurationBeforeApi(const CharacterIdentity::Address& target,bool build,bool equipment) noexcept{
    try{
        auto* state=owner.Peek();if(!state)return;
        const auto work=ClaimConfiguration(*state,(build?GWL_CAP_BUILD:0)|(equipment?GWL_CAP_EQUIPMENT:0),&target);
        if(!work)return; // existing acquisition may already own the claim
        const auto finish=[state]{FinishConfiguration(*state);};
        Background::Workers().Launch([state,work,finish]{
            RunConfiguration(*state,*work);finish();
        },finish);
    }catch(...){}
}
std::optional<RetainedConfigurationObservation> RetainedConfigurationForDisplay(const Character& ch){
    const auto address=NativeAccounts::ResolveCharacterAddress(ch.account_name,ch.name);
    if(!address)return {};
    const auto identity=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
    if(!identity||!(*identity==address->binding.evidence))return {};
    const CharacterActivity::Key key{address->account,address->name};
    const auto gameplay=CurrentGameplay();
    const bool active=gameplay&&CharacterIdentity::SameAddress(gameplay->address,*address);
    int64_t login=0;
    {
        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
        const auto& activity=CharacterActivity::State();
        login=active?activity.LastLogin(key):activity.InactiveLiveSession(key,address->binding);
        if(!active&&!login)return {};
    }
    auto* state=owner.Peek();if(!state)return {};
    std::unique_lock<std::mutex> lock(state->mutex);
    if(!state->snapshot.enabled)return {};
    const auto it=state->retainedConfiguration.find(address->Reference());
    if(it==state->retainedConfiguration.end()||
       !CharacterIdentity::SameAddress(it->second.address,*address)||
       (!active&&!it->second.Eligible(*address,login)))return {};
    auto result=it->second;
    lock.unlock();
    if(result.sessionLogin>0&&login>0&&result.sessionLogin!=login){
        result.history.reset();result.bodies.reset();
    }
    const auto apiUs=ch.api_observed_us[CharacterScopes::Index(CharacterScopes::Tabs)];
    if(result.history){
        const auto builds=ch.api_observed_us[CharacterScopes::Index(CharacterScopes::Builds)];
        const auto& rows=result.history->rows;
        if(std::any_of(rows.begin(),rows.end(),[&](const auto& r){
            return !RefreshEngine::PreferInGame(r.observedUs,Cache::LiveConfigurationStore::Build(r.field.kind)?builds:apiUs);
        })){
            auto selected=std::make_shared<Configuration::Persistence::BrowsingHistory>(*result.history);
            selected->Select(ch);
            const auto catalog=PublicCatalog::Get();
            auto projection=selected->Project(ch.profession,[&](uint32_t code){
                const auto* legend=PublicCatalog::FindLegend(catalog->legends,code);
                return legend&&legend->code==code?legend->apiId:std::string{};
            });
            result.history=selected;
            result.bodies=std::make_shared<const Configuration::Persistence::BrowsingBodies>(std::move(projection));
        }
    }
    const auto eligible=[&](int64_t stamp){
        return (!login||RetainedConfigurationObservation::StampEligible(stamp,login))&&
            RefreshEngine::PreferInGame(stamp,apiUs);
    };
    if(!eligible(result.observedUs)){
        result.body.reset();result.observedUs=0;
    }
    if(!eligible(result.selectionObservedUs)){
        result.selection=0;result.selectionObservedUs=0;
    }
    // All independent configuration facts use the same session admission.
    // Inventory reconciles physical ownership separately.
    if(!eligible(result.instanceObservedUs)){
        result.instances.reset();result.instanceObservedUs=0;result.instancePositionsComplete=false;
    }
    return result;
}
ConfigurationEvidence DisplayConfiguration(const Character& ch,uint64_t version){
    ConfigurationEvidence result;result.browsing=true;
    const auto address=NativeAccounts::ResolveCharacterAddress(ch.account_name,ch.name);
    const auto identity=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
    if(!address||!identity||!(*identity==address->binding.evidence))return result;
    result=CurrentConfiguration(ch.account_name,ch.name,version);
    result.browsing=true;
    if(const auto retained=RetainedConfigurationForDisplay(ch)){
        result.profession=retained->address.binding.evidence.profession;
        result.browsingBodies=retained->bodies;
        // Preserve the accepted independent instance projection as a fallback
        // for a template whose typed field receipt has no admitted body.
        if(!result.equipmentSerial&&!result.equipmentSelection&&!result.activeEquipment&&!result.equipmentInstances&&
           (retained->body||retained->selection||retained->instances))
            AttachRetainedEquipmentDisplay(result,*retained);
    }
    return result;
}
void ResolveRetainedEquipmentDisplay(const Character& ch,int tab,ConfigurationEvidence& evidence){
    ProjectRetainedEquipmentForDisplay<EquipmentCatalog>(ch,tab,evidence);
}
ConfigurationEvidence CurrentConfiguration(const std::string& account,const std::string& name,uint64_t version){
    ConfigurationEvidence result;
    auto* state=owner.Peek();if(!state)return result;
    std::unique_lock<std::mutex> lock(state->mutex);
    if(state->failures.SharedSuspended()||state->snapshot.BlocksGameplay()||
       !state->snapshot.active||!state->snapshot.enabled)return result;
    // Acquire the immutable API snapshot outside the Live owner lock. A
    // frame may reuse an exact compatibility result until the next publication.
    uint64_t snapshotVersion=0;
    std::shared_ptr<const std::vector<Character>> characters;
    if(version!=state->configurationVersion&&version!=state->compatibilityVersion){
        lock.unlock();
        characters=GW2API::GetCharactersWithRevision(snapshotVersion);
        lock.lock();
    }
    if(state->failures.SharedSuspended()||state->snapshot.BlocksGameplay()||
       !state->snapshot.active||!state->snapshot.enabled)return result;
    const auto now=Clock::now();
    const auto sample=state->gameplay.Current(now);
    const auto credentials=NativeAccounts::SelectionRevision();
    if(!ConfigurationContextMatches(sample,account,name,credentials.ready,credentials.credentials,
        state->configurationContext,state->managementRevision,state->configurationRevision))return result;
    Configuration::RetrievedCompatibility compatible{true,true};
    if(version!=state->configurationVersion){
        if(version!=state->compatibilityVersion){
            if(characters&&snapshotVersion==version){
                const auto target=std::find_if(characters->begin(),characters->end(),[&](const Character& row){
                    return row.account_name==account&&row.name==name;
                });
                state->compatibilityTarget=target==characters->end()?nullptr:std::shared_ptr<const Character>(characters,&*target);
                state->compatibility=target==characters->end()?Configuration::RetrievedCompatibility{}:
                    Configuration::CompatibleRetrievedConfiguration(state->configurationBaseline.get(),*target,state->configurationConflicts);
                state->compatibilityVersion=version;
            }
        }
        // If the API generation has already advanced again, the caller still
        // receives current Live facts. Do not reuse comparisons to another body.
        compatible=version==state->compatibilityVersion?state->compatibility:Configuration::RetrievedCompatibility{};
    }
    const auto& conflicts=state->configurationConflicts;
    result.profession=sample->address.binding.evidence.profession;
    const auto suspended=state->failures.Suspended();
    const bool freshBuild=!(suspended&GWL_CAP_BUILD)&&
        RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::ActiveBuild,state->buildReceived,now);
    const bool freshInactiveBuild=!(suspended&GWL_CAP_BUILD)&&
        RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::InactiveBuild,state->inactiveBuildReceived,now);
    const bool demandedBuild=state->inactiveBuildTab>0&&state->inactiveBuildTab==state->inactiveBuildDemand.tab&&
        state->inactiveBuildDemand.Matches(sample->wire,state->managementRevision,now);
    result.PublishBuild(freshBuild,freshInactiveBuild,demandedBuild,state->buildSerial,state->inactiveBuildSerial,
        state->buildSelection,state->activeBuild,state->inactiveBuildTab,state->inactiveBuild,
        compatible.build?conflicts.build:Configuration::BuildConflicts{});
    const bool freshEquipment=!(suspended&GWL_CAP_EQUIPMENT)&&
        RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::ActiveEquipment,state->equipmentReceived,now);
    const bool freshInactive=!(suspended&GWL_CAP_EQUIPMENT)&&
        RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::InactiveEquipment,state->inactiveReceived,now);
    const bool demanded=state->inactiveTab>0&&state->inactiveTab==state->inactiveDemand.tab&&
        state->inactiveDemand.Matches(sample->wire,state->managementRevision,now);
    result.PublishEquipment(freshEquipment,freshInactive,demanded,state->equipmentSerial,state->equipmentSelection,
        state->activeEquipment,state->inactiveTab,state->inactiveEquipment,
        compatible.equipment?conflicts.equipment:Configuration::EquipmentConflicts{});
    if(result.activeEquipment){
        const auto it=state->retainedConfiguration.find(sample->address.Reference());
        if(it!=state->retainedConfiguration.end()&&it->second.body==result.activeEquipment&&
           CharacterIdentity::SameAddress(it->second.address,sample->address))
            result.equipmentObservedUs=it->second.observedUs;
    }
    if(!(suspended&GWL_CAP_EQUIPMENT)){
        const auto it=state->retainedConfiguration.find(sample->address.Reference());
        if(it!=state->retainedConfiguration.end()&&it->second.instances&&
           CharacterIdentity::SameAddress(it->second.address,sample->address)&&
           gwl_contract::same_context(it->second.instanceContext,sample->wire)&&
           RefreshEngine::LiveObservationFresh(RefreshEngine::LiveReadScope::ActiveEquipment,it->second.instanceReceived,now)){
            result.equipmentInstances=it->second.instances;
            result.instanceObservedUs=it->second.instanceObservedUs;
        }
    }
    const auto target=version==state->compatibilityVersion?state->compatibilityTarget:nullptr;
    lock.unlock();
    // Only derived comparison protection is recomputed against changed API
    // inputs. Immutable current receipts, serials and expiry stay untouched.
    if(target&&target->profession==result.profession){
        if(!compatible.build&&(result.activeBuild||result.inactiveBuild||result.buildSelection)){
            const auto catalog=PublicCatalog::Get();
            Configuration::Persistence::CompareCurrentBuild(result.buildConflicts,*target,
                result.buildSelection,result.activeBuild.get(),result.inactiveBuild.get(),
                [&](const std::string& id){return PublicCatalog::LegendCode(catalog->legends,id);});
        }
        if(!compatible.equipment&&(result.activeEquipment||result.inactiveEquipment||result.equipmentSelection))
            Configuration::Persistence::CompareCurrentEquipment(result.equipmentConflicts,*target,
                result.equipmentSelection,result.activeEquipment.get(),result.inactiveEquipment.get(),
                [](const EquipmentItem& item){return Configuration::EffectiveRetrievedSkin(item,EquipmentCatalog::GetItemInfo);});
    }
    return result;
}
bool InitializingFor(const std::string& account,const std::string& character){
    auto* state=owner.Peek();if(!state)return false;
    const auto credentials=NativeAccounts::SelectionRevision();
    if(!credentials.ready)return false;
    std::lock_guard<std::mutex> lock(state->mutex);
    const bool initializing=!state->activationFinished&&!state->loadingCharacter&&
        ((!state->prepared&&state->snapshot.busy)||(state->prepared&&state->snapshot.enabled&&state->snapshot.installed));
    return state->gameplay.AwaitingActivation(account,character,credentials.credentials,initializing,Clock::now());
}
CharacterScopes::LiveCoverage ConfigurationCoverage(const CharacterIdentity::Address& address,
    const Character* retrieved,CoverageUse use){
    namespace S=CharacterScopes;
    S::LiveCoverage result;
    if(use==CoverageUse::Retrieval&&InitializingFor(address.account,address.name)){
        result.pending=S::Builds|S::Tabs;
        return result;
    }
    std::shared_ptr<const std::vector<Character>> characters;
    if(!retrieved){
        uint64_t version=0;characters=GW2API::GetCharactersWithRevision(version);
        if(characters)for(const auto& row:*characters)
            if(row.account_name==address.account&&row.name==address.name){retrieved=&row;break;}
    }
    Character seed;
    if(!retrieved){
        seed.account_name=address.account;seed.name=address.name;
        seed.created=address.binding.evidence.created;seed.profession=address.binding.evidence.profession;
        seed.race=address.binding.evidence.race;retrieved=&seed;
    }
    const auto identity=CharacterIdentity::Normalize({retrieved->created,retrieved->profession,retrieved->race});
    if(retrieved->account_name!=address.account||retrieved->name!=address.name||
       !identity||!(*identity==address.binding.evidence))return result;
    // Never hold activity and provider locks together. The same identity,
    // binding, credential and session fences govern browsing and scheduling.
    int64_t inactiveLogin=0;
    if(use==CoverageUse::Retrieval){
        std::lock_guard<std::mutex> activityLock(CharacterActivity::Mutex());
        inactiveLogin=CharacterActivity::State().InactiveLiveSession({address.account,address.name},address.binding);
    }
    auto* state=owner.Peek();if(!state)return result;
    std::lock_guard<std::mutex> lock(state->mutex);
    const auto now=Clock::now();
    if(inactiveLogin&&state->snapshot.enabled){
        const auto credentials=NativeAccounts::SelectionRevision();
        const auto active=state->gameplay.Current(now);
        if(credentials.ready&&credentials.credentials==address.credentialGeneration&&
           (!active||!CharacterIdentity::SameAddress(active->address,address))){
            const auto it=state->retainedConfiguration.find(address.Reference());
            if(it!=state->retainedConfiguration.end())return it->second.Coverage(address,inactiveLogin,*retrieved).At(CharacterActivity::Now());
        }
    }
    if(state->failures.SharedSuspended()||state->snapshot.BlocksGameplay()||
       !state->snapshot.active||!state->snapshot.enabled)return result;
    const auto sample=state->gameplay.Current(now);
    const auto credentials=NativeAccounts::SelectionRevision();
    if(!sample||!CharacterIdentity::SameAddress(sample->address,address)||
       !ConfigurationContextMatches(sample,address.account,address.name,credentials.ready,credentials.credentials,
        state->configurationContext,state->managementRevision,state->configurationRevision))return result;
    const auto suspended=state->failures.Suspended();
    const auto qualify=[&](S::Scope scope,uint64_t capability,const Configuration::Persistence::ScopeReceipt& receipt,
        RefreshEngine::LiveReadScope readScope){
        if(suspended&capability)return;
        if(use==CoverageUse::Gameplay&&!RefreshEngine::LiveObservationFresh(readScope,receipt.received,now))return;
        if(use==CoverageUse::Retrieval&&(state->configurationPending&capability))result.pending|=scope;
        Configuration::Persistence::ApplyCoverage(result,*retrieved,scope,receipt,false);
    };
    qualify(S::Builds,GWL_CAP_BUILD,state->buildScope,RefreshEngine::LiveReadScope::ActiveBuild);
    qualify(S::Tabs,GWL_CAP_EQUIPMENT,state->equipmentScope,RefreshEngine::LiveReadScope::ActiveEquipment);
    // Physical ownership and the other independently retrieved character
    // scopes are not supplied by configuration receipts.
    return result.At(CharacterActivity::Now());
}
void DemandInactiveEquipment(const std::string& account,const std::string& name,int tab) noexcept{
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES))return;
    try{if(auto* state=owner.Peek()){
        const auto now=Clock::now();
        std::lock_guard<std::mutex> lock(state->mutex);
        const auto sample=state->gameplay.Current(now);
        const auto credentials=NativeAccounts::SelectionRevision();
        if(!ConfigurationTargetMatches(sample,account,name,credentials.ready,credentials.credentials)||
           !state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay())return;
        if(state->inactiveDemand.Renew(tab,sample->wire,state->managementRevision,now)){
            state->inactiveEquipment.reset();state->inactiveReceived={};
            state->inactiveTab=state->inactiveDemand.tab;
        }
        configurationVisibility.equipmentSeen=state->inactiveDemand.tab>0;
    }}catch(...){}
}
void DemandInactiveBuild(const std::string& account,const std::string& name,int tab) noexcept{
    if(tab<0||tab>static_cast<int>(GWL_MAX_TEMPLATES))return;
    try{if(auto* state=owner.Peek()){
        const auto now=Clock::now();
        std::lock_guard<std::mutex> lock(state->mutex);
        const auto sample=state->gameplay.Current(now);
        const auto credentials=NativeAccounts::SelectionRevision();
        if(!ConfigurationTargetMatches(sample,account,name,credentials.ready,credentials.credentials)||
           !state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay())return;
        if(!tab){
            if(state->inactiveBuildDemand.Cancel()){
                state->inactiveBuild.reset();state->inactiveBuildReceived={};
            }
            return;
        }
        if(state->inactiveBuildDemand.Renew(tab,sample->wire,state->managementRevision,now)){
            state->inactiveBuild.reset();state->inactiveBuildReceived={};
            state->inactiveBuildTab=state->inactiveBuildDemand.tab;
        }
        configurationVisibility.buildSeen=state->inactiveBuildDemand.tab>0;
    }}catch(...){}
}
ConfigurationDemandFrame::ConfigurationDemandFrame(const bool& visible) noexcept:windowVisible(visible){configurationVisibility.Begin();locationSeen=false;}
ConfigurationDemandFrame::~ConfigurationDemandFrame(){
    const auto retire=configurationVisibility.End(windowVisible);
    if(!windowVisible||!locationSeen){
        try{if(auto* state=owner.Peek()){std::lock_guard<std::mutex> lock(state->mutex);state->location.Retire();}}catch(...){}
    }
    if(retire.build||retire.equipment){
        try{if(auto* state=owner.Peek()){
            std::lock_guard<std::mutex> lock(state->mutex);
            if(retire.build&&state->inactiveBuildDemand.Cancel()){
                state->inactiveBuild.reset();state->inactiveBuildReceived={};
            }
            if(retire.equipment&&state->inactiveDemand.Cancel()){
                state->inactiveEquipment.reset();state->inactiveReceived={};
            }
        }}catch(...){}
    }
}
bool ConfigurationConflict(const std::string& account,const std::string& name,uint64_t version){
    const auto evidence=CurrentConfiguration(account,name,version);
    return evidence.buildConflicts.Conflict()||evidence.equipmentConflicts.Conflict();
}
void CancelLocationDemand() noexcept{
    try{if(auto* state=owner.Peek()){std::lock_guard<std::mutex> lock(state->mutex);state->location.Cancel();}}catch(...){}
}
std::string CharacterLocation(const std::string& account,const std::string& name){
    auto* state=owner.Peek();if(!state||!HasCapability(GWL_CAP_CHARACTER_LOCATION))return {};
    const auto bindingRevision=NativeAccounts::SelectionRevision();
    const auto sample=CurrentGameplay();
    const auto target=NativeAccounts::ResolveObservedCharacter(name);
    if(!sample||!target||target->account!=account||target->account!=sample->address.account||
       target->credentialGeneration!=sample->address.credentialGeneration)return {};
    std::lock_guard<std::mutex> lock(state->mutex);
    const auto now=Clock::now();
    if(state->manualPending||state->loadingCharacter||state->failures.Admission(GWL_CAP_CHARACTER_LOCATION,now)==GWL_INCOMPATIBLE_LAYOUT||state->snapshot.BlocksGameplay()||!state->snapshot.active||
       !state->snapshot.enabled||!(state->snapshot.capabilities&GWL_CAP_CHARACTER_LOCATION)||
       !state->gameplay.Matches(sample->wire,now))return {};
    const auto registry=NativeAccounts::SelectionRevision();
    if(!(registry==bindingRevision)||!registry.ready||registry.credentials!=target->credentialGeneration)return {};
    state->location.Renew(*target,*sample,state->managementRevision,now);
    locationSeen=true;
    return state->mapNames.Label(state->location.Map(*target,*sample,state->managementRevision,now));
}
void ObserveGameplay(const std::optional<CharacterIdentity::Address>& address,const std::string& name,
    uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization,bool manualPending) noexcept{
    try{
        if(auto* state=owner.Peek()){
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                const auto revision=NativeAccounts::SelectionRevision();
                state->manualPending=manualPending;
                if(manualPending)state->location.Cancel();
                const auto beforeCredentials=state->gameplay.Diagnostics();
                state->gameplay.ReconcileCredentials(revision.credentials);
                TraceInvalidation(*state,beforeCredentials,DS::CredentialsChanged);
                if(state->failures.SharedSuspended()){state->location.Cancel();return;}
                if(!revision.ready||!address||revision.credentials!=address->credentialGeneration){
                    const auto before=state->gameplay.Diagnostics();
                    state->gameplay.Invalidate();TraceInvalidation(*state,before,DS::RegistryUnready);state->location.Cancel();return;
                }
                const auto now=Clock::now();
                const auto before=state->gameplay.Diagnostics();
                bool newAcquisitionSession=false;
                state->gameplay.Observe(address,name,map,profession,race,specialization,now,&newAcquisitionSession);
                if(newAcquisitionSession){const auto cooling=state->failures.Cooling(now);state->failures.RecoverGameplay();
                    TraceLifecycle(*state,DS::SessionEstablished,cooling&~state->failures.Cooling(now));}
                else if(state->gameplay.Diagnostics().generation!=before.generation)TraceLifecycle(*state,DS::ContextRequalified);
                else TraceInvalidation(*state,before,DS::IdentityInvalidated);
                const auto sample=state->gameplay.Current(now);
                if(sample)state->location.Reconcile(*sample,state->managementRevision,now);
                else state->location.Cancel();
            }
            ScheduleConfiguration(*state);
            ScheduleLocation(*state);
        }
    }catch(...){InvalidateGameplay();}
}
void InvalidateGameplay() noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);const auto before=state->gameplay.Diagnostics();
        state->gameplay.Invalidate();TraceInvalidation(*state,before,DS::IdentityInvalidated);state->location.Cancel();
    }}catch(...){}
}
void InvalidateChangedGameplay(const std::string& name,uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization) noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        const auto before=state->gameplay.Diagnostics();state->gameplay.InvalidateChanged(name,map,profession,race,specialization);
        TraceInvalidation(*state,before,state->gameplay.Diagnostics().acquisitionBound?DS::ContextInvalidated:DS::IdentityInvalidated);
        if(!state->gameplay.Ready(Clock::now()))state->location.Cancel();
    }}catch(...){}
}
std::optional<GameplayContext::Sample> CurrentGameplay(){
    if(Background::Workers().Stopping())return {};
    auto* state=owner.Peek();if(!state)return {};
    std::optional<GameplayContext::Sample> sample;
    uint64_t managementRevision=0;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(state->failures.SharedSuspended()||!state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay())return {};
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
    if(state->failures.SharedSuspended()||!state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay()||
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
    if(!state->snapshot.active||!state->snapshot.enabled||state->snapshot.BlocksGameplay())return {};
    return state->gameplay.Request(expected,Clock::now());
}
bool HasCapability(uint64_t capability) noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        // Fast Load stays routed to the advertised provider even when
        // suspended: a blocked manual action must not fall through to legacy.
        const auto blocked=FailurePolicy::WithExtensions(state->failures.Suspended())&~GWL_CAP_FAST_LOAD;
        return capability&&state->snapshot.active&&state->snapshot.enabled&&!state->snapshot.BlocksGameplay()&&
            (state->snapshot.capabilities&capability)==capability&&!(blocked&capability);
    }}catch(...){}
    return false;
}
bool CanAcquire(uint64_t capability) noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        return capability&&state->snapshot.active&&state->snapshot.enabled&&!state->snapshot.BlocksGameplay()&&
            (state->failures.Available(state->snapshot.capabilities,Clock::now())&capability)==capability;
    }}catch(...){}
    return false;
}
GWL_Status ManualLoad(const GameplayContext::Sample& approved,const CharacterIdentity::Address& target){
    if(target.account!=approved.address.account||
       target.credentialGeneration!=approved.address.credentialGeneration||
       target.name==approved.address.name)return GWL_INELIGIBLE;
    auto* state=owner.Peek();
    if(!state||!HasCapability(GWL_CAP_FAST_LOAD))return GWL_UNAVAILABLE;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(state->failures.SharedSuspended())return GWL_INCOMPATIBLE_SHARED_LAYOUT;
    }
    CaptureQueue::Lease capture(state->capture,GWL_CAP_FAST_LOAD,false);
    if(!capture)return GWL_BUSY;
    const auto roster=NewGameplayRequest(approved);
    const auto action=NewGameplayRequest(approved);
    if(!roster||!action)return GWL_CONTEXT_CHANGED;
    uint64_t managementRevision=0;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(state->snapshot.BlocksGameplay()||state->loadingCharacter||state->locationAcquiring||!state->manager)return GWL_BUSY;
        state->location.Cancel();
        if(!state->gameplay.Matches(approved.wire,Clock::now()))return GWL_CONTEXT_CHANGED;
        const auto admission=state->failures.Claim(GWL_CAP_FAST_LOAD,Clock::now());
        if(admission!=GWL_OK)return admission;
        state->loadingCharacter=true;managementRevision=state->managementRevision;
    }
    struct Finish {
        Owner& state;uint64_t revision;
        ~Finish(){
            std::lock_guard<std::mutex> lock(state.mutex);
            state.loadingCharacter=false;
            if(state.managementRevision==revision)state.failures.Finish(GWL_CAP_FAST_LOAD,GWL_BUSY,Clock::now());
        }
    } finish{*state,managementRevision};
    const auto current=[&]()->std::optional<GWL_Context>{
        const auto sample=CurrentGameplay();
        if(!sample||!CharacterIdentity::SameAddress(approved.address,sample->address))return {};
        const auto verified=NativeAccounts::ResolveObservedCharacter(target.name);
        if(!verified||!CharacterIdentity::SameAddress(target,*verified))return {};
        return sample->wire;
    };
    const auto status=state->manager->ManualLoad(*roster,*action,target.name,current);
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(state->managementRevision!=managementRevision)return status;
        const auto now=Clock::now();
        // A successful explicit submission may itself trigger a context
        // transition. Preserve its receipt, but never count a stale failure.
        state->failures.Finish(GWL_CAP_FAST_LOAD,
            status==GWL_OK||state->gameplay.Matches(approved.wire,now)?status:GWL_CONTEXT_CHANGED,now);
        if(state->failures.SharedSuspended())state->gameplay.Invalidate();
    }
    return status;
}
void ReportAdmission(uint64_t capability,const GWL_Request& request,FailurePolicy::HostAdmission outcome) noexcept{
    try{if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        if(state->gameplay.Matches(request.context,Clock::now())){
            state->failures.ReportAdmission(capability,request.request_id,outcome);
            if(outcome==FailurePolicy::HostAdmission::Withheld||outcome==FailurePolicy::HostAdmission::NoFacts)
                TraceRead(*state,outcome==FailurePolicy::HostAdmission::Withheld?DS::HostWithheld:DS::HostNoFacts,capability,request,GWL_OK);
        }
    }}catch(...){}
}
Snapshot Status(){
    if(auto* state=owner.Peek()){
        std::lock_guard<std::mutex> lock(state->mutex);
        const auto revision=NativeAccounts::SelectionRevision();
        const auto before=state->gameplay.Diagnostics();state->gameplay.ReconcileCredentials(revision.credentials);
        TraceInvalidation(*state,before,DS::CredentialsChanged);
        auto view=state->snapshot;
        view.accountEstablished=state->gameplay.AccountEstablished(revision.credentials);
        view.gameplayReady=revision.ready&&view.accountEstablished&&state->gameplay.Ready(Clock::now());
        view.sharedLayoutSuspended=state->failures.SharedSuspended();
        view.suspendedCapabilities=FailurePolicy::WithExtensions(state->failures.Suspended())&view.capabilities;
        view.coolingCapabilities=FailurePolicy::WithExtensions(state->failures.Cooling(Clock::now()))&view.capabilities;
        view.degradedOperations=state->failures.Degraded()&view.capabilities;
        view.acceptedOperations=state->failures.Accepted()&view.capabilities;
        view.operationHealth=state->failures.Entries();
        return view;
    }
    Snapshot view;view.message="Companion storage unavailable.";return view;
}
Diagnostic::Snapshot DiagnosticHistory(){
    Diagnostic::Snapshot view;
    if(auto* state=owner.Peek()){
        {std::lock_guard<std::mutex> lock(state->mutex);
            view.captured=Clock::now();view.history=state->diagnosticHistory;
            const auto g=state->gameplay.Diagnostics();
            view.generation=g.generation;view.sampled=g.sampled;view.sampledValid=g.valid;
            view.acquisitionBound=g.acquisitionBound;view.management=state->managementRevision;
            view.cooling=state->failures.Cooling(view.captured);view.pending=state->configurationPending;
            view.manualPending=state->manualPending;view.loading=state->loadingCharacter;
            const auto& entries=state->failures.Entries();
            for(size_t i=0;i<entries.size();++i)if(entries[i].inFlight)view.inFlight|=uint64_t{1}<<i;
        }
        view.waiting=state->capture.WaitingMask();
    }
    return view;
}
Snapshot DiagnosticStatus(){
    auto view=Status();
    auto* state=owner.Peek();if(!state||!view.enabled||!view.active||!view.gameplayReady)return view;
    const auto sample=CurrentGameplay();if(!sample)return view;
    const auto now=Clock::now();
    const auto permitted=view.capabilities&~view.suspendedCapabilities;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if(!state->gameplay.Matches(sample->wire,now))return view;
        const bool same=state->configurationRevision==state->managementRevision&&gwl_contract::same_context(state->configurationContext,sample->wire);
        const auto add=[&](uint64_t bit,RefreshEngine::LiveReadScope scope,Clock::time_point received,bool body){
            const bool current=same&&body&&RefreshEngine::LiveObservationFresh(scope,received,now);
            view.continuity.Add(bit,(view.capabilities&bit)!=0,current,current&&(permitted&bit),same&&now-state->configurationDemandSince>=std::chrono::seconds(RefreshEngine::LiveObservationSeconds(scope)));
        };
        add(GWL_CAP_BUILD,RefreshEngine::LiveReadScope::ActiveBuild,state->buildReceived,state->buildSelection>0||bool(state->activeBuild));
        add(GWL_CAP_EQUIPMENT,RefreshEngine::LiveReadScope::ActiveEquipment,state->equipmentReceived,state->equipmentSelection>0||bool(state->activeEquipment));
        if(view.capabilities&GWL_CAP_CHARACTER_LOCATION)view.continuity.Merge(state->location.Diagnostic(*sample,state->managementRevision,now));
    }
    view.captureWaiting=state->capture.WaitingMask();
    view.continuity.Merge(NativeAccounts::LiveObservationStatus(sample->wire,sample->address,permitted,now));
    view.continuity.Merge(VaultLiveObservationStatus(sample->wire,sample->address.account,(permitted&GWL_CAP_INDEPENDENT_VAULT)!=0,(permitted&GWL_CAP_VAULT)!=0,now));
    return view;
}
bool Submit(Action action,const Approval& approved) noexcept{
    try{
        auto* state=owner.Peek();if(!state)return false;
        switch(action){
        case Action::Check:return Schedule(*state,Work::Check,{},false);
        case Action::Install:return Schedule(*state,Work::Install,approved,false);
        case Action::ImportManual:return Schedule(*state,Work::ImportManual,{},false);
        case Action::OpenFolder:return Schedule(*state,Work::OpenFolder,{},false);
        case Action::Remove:return Schedule(*state,Work::Remove,{},false);
        case Action::Enable:return Schedule(*state,Work::Enable,{},false);
        case Action::Disable:return Schedule(*state,Work::Disable,{},false);
        }
    }catch(...){}
    return false;
}
Observation<GWL_ExtendedBuildRow> ReadExtendedBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ExtendedBuildRow>(GWL_CAP_BUILD,issued,current,[&](Manager& manager){return manager.ReadExtendedBuild(issued,scope,capacity,current);});
}
Observation<GWL_EquipmentInstanceRow> ReadEquipmentInstances(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_EquipmentInstanceRow>(GWL_CAP_EQUIPMENT,issued,current,[&](Manager& manager){return manager.ReadEquipmentInstances(issued,scope,capacity,current);});
}
Observation<GWL_ExtendedEquipmentRow> ReadExtendedEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ExtendedEquipmentRow>(GWL_CAP_EQUIPMENT,issued,current,[&](Manager& manager){return manager.ReadExtendedEquipment(issued,scope,capacity,current);});
}
Observation<GWL_BoundItemRow> ReadBoundInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_BoundItemRow>(GWL_CAP_INVENTORY,issued,current,[&](Manager& manager){return manager.ReadBoundInventory(issued,capacity,current);});
}
Observation<GWL_BoundItemRow> ReadBoundSharedInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_BoundItemRow>(GWL_CAP_SHARED_INVENTORY,issued,current,[&](Manager& manager){return manager.ReadBoundSharedInventory(issued,capacity,current);});
}
Observation<GWL_BoundItemRow> ReadBoundBank(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_BoundItemRow>(GWL_CAP_BANK,issued,current,[&](Manager& manager){return manager.ReadBoundBank(issued,capacity,current);});
}
Observation<GWL_AchievementPage> ReadAchievements(const GWL_Request& issued,const GWL_AchievementQuery& query,const CurrentContext& current){
    return ReadOnWorker<GWL_AchievementPage>(GWL_CAP_ACHIEVEMENTS,issued,current,[&](Manager& manager){return manager.ReadAchievements(issued,query,current);});
}
Observation<VaultReadRow> ReadVaultSelected(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,const CurrentContext& current){
    return ReadOnWorker<VaultReadRow>(GWL_CAP_VAULT,issued,current,[&](Manager& manager){return manager.ReadVaultSelected(issued,expected,current);});
}
Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_BuildRow>(GWL_CAP_BUILD,issued,current,[&](Manager& manager){return manager.ReadBuild(issued,scope,capacity,current);});
}
Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_EquipmentRow>(GWL_CAP_EQUIPMENT,issued,current,[&](Manager& manager){return manager.ReadEquipment(issued,scope,capacity,current);});
}
Observation<GWL_EquipmentAppearanceRow> ReadAppearance(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_EquipmentAppearanceRow>(GWL_CAP_EQUIPMENT,issued,current,[&](Manager& manager){return manager.ReadAppearance(issued,scope,capacity,current);});
}
Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ItemRow>(GWL_CAP_INVENTORY,issued,current,[&](Manager& manager){return manager.ReadInventory(issued,capacity,current);});
}
Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ItemRow>(GWL_CAP_SHARED_INVENTORY,issued,current,[&](Manager& manager){return manager.ReadSharedInventory(issued,capacity,current);});
}
Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ItemRow>(GWL_CAP_BANK,issued,current,[&](Manager& manager){return manager.ReadBank(issued,capacity,current);});
}
Observation<GWL_ArmoryRow> ReadArmory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_ArmoryRow>(GWL_CAP_LEGENDARY_ARMORY,issued,current,[&](Manager& manager){return manager.ReadArmory(issued,capacity,current);});
}
Observation<GWL_MaterialRow> ReadMaterials(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_MaterialRow>(GWL_CAP_MATERIALS,issued,current,[&](Manager& manager){return manager.ReadMaterials(issued,capacity,current);});
}
Observation<GWL_CollectionRow> ReadCollections(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_CollectionRow>(GWL_CAP_COLLECTIONS,issued,current,[&](Manager& manager){return manager.ReadCollections(issued,capacity,current);});
}
Observation<GWL_WalletRow> ReadWallet(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_WalletRow>(GWL_CAP_WALLET,issued,current,[&](Manager& manager){return manager.ReadWallet(issued,capacity,current);});
}
Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_VaultRow>(GWL_CAP_VAULT,issued,current,[&](Manager& manager){return manager.ReadVault(issued,expected,capacity,current);});
}
Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current){
    return ReadOnWorker<GWL_PetRow>(GWL_CAP_RANGER_PETS,issued,current,[&](Manager& manager){return manager.ReadPets(issued,capacity,current);});
}
void ShutdownAfterDrain() noexcept{
    auto* state=owner.Peek();if(!state)return;
    {std::lock_guard<std::mutex> lock(state->mutex);state->location.Cancel();}
    try{if(state->manager)state->manager->Shutdown();}
    catch(...){LifecycleLog::Mark("Live companion retained until process exit");}
    owner.Release();
}
}

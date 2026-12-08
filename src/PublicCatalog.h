#pragma once
#include "PublicCatalogCache.h"
#include "AdditionalCatalogStore.h"
#include "Geography.h"
#include "UntrustedInput.h"
#include "ArenaNetTransport.h"
#include "BackgroundWorkers.h"
#include "AutoRefreshPolicy.h"
#include "RefreshEngine.h"
#include "GW2API.h"
#include <memory>
#include <atomic>

namespace AlterEgo::PublicCatalog {
inline std::mutex stateMutex;
inline std::shared_ptr<const Snapshot> state=std::make_shared<const Snapshot>();
inline std::atomic<bool> vaultBusy{false};
inline std::string vaultStatus;
inline std::map<std::string,std::string> status;
inline std::set<std::string> busy;
inline std::shared_ptr<const Snapshot> Get() {
    std::lock_guard<std::mutex> lock(stateMutex);return state;
}
inline void Publish(Database::Connection& db) {
    auto next=std::make_shared<const Snapshot>(Read(db));
    std::lock_guard<std::mutex> lock(stateMutex);state=std::move(next);
}
template<class F> inline void WithDb(const std::string& root,F action) {
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    auto path=Storage::Paths(root).PublicCache();std::filesystem::create_directories(path.parent_path());
    Cache::WithPublicCache(path,Database::Connection::OpenMode::Create,std::move(action));
}
// Shared canonical storage; acquisition qualification is independent.
inline bool CommitAdditionalCatalog(const std::string& root,const std::string& dataset,const Json& index,const Json& rows,int64_t observedUs,bool stable=true,bool retainCoverage=false){
    bool accepted=false;Background::Checkpoint();
    WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);
        accepted=AdditionalCatalog::Store(db,dataset,index,rows,observedUs,stable,nullptr,false,retainCoverage);tx.Commit();Publish(db);});
    return accepted;
}
inline void Load(const std::string& root) {
    {std::lock_guard<std::mutex> lock(stateMutex);state=std::make_shared<const Snapshot>();vaultStatus.clear();status.clear();busy.clear();}
    try{WithDb(root,[](auto& db){
        Publish(db);
        const auto now=Cache::ReferenceSnapshotTime();
        for(const auto& failure:Cache::PublicRetry::Read(db))
            RefreshEngine::RestoreMetadataFailure(failure.dataset,failure.id,Cache::PublicRetry::Remaining(failure.stamp,now,Retry));
    });}catch(...){}
}
// Busy ownership already suppresses duplicate work while a request runs.
// A policy pause is not a failed API attempt, just as unload is not.
inline bool ManualRetrieval(){return ApiActivity::CurrentReason()==ApiActivity::Reason::Manual;}
inline bool RetrievalAllowed(bool manual=ManualRetrieval()){
    return AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog);
}
inline bool RetrievalPaused(bool manual=ManualRetrieval()){return Background::Workers().Stopping()||!RetrievalAllowed(manual);}
// Persist the original attempt time only after a non-cancelled outcome.
class DatasetAttempt {
    std::string root_,dataset_;DatasetAttemptEvidence evidence_;bool enabled_;
public:
    DatasetAttempt(const std::string& root,const std::string& dataset,bool enabled=true)
        :root_(root),dataset_(dataset+"_attempt"),enabled_(enabled){}
    DatasetAttempt(const DatasetAttempt&)=delete;
    DatasetAttempt& operator=(const DatasetAttempt&)=delete;
    ~DatasetAttempt(){Finish();}
    // A shared broker reports only the original completed transport clock,
    // never a queue admission, cached row or another dataset's index request.
    void ObserveAt(int64_t started) noexcept {
        if(enabled_)evidence_.ObserveAt(started);
    }
    void Observe(const Skinventory::HttpResponse& reply,int64_t started) noexcept {
        if(enabled_)evidence_.Observe(reply,started);
    }
    void Deferred() noexcept {if(enabled_)evidence_.Deferred();}
    bool Observed() const noexcept {return evidence_.Observed();}
    bool NeutralExit() const noexcept {return evidence_.NeutralExit();}
    void Finish() noexcept {
        if(!enabled_||!Observed())return;enabled_=false;
        try{
            if(Background::Workers().Stopping())return;
            WithDb(root_,[&](auto& db){
                if(Background::Workers().Stopping())return;
                if(evidence_.Record(db,dataset_))Publish(db);
            });
        }catch(...){}
    }
};
inline Json Fetch(const std::string& path,DatasetAttempt* attempt=nullptr) {
    Background::Checkpoint();
    if(!RetrievalAllowed()){
        if(attempt)attempt->Deferred();
        if(!attempt)throw Background::Cancelled{};
        throw std::runtime_error("Public API retrieval paused");
    }
    const auto started=Now();
    auto r=ArenaNet::Get(path);
    Background::Checkpoint();
    if(attempt)attempt->Observe(r,started);
    if(r.Neutral()){
        if(!attempt&&!RetrievalAllowed())throw Background::Cancelled{};
        throw std::runtime_error("Public API retrieval deferred");
    }
    if(!PublicSource::ResponseStatusForRequest(r.status_code,path))throw std::runtime_error("Public API HTTP "+std::to_string(r.status_code));
    return Untrusted::Parse(r.body,Untrusted::PublicApi);
}
inline void CommitUpgrades(const std::string& root,const std::set<uint32_t>& ids,const Json& rows,const Cache::ItemRequestStamps& stamps) {
    std::lock_guard<std::mutex> publication(Cache::ItemPublicationMutex());
    Background::Checkpoint();auto accepted=Json::array();
    WithDb(root,[&](auto& db){Database::Transaction tx(db);StoreUpgrades(db,ids,rows,Now(),&stamps,&accepted);tx.Commit();Publish(db);});
    GW2API::AdoptPublicItems(accepted);
}
inline void CommitIncrementalItems(const std::string& root,const std::set<uint32_t>& index,
                                   const Json& rows,bool discover,bool refresh,const Cache::ItemRequestStamps& stamps) {
    std::lock_guard<std::mutex> publication(Cache::ItemPublicationMutex());
    Background::Checkpoint();auto accepted=Json::array();
    WithDb(root,[&](auto& db){Database::Transaction tx(db);StoreIncrementalItems(db,index,rows,discover,refresh,Now(),&stamps,&accepted);tx.Commit();Publish(db);});
    GW2API::AdoptPublicItems(accepted);
}
inline void CompleteCheck(const std::string& root,const std::string& dataset) {
    WithDb(root,[&](auto& db){Mark(db,dataset,Now());Publish(db);});
}
inline void IncompleteCheck(const std::string& root,const std::string& dataset,int64_t stamp,bool retainCoverage=false){
    if(retainCoverage)return;
    WithDb(root,[&](auto& db){CatalogReadiness(db,dataset,stamp,false);Publish(db);});
}
template<class Id,class Identify>
std::optional<std::set<Id>> TrySourceIndex(const std::string& path,Identify identify,DatasetAttempt* attempt=nullptr){
    try{
        const auto raw=Fetch(path,attempt);
        if(!raw.is_array()||raw.empty())return std::nullopt;
        std::set<Id> ids;for(const auto& value:raw)ids.insert(identify(value));return ids;
    }catch(const std::exception&){return std::nullopt;}
}
template<class Id,class Identify>
bool StableIndex(const std::string& path,const std::optional<std::set<Id>>& opened,Identify identify,DatasetAttempt* attempt=nullptr){
    if(!opened)return false;
    return TrySourceIndex<Id>(path,identify,attempt)==opened;
}
inline bool RefreshVault(const std::string& root,bool manual) {
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return false;
    auto old=Get();if(!Due(old->vault,old->vaultAttempt,Now(),manual)||vaultBusy.exchange(true))return false;
    {std::lock_guard<std::mutex> lock(stateMutex);vaultStatus="Refreshing...";}
    return Background::Workers().Launch([root,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        DatasetAttempt attempt(root,"public_vault");
        const std::string path="/v2/wizardsvault/objectives";
        auto index=TrySourceIndex<uint32_t>(path,Id,&attempt);const auto stamp=Cache::ReferenceSnapshotTime();
        auto normalized=NormalizeObjectives(Fetch(path+"?ids=all",&attempt),index?&*index:nullptr);
        const bool complete=normalized.complete&&StableIndex(path,index,Id,&attempt);
        auto rows=normalized.rows.empty()?std::map<uint32_t,Objective>{}:ParseObjectives(normalized.rows);
        Background::Checkpoint();
        WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StoreObjectives(db,rows,stamp/1000000,complete,stamp,Cache::ObservationWriteOrigin::Live,attempt.NeutralExit());tx.Commit();Publish(db);});
        attempt.Finish();
        {std::lock_guard<std::mutex> lock(stateMutex);vaultStatus=complete?"Up to date":"Partial refresh; cached data retained";}
        vaultBusy=false;
    },[]{std::lock_guard<std::mutex> lock(stateMutex);vaultStatus=Background::Workers().Stopping()?"Refresh cancelled":"Refresh failed; cached data retained";vaultBusy=false;});
}
inline bool BeginDataset(const std::string& name,bool manual,bool initialRequired=false) {
    std::lock_guard<std::mutex> lock(stateMutex);
    // Missing initial data is not consent to automatic network retrieval.
    (void)initialRequired;
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return false;
    if(!DatasetDue(*state,name,Now(),manual)||!busy.insert(name).second)return false;
    status[name]="Refreshing...";
    return true;
}
inline void EndDataset(const std::string& name,bool ok) {
    std::lock_guard<std::mutex> lock(stateMutex);busy.erase(name);
    status[name]=ok?"Up to date":Background::Workers().Stopping()?"Refresh cancelled":"Refresh failed; cached data retained";
}
inline std::string DatasetStatus(const std::string& name) {
    std::lock_guard<std::mutex> lock(stateMutex);
    auto it=status.find(name);return it==status.end()?std::string{}:it->second;
}
inline void RefreshPets(const std::string& root,bool manual=false,bool initialRequired=false) {
    if(!BeginDataset("public_pets",manual,initialRequired))return;
    Background::Workers().Launch([root,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        DatasetAttempt attempt(root,"public_pets");
        const std::string path="/v2/pets";auto index=TrySourceIndex<uint32_t>(path,Id,&attempt);const auto stamp=Cache::ReferenceSnapshotTime();
        auto normalized=NormalizePets(Fetch(path+"?ids=all",&attempt),index?&*index:nullptr);
        const bool complete=normalized.complete&&StableIndex(path,index,Id,&attempt);
        auto rows=normalized.rows.empty()?std::vector<Pet>{}:ParsePets(normalized.rows);
        Background::Checkpoint();
        WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StorePets(db,rows,stamp/1000000,complete,stamp,Cache::ObservationWriteOrigin::Live,attempt.NeutralExit());tx.Commit();Publish(db);});
        attempt.Finish();
        EndDataset("public_pets",complete);
    },[]{EndDataset("public_pets",false);});
}
inline void RefreshLegends(const std::string& root,bool manual=false,bool initialRequired=false) {
    if(!BeginDataset("public_legends",manual,initialRequired))return;
    Background::Workers().Launch([root,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        DatasetAttempt attempt(root,"public_legends");
        const std::string path="/v2/legends",version=std::string("&v=")+LegendSchema;
        auto index=TrySourceIndex<std::string>(path+"?lang=en"+version,SourceStringId,&attempt);
        const auto stamp=Cache::ReferenceSnapshotTime();
        auto raw=Fetch(path+"?ids=all"+version,&attempt);
        if(!raw.is_array())throw std::runtime_error("Invalid legend envelope");
        std::set<uint32_t> swaps;
        for(const auto& row:raw)try{swaps.insert(Id(row.at("swap")));}catch(const std::exception&){}
        const std::vector<uint32_t> swapIds(swaps.begin(),swaps.end());
        auto skills=GW2API::AcquireLegendSwapSkills(swapIds,manual);
        auto normalized=NormalizeLegends(raw,skills,index?&*index:nullptr);
        const bool complete=normalized.complete&&skills.size()==swapIds.size()&&StableIndex(path+"?lang=en"+version,index,SourceStringId,&attempt);
        auto rows=normalized.rows.empty()?std::vector<Legend>{}:ParseLegends(normalized.rows,skills);
        Background::Checkpoint();
        WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StoreLegends(db,rows,stamp/1000000,complete,stamp,Cache::ObservationWriteOrigin::Live,attempt.NeutralExit());tx.Commit();Publish(db);});
        // Names/icons come from the committed canonical skill projection.
        // Template identity remains the schema-pinned legend code.
        attempt.Finish();
        EndDataset("public_legends",complete);
    },[]{EndDataset("public_legends",false);});
}
// No caller is registered until the dataset is qualified. Only explicit
// visible demand can request one dataset; never enumerate these on startup.
inline bool RefreshAdditionalCatalog(const std::string& root,const std::string& dataset,bool visible,bool manual=false){
    const auto& spec=AdditionalCatalog::Spec(dataset);
    if(!AdditionalCatalog::DemandAllowed(spec,visible,manual,AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog)))return false;
    const auto key=AdditionalCatalog::OwnerKey(dataset);
    if(!BeginDataset(key,manual))return false;
    return Background::Workers().Launch([root,dataset,key,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        DatasetAttemptEvidence evidence;
        auto record=[&]{
            if(!evidence.Observed())return;
            WithDb(root,[&](auto& db){
                if(Background::Workers().Stopping())return;
                if(evidence.Record(db,key+"_attempt"))Publish(db);
            });
        };
        Background::CompletedAttempt attempt([]{return Background::Workers().Stopping();},record);
        auto fetched=AdditionalCatalog::Acquire(dataset,[&](const std::string& path){
            const auto started=Now();
            auto r=ArenaNet::Get(path);
            Background::Checkpoint();
            evidence.Observe(r,started);
            if(r.Neutral())throw std::runtime_error("Additional public API retrieval deferred");
            if(!PublicSource::ResponseStatusForRequest(r.status_code,path))throw std::runtime_error("Additional public API HTTP "+std::to_string(r.status_code));
            if(r.body.size()>16u*1024u*1024u)throw std::runtime_error("Additional public response exceeds limit");
            return Untrusted::Parse(r.body,Untrusted::PublicApi);
        },[]{return Cache::ObservationTime();},[]{Background::Checkpoint();});
        (void)CommitAdditionalCatalog(root,dataset,fetched.index,fetched.rows,fetched.stamp,fetched.complete,evidence.NeutralExit());
        if(fetched.complete)attempt.Dismiss();
        EndDataset(key,fetched.complete);
    },[key]{EndDataset(key,false);});
}
// Explicit consumer demand only; no startup enumeration or render-path I/O.
inline bool RefreshGeographyScope(const std::string& root,const Geography::Scope& scope,bool visible,bool manual=false){
    if(!visible||!RetrievalAllowed(manual))return false;
    const auto key="geography_"+scope.Key();
    {std::lock_guard<std::mutex> lock(stateMutex);if(!busy.insert(key).second)return false;status[key]="Refreshing...";}
    return Background::Workers().Launch([root,scope,key,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        bool due=false;
        WithDb(root,[&](auto& db){const auto previous=Geography::ReadState(db,scope);due=Due(previous.complete?previous.success/1000000:0,Fresh(db,key+"_attempt"),Now(),manual,Geography::Month);});
        if(!due||RetrievalPaused(manual)){EndDataset(key,true);return;}
        DatasetAttemptEvidence evidence;
        auto record=[&]{if(evidence.Observed()&&!Background::Workers().Stopping())WithDb(root,[&](auto& db){evidence.Record(db,key+"_attempt");});};
        Background::CompletedAttempt attempt([]{return Background::Workers().Stopping();},record);
        Background::Checkpoint();const auto stamp=Cache::ReferenceSnapshotTime();
        auto response=ArenaNet::Get(scope.Path());
        Background::Checkpoint();evidence.Observe(response,stamp/1000000);if(response.Neutral()&&RetrievalPaused(manual))throw Background::Cancelled{};
        if(response.Neutral())throw std::runtime_error("Geography retrieval deferred");
        if(response.status_code!=200||response.body.size()>16u*1024u*1024u)throw std::runtime_error("Geography HTTP response unavailable or oversized");
        auto projection=Geography::Normalize(scope,Untrusted::Parse(response.body,Untrusted::PublicApi));
        Background::Checkpoint();WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);Geography::Store(db,scope,projection,stamp);tx.Commit();});
        if(projection.complete)attempt.Dismiss();else attempt.Finish();
        EndDataset(key,projection.complete);
    },[key]{EndDataset(key,false);});
}
inline std::string VaultStatus(){std::lock_guard<std::mutex> lock(stateMutex);return vaultStatus;}
} // namespace AlterEgo::PublicCatalog

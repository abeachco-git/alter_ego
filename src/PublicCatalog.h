#pragma once
#include "PublicCatalogCache.h"
#include "AdditionalCatalogStore.h"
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
inline bool CommitAdditionalCatalog(const std::string& root,const std::string& dataset,const Json& index,const Json& rows,int64_t observedUs,bool stable=true){
    bool accepted=false;Background::Checkpoint();
    WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);
        accepted=AdditionalCatalog::Store(db,dataset,index,rows,observedUs,stable);tx.Commit();Publish(db);});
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
    std::string root_,dataset_;int64_t started_;bool armed_,manual_;
public:
    DatasetAttempt(const std::string& root,const std::string& dataset,bool enabled=true)
        :root_(root),dataset_(dataset+"_attempt"),started_(Now()),armed_(enabled),manual_(ManualRetrieval()){}
    DatasetAttempt(const DatasetAttempt&)=delete;
    DatasetAttempt& operator=(const DatasetAttempt&)=delete;
    ~DatasetAttempt(){Finish();}
    void Finish() noexcept {
        if(!armed_)return;armed_=false;
        try{
            if(RetrievalPaused(manual_))return;
            WithDb(root_,[&](auto& db){
                if(RetrievalPaused(manual_))return;
                MarkAttempt(db,dataset_,started_);Publish(db);
            });
        }catch(...){}
    }
};
inline Json Fetch(const std::string& path) {
    Background::Checkpoint();
    if(!RetrievalAllowed())throw Background::Cancelled{};
    auto r=ArenaNet::Get(path);
    Background::Checkpoint();
    if(!r.attempted&&!RetrievalAllowed())throw Background::Cancelled{};
    if(r.status_code!=200)throw std::runtime_error("Public API HTTP "+std::to_string(r.status_code));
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
inline void RefreshVault(const std::string& root,bool manual) {
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
    auto old=Get();if(!Due(old->vault,old->vaultAttempt,Now(),manual)||vaultBusy.exchange(true))return;
    {std::lock_guard<std::mutex> lock(stateMutex);vaultStatus="Refreshing...";}
    Background::Workers().Launch([root,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        DatasetAttempt attempt(root,"public_vault");
        auto rows=ParseObjectives(Fetch("/v2/wizardsvault/objectives?ids=all"));
        Background::Checkpoint();
        WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StoreObjectives(db,rows,Now());tx.Commit();Publish(db);});
        attempt.Finish();
        {std::lock_guard<std::mutex> lock(stateMutex);vaultStatus="Up to date";}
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
        auto rows=ParsePets(Fetch("/v2/pets?ids=all"));
        Background::Checkpoint();
        WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StorePets(db,rows,Now());tx.Commit();Publish(db);});
        attempt.Finish();
        EndDataset("public_pets",true);
    },[]{EndDataset("public_pets",false);});
}
inline void RefreshLegends(const std::string& root,bool manual=false,bool initialRequired=false) {
    if(!BeginDataset("public_legends",manual,initialRequired))return;
    Background::Workers().Launch([root,manual]{
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        DatasetAttempt attempt(root,"public_legends");
        auto raw=Fetch(std::string("/v2/legends?ids=all&v=")+LegendSchema);
        if(!raw.is_array()||raw.empty())throw std::runtime_error("Empty legend API");
        std::set<uint32_t> swaps;
        for(const auto& row:raw)swaps.insert(Id(row.at("swap")));
        const std::vector<uint32_t> swapIds(swaps.begin(),swaps.end());
        auto skills=GW2API::AcquireLegendSwapSkills(swapIds,manual);
        if(skills.size()!=swapIds.size())throw std::runtime_error("Incomplete verified legend swap skills");
        auto rows=ParseLegends(raw,skills);
        Background::Checkpoint();
        WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StoreLegends(db,rows,Now());tx.Commit();Publish(db);});
        // Names/icons come from the committed canonical skill projection.
        // Template identity remains the schema-pinned legend code.
        attempt.Finish();
        EndDataset("public_legends",true);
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
        bool attempted=false;
        const auto started=Now();
        auto record=[&]{
            if(!attempted)return;
            WithDb(root,[&](auto& db){
                if(Background::Workers().Stopping())return;
                MarkAttempt(db,key+"_attempt",started);Publish(db);
            });
        };
        Background::CompletedAttempt attempt([]{return Background::Workers().Stopping();},record);
        auto fetched=AdditionalCatalog::Acquire(dataset,[&](const std::string& path){
            auto r=ArenaNet::Get(path);
            attempted=attempted||r.attempted;
            Background::Checkpoint();
            if(r.status_code!=200)throw std::runtime_error("Additional public API HTTP "+std::to_string(r.status_code));
            if(r.body.size()>16u*1024u*1024u)throw std::runtime_error("Additional public response exceeds limit");
            return Untrusted::Parse(r.body,Untrusted::PublicApi);
        },[]{return Cache::ObservationTime();},[]{Background::Checkpoint();});
        (void)CommitAdditionalCatalog(root,dataset,fetched.index,fetched.rows,fetched.stamp,fetched.complete);
        if(fetched.complete)attempt.Dismiss();
        EndDataset(key,fetched.complete);
    },[key]{EndDataset(key,false);});
}
inline std::string VaultStatus(){std::lock_guard<std::mutex> lock(stateMutex);return vaultStatus;}
} // namespace AlterEgo::PublicCatalog

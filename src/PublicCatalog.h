#pragma once
#include "PublicCatalogCache.h"
#include "AdditionalCatalogStore.h"
#include "Geography.h"
#include "UntrustedInput.h"
#include "ArenaNetTransport.h"
#include "BackgroundWorkers.h"
#include "AutoRefreshPolicy.h"
#include "RefreshEngine.h"
#include "RefreshStatusCore.h"
#include "GW2API.h"
#include <memory>
#include <atomic>

namespace AlterEgo::PublicCatalog {
inline std::mutex stateMutex;
inline std::shared_ptr<const Snapshot> state=std::make_shared<const Snapshot>();
inline std::atomic<bool> vaultBusy{false};
inline std::string vaultStatus;
inline std::map<std::string,DatasetOutcome> status;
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
    void Unqualified() noexcept {if(enabled_)evidence_.Unqualified();}
    bool Failed() const noexcept {return evidence_.Failed();}
    bool RetainCoverage() const noexcept {return evidence_.RetainCoverage();}
    DatasetOutcome Outcome(bool complete) const noexcept {return evidence_.Outcome(complete);}
    template<class F> void PublishQualified(F action){
        try{action();}
        catch(const Background::Cancelled&){throw;}
        catch(...){evidence_.LocalFailure();throw;}
    }
    bool PublicationFailed() const noexcept {return evidence_.PublicationFailed();}
    void Dismiss() noexcept {enabled_=false;}
    void Finish() noexcept {
        if(!enabled_||!Observed())return;enabled_=false;
        try{
            if(Background::Workers().Stopping())return;
            WithDb(root_,[&](auto& db){
                if(Background::Workers().Stopping())return;
                if(evidence_.Record(db,dataset_))Publish(db);
            });
        }catch(...){evidence_.LocalFailure();}
    }
};
struct DatasetDeferred : std::runtime_error {DatasetDeferred():std::runtime_error("Public API retrieval deferred"){} };
inline Json Fetch(const std::string& path,DatasetAttempt* attempt=nullptr) {
    Background::Checkpoint();
    if(!RetrievalAllowed()){
        if(attempt)attempt->Deferred();
        if(!attempt)throw Background::Cancelled{};
        throw DatasetDeferred{};
    }
    const auto started=Now();
    auto r=ArenaNet::Get(path);
    Background::Checkpoint();
    if(attempt)attempt->Observe(r,started);
    if(!r.HasFailureEvidence()){
        if(!attempt&&!RetrievalAllowed())throw Background::Cancelled{};
        throw DatasetDeferred{};
    }
    try{
        if(!PublicSource::ResponseStatusForRequest(r.status_code,path))throw std::runtime_error("Public API HTTP "+std::to_string(r.status_code));
        return Untrusted::Parse(r.body,Untrusted::PublicApi);
    }catch(...){if(attempt)attempt->Unqualified();throw;}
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
        if(!raw.is_array()||raw.empty())throw std::runtime_error("Invalid public index");
        std::set<Id> ids;for(const auto& value:raw)ids.insert(identify(value));return ids;
    }catch(const DatasetDeferred&){return std::nullopt;}
    catch(const std::exception&){if(attempt)attempt->Unqualified();return std::nullopt;}
}
template<class Id,class Identify>
bool StableIndex(const std::string& path,const std::optional<std::set<Id>>& opened,Identify identify,DatasetAttempt* attempt=nullptr){
    if(!opened)return false;
    const auto closing=TrySourceIndex<Id>(path,identify,attempt);
    if(closing&&closing!=opened&&attempt)attempt->Unqualified();
    return closing==opened;
}
// The launch callback is neutral: it also runs when the job never enters.
// The job owns typed completion and distinguishes publication exceptions.
template<class Work,class Complete>
bool LaunchCatalog(const std::string& root,const std::string& key,Work work,Complete finish){
    return Background::Workers().Launch([root,key,work,finish]{
        DatasetAttempt attempt(root,key);
        DatasetOutcome outcome=DatasetOutcome::Neutral;
        try{outcome=attempt.Outcome(work(attempt));}
        catch(const DatasetDeferred&){outcome=attempt.Outcome(false);}
        catch(const Background::Cancelled&){outcome=attempt.Failed()?DatasetOutcome::Incomplete:DatasetOutcome::Neutral;}
        catch(...){outcome=attempt.Failed()?DatasetOutcome::Incomplete:DatasetOutcome::LocalFailure;}
        attempt.Finish();
        if(attempt.PublicationFailed())outcome=DatasetOutcome::LocalFailure;
        finish(outcome);
    },[finish]{finish(DatasetOutcome::Neutral);});
}
inline bool RefreshVault(const std::string& root,bool manual) {
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return false;
    auto old=Get();if(!Due(old->vault,old->vaultAttempt,Now(),manual)||vaultBusy.exchange(true))return false;
    return LaunchCatalog(root,"public_vault",[root,manual](DatasetAttempt& attempt){
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        const std::string path="/v2/wizardsvault/objectives";
        auto index=TrySourceIndex<uint32_t>(path,Id,&attempt);const auto stamp=Cache::ReferenceSnapshotTime();
        const auto raw=Fetch(path+"?ids=all",&attempt);
        PublicSource::Normalized normalized;
        try{normalized=NormalizeObjectives(raw,index?&*index:nullptr);}
        catch(...){attempt.Unqualified();throw;}
        if(!normalized.complete)attempt.Unqualified();
        const bool complete=normalized.complete&&StableIndex(path,index,Id,&attempt);
        auto rows=normalized.rows.empty()?std::map<uint32_t,Objective>{}:ParseObjectives(normalized.rows);
        Background::Checkpoint();
        attempt.PublishQualified([&]{WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StoreObjectives(db,rows,stamp/1000000,complete,stamp,Cache::ObservationWriteOrigin::Live,attempt.RetainCoverage());tx.Commit();Publish(db);});});
        return complete;
    },[](DatasetOutcome outcome){std::lock_guard<std::mutex> lock(stateMutex);ApplyDatasetOutcome(vaultStatus,outcome);vaultBusy=false;});
}
inline bool BeginDataset(const std::string& name,bool manual,bool initialRequired=false) {
    std::lock_guard<std::mutex> lock(stateMutex);
    // Missing initial data is not consent to automatic network retrieval.
    (void)initialRequired;
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return false;
    if(!DatasetDue(*state,name,Now(),manual)||!busy.insert(name).second)return false;
    return true;
}
inline void EndDataset(const std::string& name,DatasetOutcome outcome) {
    std::lock_guard<std::mutex> lock(stateMutex);ReleaseDatasetState(busy,status,name,outcome);
}
inline void EndDataset(const std::string& name,bool ok) {
    EndDataset(name,ok?DatasetOutcome::Complete:DatasetOutcome::LocalFailure);
}
template<class Work>
bool LaunchDataset(const std::string& root,const std::string& key,Work work){
    return LaunchCatalog(root,key,std::move(work),[key](DatasetOutcome outcome){EndDataset(key,outcome);});
}
inline std::string DatasetStatus(const std::string& name) {
    std::lock_guard<std::mutex> lock(stateMutex);
    if(busy.count(name))return "Refreshing...";
    auto it=status.find(name);std::string label;
    if(it!=status.end())ApplyDatasetOutcome(label,it->second);
    return label;
}
// Scope projection for the skin catalog uses the published catalog clocks
// and the existing dataset completion evidence, not the number of rows.
inline RefreshStatus::Scope InspectSkinCatalog(int64_t now){
    namespace R=RefreshStatus;
    namespace F=RefreshEngine;
    std::lock_guard<std::mutex> lock(stateMutex);
    const auto it=state->freshness.find("public_skins");
    const auto stamps=it==state->freshness.end()?std::pair<int64_t,int64_t>{}:it->second;
    auto s=R::TimedScope(stamps.first,0,now,Week,AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog));
    s.attempt=stamps.second;
    s.phase=busy.count("public_skins")?R::Phase::Working:R::Phase::Idle;
    const auto outcome=status.find("public_skins");
    s.failed=outcome!=status.end()&&DatasetFailed(outcome->second);
    if(s.failed)ApplyDatasetOutcome(s.error,outcome->second);
    const auto retry=MissingCatalogRetrySeconds(stamps.second,now);
    if(!s.fresh&&retry>0)s.eligibility={s.failed?F::WaitReason::Retry:F::WaitReason::Stagger,F::AddSeconds(now,retry),false};
    return s;
}
inline void RefreshPets(const std::string& root,bool manual=false,bool initialRequired=false) {
    if(!BeginDataset("public_pets",manual,initialRequired))return;
    LaunchDataset(root,"public_pets",[root,manual](DatasetAttempt& attempt){
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        const std::string path="/v2/pets";auto index=TrySourceIndex<uint32_t>(path,Id,&attempt);const auto stamp=Cache::ReferenceSnapshotTime();
        const auto raw=Fetch(path+"?ids=all",&attempt);
        PublicSource::Normalized normalized;
        try{normalized=NormalizePets(raw,index?&*index:nullptr);}
        catch(...){attempt.Unqualified();throw;}
        if(!normalized.complete)attempt.Unqualified();
        const bool complete=normalized.complete&&StableIndex(path,index,Id,&attempt);
        auto rows=normalized.rows.empty()?std::vector<Pet>{}:ParsePets(normalized.rows);
        Background::Checkpoint();
        attempt.PublishQualified([&]{WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);StorePets(db,rows,stamp/1000000,complete,stamp,Cache::ObservationWriteOrigin::Live,attempt.RetainCoverage());tx.Commit();Publish(db);});});
        return complete;
    });
}
inline void RefreshLegends(const std::string& root,bool manual=false,bool initialRequired=false) {
    if(!BeginDataset("public_legends",manual,initialRequired))return;
    LaunchDataset(root,"public_legends",[root,manual](DatasetAttempt& attempt){
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        const std::string path="/v2/legends",version=std::string("&v=")+LegendSchema;
        auto index=TrySourceIndex<std::string>(path+"?lang=en"+version,SourceStringId,&attempt);
        const auto stamp=Cache::ReferenceSnapshotTime();
        auto raw=Fetch(path+"?ids=all"+version,&attempt);
        PublicSource::Normalized source;
        try{source=NormalizeLegendSources(raw,index?&*index:nullptr);}
        catch(...){attempt.Unqualified();throw;}
        if(!source.complete)attempt.Unqualified();
        std::set<uint32_t> swaps;
        for(const auto& row:source.rows)swaps.insert(Id(row.at("swap")));
        const std::vector<uint32_t> swapIds(swaps.begin(),swaps.end());
        auto skills=GW2API::AcquireLegendSwapSkills(swapIds,manual,&attempt);
        auto normalized=NormalizeLegends(source.rows,skills,index?&*index:nullptr);
        bool complete=source.complete&&normalized.complete&&skills.size()==swapIds.size()&&StableIndex(path+"?lang=en"+version,index,SourceStringId,&attempt);
        auto rows=normalized.rows.empty()?std::vector<Legend>{}:ParseLegends(normalized.rows,skills);
        Background::Checkpoint();
        attempt.PublishQualified([&]{WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);
            if(!StoreLegends(db,rows,stamp/1000000,complete,stamp,Cache::ObservationWriteOrigin::Live,attempt.RetainCoverage())){
                complete=false;attempt.Unqualified();
            }
            tx.Commit();Publish(db);
        });});
        // Names/icons come from the committed canonical skill projection.
        // Template identity remains the schema-pinned legend code.
        return complete;
    });
}
// No caller is registered until the dataset is qualified. Only explicit
// visible demand can request one dataset; never enumerate these on startup.
inline bool RefreshAdditionalCatalog(const std::string& root,const std::string& dataset,bool visible,bool manual=false){
    const auto& spec=AdditionalCatalog::Spec(dataset);
    if(!AdditionalCatalog::DemandAllowed(spec,visible,manual,AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog)))return false;
    const auto key=AdditionalCatalog::OwnerKey(dataset);
    if(!BeginDataset(key,manual))return false;
    return LaunchDataset(root,key,[root,dataset,manual](DatasetAttempt& attempt){
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        auto fetched=AdditionalCatalog::Acquire(dataset,[&](const std::string& path){
            Background::Checkpoint();
            if(!RetrievalAllowed()){attempt.Deferred();throw DatasetDeferred{};}
            const auto started=Now();
            auto r=ArenaNet::Get(path);
            Background::Checkpoint();
            attempt.Observe(r,started);
            if(!r.HasFailureEvidence())throw DatasetDeferred{};
            try{
                if(!PublicSource::ResponseStatusForRequest(r.status_code,path))throw std::runtime_error("Additional public API HTTP "+std::to_string(r.status_code));
                if(r.body.size()>16u*1024u*1024u)throw std::runtime_error("Additional public response exceeds limit");
                return Untrusted::Parse(r.body,Untrusted::PublicApi);
            }catch(...){attempt.Unqualified();throw;}
        },[]{return Cache::ObservationTime();},[]{Background::Checkpoint();});
        if(fetched.sourceIncomplete)attempt.Unqualified();
        attempt.PublishQualified([&]{(void)CommitAdditionalCatalog(root,dataset,fetched.index,fetched.rows,fetched.stamp,fetched.complete,attempt.RetainCoverage());});
        if(fetched.complete)attempt.Dismiss();
        return fetched.complete;
    });
}
// Explicit consumer demand only; no startup enumeration or render-path I/O.
inline bool RefreshGeographyScope(const std::string& root,const Geography::Scope& scope,bool visible,bool manual=false){
    if(!visible||!RetrievalAllowed(manual))return false;
    const auto key="geography_"+scope.Key();
    {std::lock_guard<std::mutex> lock(stateMutex);if(!busy.insert(key).second)return false;}
    return LaunchDataset(root,key,[root,scope,key,manual](DatasetAttempt& attempt){
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
        bool due=false;
        WithDb(root,[&](auto& db){const auto previous=Geography::ReadState(db,scope);due=Due(previous.complete?previous.success/1000000:0,Fresh(db,key+"_attempt"),Now(),manual,Geography::Month);});
        if(!due||RetrievalPaused(manual)){attempt.Deferred();return false;}
        Background::Checkpoint();const auto stamp=Cache::ReferenceSnapshotTime();
        auto response=ArenaNet::Get(scope.Path());
        Background::Checkpoint();attempt.Observe(response,stamp/1000000);
        if(!response.HasFailureEvidence())throw DatasetDeferred{};
        Geography::Projection projection;
        try{
            if(response.status_code!=200||response.body.size()>16u*1024u*1024u)throw std::runtime_error("Geography HTTP response unavailable or oversized");
            projection=Geography::Normalize(scope,Untrusted::Parse(response.body,Untrusted::PublicApi));
            if(!projection.complete)attempt.Unqualified();
        }catch(...){attempt.Unqualified();throw;}
        Background::Checkpoint();attempt.PublishQualified([&]{WithDb(root,[&](auto& db){Background::Checkpoint();Database::Transaction tx(db);Geography::Store(db,scope,projection,stamp);tx.Commit();});});
        if(projection.complete)attempt.Dismiss();
        return projection.complete;
    });
}
inline std::string VaultStatus(){std::lock_guard<std::mutex> lock(stateMutex);return vaultBusy.load()?"Refreshing...":vaultStatus;}
} // namespace AlterEgo::PublicCatalog

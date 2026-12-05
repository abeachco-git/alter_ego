#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include "ApiActivity.h"
#include "RefreshPolicy.h"
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <mutex>
#include <string>
#include <vector>
#include <tuple>
#include <variant>
namespace AlterEgo::RefreshEngine {
inline std::atomic<int>& ObjectiveMinutesValue(){static std::atomic<int> n{15};return n;}
inline int ObjectiveMinutes(){return ObjectiveMinutesValue().load();}
inline void SetObjectiveMinutes(int n){ObjectiveMinutesValue()=std::max(5,std::min(60,n));}
inline int64_t ObjectiveSeconds(){return ObjectiveMinutes()*60LL;}
inline bool Due(int64_t success,int64_t attempt,int64_t now,int64_t interval,
                bool manual=false,int64_t minimumEpoch=0,int64_t offset=0,
                int64_t retry=FailureSeconds){
    return TimedEligibility(success,attempt,now,interval,manual,minimumEpoch,offset,retry).due;
}
// A request started during the propagation window cannot verify the final
// logged-out state, even when a manual request completes successfully.
inline bool LogoutReady(int64_t lastSeen,int64_t now){
    return lastSeen<=0||(now>=lastSeen&&now-lastSeen>=LogoutGraceSeconds);
}
inline bool CanReconcileLogout(int64_t lastSeen,int64_t requestStarted){
    return lastSeen>0&&LogoutReady(lastSeen,requestStarted);
}
// reconciledThrough is the latest observed activity explicitly covered by a
// verified snapshot. Legacy callers may use success as their baseline, but
// the activity scheduler must persist an independent watermark.
inline bool CharacterDue(bool active,int64_t activeSince,int64_t lastSeen,int64_t success,
                         int64_t attempt,int64_t now,bool changedSpec=false,bool manual=false,
                         int64_t reconciledThrough=-1){
    if(manual)return true;
    if(RetryUntil(success,attempt,now))return false;
    if(active)return ActiveEligibility(success,attempt,now,activeSince,CharacterSeconds,0,changedSpec?now:0).due;
    if(!LogoutReady(lastSeen,now))return false;
    if(success<=0)return true;
    const auto covered=reconciledThrough>=0?reconciledThrough:success;
    return lastSeen>covered;
}
// Exact typed scopes share the existing metadata registry. Legacy numeric
// ArenaNet claims keep their key semantics. New reference scopes never
// encode page names as numeric game IDs.
enum class ReferenceSource : uint8_t { ArenaNet, Wiki };
enum class ReferenceDataset : uint8_t {
    Vendors, Containers, Collections, SkinItemAcquisition, EventSchedules,
    RaidBounties, DailyFractals, RecommendedFractals, FractalScales,
    VaultReference, SpecialEvents, Count
};
enum class EntityType : uint8_t {
    Item, Skin, Achievement, Currency, Vendor, Container, Collection, Set,
    Skill, Trait, Specialization, Pet, Map, WikiPage, ReferenceContext, Count
};
enum class ScopeKind : uint8_t { Dataset, Entity, Relationship, Dependent, Compound };
// A relationship query's role is part of its identity: e.g. an item sold
// by a vendor is not the same query as that item being a cost component.
enum class ScopeRole : uint8_t { Default, SoldItem, Cost, Vendor, Parent, Child, Member, Group, Association, Count };
inline bool ValidExactText(const std::string& text){
    if(text.empty()||text.size()>1024)return false;
    for(unsigned char c:text)if(c<32||c==127)return false;
    return true;
}
struct ScopeIdentity {
    EntityType type=EntityType::Item;
    uint32_t id=0;
    std::string text;
    static ScopeIdentity Numeric(EntityType type,uint32_t id){return {type,id,{}};}
    static ScopeIdentity Page(std::string page){return {EntityType::WikiPage,0,std::move(page)};}
    // Exact qualified source context (period/track/variant), not a guessed
    // ArenaNet identity or an assumed canonical Wiki page.
    static ScopeIdentity Context(std::string text){return {EntityType::ReferenceContext,0,std::move(text)};}
    bool Valid() const {
        if(type>=EntityType::Count)return false;
        if(type==EntityType::WikiPage||type==EntityType::ReferenceContext)return id==0&&ValidExactText(text);
        return id!=0&&text.empty();
    }
    bool operator<(const ScopeIdentity& b) const {
        return std::tie(type,id,text)<std::tie(b.type,b.id,b.text);
    }
};
struct ReferenceScope {
    ReferenceSource source=ReferenceSource::Wiki;
    ReferenceDataset dataset=ReferenceDataset::Vendors;
    ScopeKind kind=ScopeKind::Dataset;
    // Ordered identities: compound and dependent scopes preserve roles.
    std::vector<ScopeIdentity> identities{};
    ScopeRole role=ScopeRole::Default;
    bool Valid() const {
        if(source>ReferenceSource::Wiki||dataset>=ReferenceDataset::Count||kind>ScopeKind::Compound||role>=ScopeRole::Count)return false;
        const auto count=identities.size();
        const bool shape=kind==ScopeKind::Dataset?count==0:kind==ScopeKind::Compound?count>=2&&count<=4:
            kind==ScopeKind::Dependent?count==2:count==1;
        return shape&&std::all_of(identities.begin(),identities.end(),[](const auto& i){return i.Valid();});
    }
    bool operator<(const ReferenceScope& b) const {
        return std::tie(source,dataset,kind,role,identities)<std::tie(b.source,b.dataset,b.kind,b.role,b.identities);
    }
};
using LegacyKey=std::pair<std::string,uint32_t>;
using RegistryKey=std::variant<LegacyKey,ReferenceScope>;
// Local logical ceilings, not qualified production request rates.
inline constexpr size_t ScopedPendingLimit=64, ScopedRecordLimit=1024;
// Claims are made BEFORE dispatching a worker. They live until the final
// owner releases them, including cancellation/failed worker creation.
struct MetadataRegistry {
    using Clock=std::chrono::steady_clock;
    struct Entry{bool pending=false;Clock::time_point retry{};};
    std::mutex mutex;
    std::condition_variable changed;
    std::map<RegistryKey,Entry> records;
    Clock::time_point pruneAt{};
};
inline MetadataRegistry& Metadata(){static MetadataRegistry r;return r;}
// Called only after callback drain and worker join; no live claim owners.
inline void ResetMetadata(){auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);r.records.clear();r.pruneAt={};r.changed.notify_all();}
// Startup-only reconstruction; live admission remains steady-clock based.
inline void RestoreMetadataFailure(const std::string& dataset,uint32_t id,int64_t remaining){
    if(!id||remaining<=0)return;
    auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
    auto& entry=r.records[LegacyKey{dataset,id}];
    entry.retry=std::max(entry.retry,MetadataRegistry::Clock::now()+std::chrono::seconds(remaining));
}
struct IdBatch {
    std::string dataset;
    std::vector<uint32_t> ids;
    int64_t retrySeconds=FailureSeconds;
    // Only the owning worker records completed transport attempts. An
    // abandoned claim (including failed launch) must not create a cooldown.
    std::set<uint32_t> attempted;
    template<class Iterator> void MarkAttempted(Iterator first,Iterator last){
        attempted.insert(first,last);
    }
    // Incremental consumers release committed IDs without waiting for a
    // long bulk request. The destructor only releases outstanding ownership.
    std::set<uint32_t> released;
    template<class Iterator> void ReleaseIds(Iterator first,Iterator last,bool completed=false){
        auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
        for(;first!=last;++first){
            const auto id=*first;if(!released.insert(id).second)continue;
            auto it=r.records.find(LegacyKey{dataset,id});if(it==r.records.end())continue;
            it->second.pending=false;
            if(attempted.count(id))it->second.retry=MetadataRegistry::Clock::now()+std::chrono::seconds(retrySeconds);
            else if(completed)it->second.retry={};
        }
        r.changed.notify_all();
    }
    ~IdBatch(){
        auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
        for(auto id:ids){
            if(released.count(id))continue;
            auto it=r.records.find(LegacyKey{dataset,id});
            if(it==r.records.end())continue;
            auto& e=it->second;
            e.pending=false;
            if(attempted.count(id))e.retry=MetadataRegistry::Clock::now()+std::chrono::seconds(retrySeconds);
        }
        r.changed.notify_all();
    }
};
inline std::shared_ptr<IdBatch> ClaimIds(const std::string& dataset,const std::vector<uint32_t>& ids,bool manual=false,int64_t retrySeconds=FailureSeconds){
    auto batch=std::make_shared<IdBatch>();batch->dataset=dataset;batch->retrySeconds=retrySeconds;
    auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
    const auto now=MetadataRegistry::Clock::now();
    if(now>=r.pruneAt){
        for(auto it=r.records.begin();it!=r.records.end();){
            if(!it->second.pending&&it->second.retry<=now)it=r.records.erase(it);else ++it;
        }
        r.pruneAt=now+std::chrono::minutes(1);
    }
    uint64_t coalesced=0,cooldown=0;
    for(auto id:ids){
        if(!id)continue;
        auto& e=r.records[LegacyKey{dataset,id}];
        if(e.pending){++coalesced;continue;}
        if(!manual&&now<e.retry){++cooldown;continue;}
        batch->ids.push_back(id);e.pending=true;
    }
    ApiActivity::Session().MetadataClaim(batch->ids.size(),coalesced,cooldown,manual);
    return batch;
}
// Explicit outcome ownership. Abandoned work releases without poisoning a
// cooldown. A cancelled manual attempt retains any prior retry.
class ScopeClaim {
    RegistryKey key_;
    int64_t retrySeconds_;
    bool owned_=false;
    friend std::shared_ptr<ScopeClaim> ClaimScope(const ReferenceScope&,bool,int64_t);
public:
    ScopeClaim(const ReferenceScope& scope,int64_t retry):key_(scope),retrySeconds_(retry){}
    ScopeClaim(const ScopeClaim&)=delete;
    ScopeClaim& operator=(const ScopeClaim&)=delete;
    ~ScopeClaim(){Finish(ApiActivity::ScopeOutcome::Unattempted);}
    // Owner-thread query; acquisition sessions and their budgets are not shared concurrently.
    bool Active() const noexcept {return owned_;}
    // Sole owner completes the claim after publication, or on failure.
    void Finish(ApiActivity::ScopeOutcome outcome,bool retained=false){
        if(!owned_)return;
        auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
        auto it=r.records.find(key_);
        if(it!=r.records.end()){
            auto& e=it->second;e.pending=false;
            using O=ApiActivity::ScopeOutcome;
            if(outcome==O::Complete||outcome==O::Empty||outcome==O::LegacyAccepted)e.retry={};
            else if((outcome==O::Failed||outcome==O::Invalid||outcome==O::Partial)&&retrySeconds_>0)
                e.retry=MetadataRegistry::Clock::now()+std::chrono::seconds(retrySeconds_);
            if(e.retry<=MetadataRegistry::Clock::now())r.records.erase(it);
        }
        owned_=false;r.changed.notify_all();
        ApiActivity::Session().ScopeFinished(static_cast<size_t>(std::get<ReferenceScope>(key_).source),outcome,retained);
    }
};
inline std::shared_ptr<ScopeClaim> ClaimScope(const ReferenceScope& scope,bool manual=false,int64_t retrySeconds=FailureSeconds){
    if(!scope.Valid()||retrySeconds<0||retrySeconds>30LL*86400)return {};
    auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
    const auto now=MetadataRegistry::Clock::now();
    const RegistryKey key{scope};
    const auto source=static_cast<size_t>(scope.source);
    auto current=r.records.find(key);
    if(current!=r.records.end()){
        if(current->second.pending){ApiActivity::Session().ScopeAdmission(source,0,1,0,0);return {};}
        if(!manual&&current->second.retry>now){ApiActivity::Session().ScopeAdmission(source,0,0,1,0);return {};}
    }
    // Walk only this typed source, never the legacy ArenaNet ID catalogue.
    size_t pending=0,records=0;
    for(auto it=r.records.lower_bound(RegistryKey{ReferenceScope{scope.source,ReferenceDataset::Vendors,ScopeKind::Dataset,{},ScopeRole::Default}});it!=r.records.end();){
        const auto* typed=std::get_if<ReferenceScope>(&it->first);
        if(!typed||typed->source!=scope.source)break;
        if(!it->second.pending&&it->second.retry<=now){it=r.records.erase(it);continue;}
        ++records;if(it->second.pending)++pending;++it;
    }
    if(pending>=ScopedPendingLimit||(records>=ScopedRecordLimit&&r.records.find(key)==r.records.end())){
        ApiActivity::Session().ScopeAdmission(source,0,0,0,1);return {};
    }
    auto claim=std::make_shared<ScopeClaim>(scope,retrySeconds);
    r.records[key].pending=true;claim->owned_=true;
    ApiActivity::Session().ScopeAdmission(source,1,0,0,0);
    return claim;
}
template<class Stopping>
inline bool WaitForScope(const ReferenceScope& scope,Stopping stopping,
                         std::chrono::milliseconds timeout=std::chrono::seconds(30)){
    auto& r=Metadata();const RegistryKey key{scope};
    const auto until=MetadataRegistry::Clock::now()+timeout;
    std::unique_lock<std::mutex> lock(r.mutex);
    for(;;){
        if(stopping())return false;
        auto it=r.records.find(key);
        if(it==r.records.end()||!it->second.pending)return true;
        if(MetadataRegistry::Clock::now()>=until)return false;
        r.changed.wait_until(lock,std::min(until,MetadataRegistry::Clock::now()+std::chrono::milliseconds(50)));
    }
}
// Read-only inspection for refresh controls; no claim or diagnostic mutation.
struct IdStatus {bool pending=false;int64_t retrySeconds=0;};
inline IdStatus InspectId(const std::string& dataset,uint32_t id){
    auto& r=Metadata();std::lock_guard<std::mutex> lock(r.mutex);
    auto it=r.records.find(LegacyKey{dataset,id});if(it==r.records.end())return {};
    const auto remaining=it->second.retry-MetadataRegistry::Clock::now();
    return {it->second.pending,remaining>MetadataRegistry::Clock::duration::zero()?
        std::chrono::duration_cast<std::chrono::seconds>(remaining).count()+1:0};
}
// Synchronous callers that actually consume metadata immediately can join
// an existing owner instead of starting a duplicate HTTP request. Ordinary
// asynchronous discovery never waits; shutdown and timeouts remain bounded.
template<class Stopping>
inline bool WaitForIds(const std::string& dataset,const std::vector<uint32_t>& ids,
                      Stopping stopping,std::chrono::milliseconds timeout=std::chrono::seconds(30)){
    auto& r=Metadata();
    const auto until=MetadataRegistry::Clock::now()+timeout;
    std::unique_lock<std::mutex> lock(r.mutex);
    const auto pending=[&]{
        for(auto id:ids){auto it=r.records.find(LegacyKey{dataset,id});if(it!=r.records.end()&&it->second.pending)return true;}
        return false;
    };
    while(pending()){
        if(stopping()||MetadataRegistry::Clock::now()>=until)return false;
        r.changed.wait_until(lock,std::min(until,MetadataRegistry::Clock::now()+std::chrono::milliseconds(50)));
    }
    return !stopping();
}
}

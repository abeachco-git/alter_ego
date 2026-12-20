#pragma once
#include "RefreshPolicy.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <vector>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <cstdint>
namespace AlterEgo {
enum class FetchStatus { Idle, InProgress, Success, Error };
}
namespace AlterEgo::RefreshStatus {
// A neutral completion must never synthesize either a red failure or a
// green update notice. Both roster footer consumers share this projection.
enum class RosterCompletion { None, Updated, Failed };
inline RosterCompletion RosterOutcome(FetchStatus status){
    return status==FetchStatus::Success?RosterCompletion::Updated:
        status==FetchStatus::Error?RosterCompletion::Failed:RosterCompletion::None;
}
// Session-local activity notice, not roster freshness or proof of retrieval.
struct RosterNotice {
    bool fetching=false,failed=false;
    int64_t finished=0;
    std::string account,notice;
    bool Matches(const std::string& visible)const{return account.empty()||visible.empty()||account==visible;}
    void Begin(const std::string& scope){
        // A deferred retry must not erase the previous genuine failure for
        // the same scope or renew an old success notice.
        if(account!=scope||!failed){finished=0;failed=false;notice.clear();}
        account=scope;fetching=true;
    }
    void Sync(FetchStatus status,const std::string& message,int64_t now){
        if(!fetching||status==FetchStatus::InProgress)return;
        fetching=false;
        const auto outcome=RosterOutcome(status);
        if(outcome==RosterCompletion::None)return;
        finished=now;failed=outcome==RosterCompletion::Failed;notice=message;
    }
};
using RefreshEngine::Eligibility;
using RefreshEngine::WaitReason;
// Optional request-local receipt: only the admitted worker can mark a
// verified publication. No global revision or unrelated completion is observed.
enum class Completion { Pending, Updated, NoUpdate };
using Receipt=std::shared_ptr<std::atomic<Completion>>;
inline Receipt NewReceipt(){return std::make_shared<std::atomic<Completion>>(Completion::Pending);}
inline void Finish(const Receipt& receipt,bool updated){
    if(receipt){auto expected=Completion::Pending;receipt->compare_exchange_strong(expected,updated?Completion::Updated:Completion::NoUpdate);}
}
inline bool ConsumeUpdated(std::vector<Receipt>& receipts){
    if(receipts.empty()||std::any_of(receipts.begin(),receipts.end(),[](const auto& r){return r->load()==Completion::Pending;}))return false;
    const bool updated=std::any_of(receipts.begin(),receipts.end(),[](const auto& r){return r->load()==Completion::Updated;});
    receipts.clear();return updated;
}
// Render-owned explicit command. Advance only from our own receipts.
// A terminal stage with no verified result never masquerades as success.
struct FullSync {
    enum Stage { Idle, Characters, Storage, Collections, Progress, Finished, Changed };
    Stage stage=Idle;
    uint64_t generation=0;
    Receipt pending{};
    unsigned incomplete=0;
    bool Running()const{return stage>=Characters&&stage<=Progress;}
    bool Start(uint64_t epoch){
        if(!epoch||Running())return false;
        generation=epoch;stage=Characters;pending.reset();incomplete=0;return true;
    }
    void Advance(uint64_t epoch){
        if(!Running())return;
        if(epoch!=generation){stage=Changed;pending.reset();return;}
        if(!pending||pending->load()==Completion::Pending)return;
        if(pending->load()!=Completion::Updated)incomplete|=1u<<stage;
        pending.reset();stage=static_cast<Stage>(stage+1);
    }
    Receipt Reserve(){
        if(!Running()||pending)return {};
        pending=NewReceipt();return pending;
    }
    static const char* Label(Stage step){
        switch(step){
        case Characters:return "characters and bags";
        case Storage:return "account storage and wallet";
        case Collections:return "collections";
        case Progress:return "achievements and Wizard's Vault";
        default:return "";
        }
    }
};
// Short-lived presentation sample, separate from the data projection and
// refresh owners. The key includes scheduler time and relevant state changes.
// The caller must still use canonical admission when dispatching requests.
template<class Key,class Data> class SampleCache {
    std::optional<Key> key_;
    std::optional<Data> data_;
public:
    void Reset(){data_.reset();key_.reset();}
    bool Matches(const Key& key)const{return key_&&data_&&*key_==key;}
    template<class Build> Data& Get(const Key& key,Build&& build){
        if(!Matches(key)){Reset();data_.emplace(std::forward<Build>(build)());key_=key;}
        return *data_;
    }
};
// One visible main-tab footer. Only the painted activity is retained.
// The clock is ImGui's elapsed seconds, independent of API and reset time.
enum class ActivityState { Ready, Working, Success, Error, Waiting };
inline constexpr char RetryPrefix[]="Retry in ";
struct ActivityDisplay {
    ActivityState state=ActivityState::Ready;
    std::string label;
    bool Matches(ActivityState next,std::string_view text)const{
        return state==next&&(label==text||
            (label.compare(0,sizeof(RetryPrefix)-1,RetryPrefix)==0&&text.find(RetryPrefix)==0));
    }
};
class FooterActivity {
    ActivityDisplay shown_,pending_;
    std::string account_;
    uint64_t credentials_=0;
    uint32_t id_=0;
    int64_t lastFrame_=-1;
    double since_=0;
public:
    void SetAccount(const std::string& account,uint64_t credentials){
        if(account_==account&&credentials_==credentials)return;
        account_=account;credentials_=credentials;lastFrame_=-1;
    }
    const ActivityDisplay& Observe(uint32_t id,int frame,double now,ActivityState state,const char* label){
        const bool first=lastFrame_<0||lastFrame_+1!=frame||id_!=id;
        id_=id;lastFrame_=frame;
        if(first||shown_.Matches(state,label)){
            shown_.state=state;shown_.label=label;
            pending_.label.clear();
        }else if(!pending_.Matches(state,label)){
            pending_={state,label};since_=now;
        }else if(now-since_>=2.0){
            shown_={state,label};pending_.label.clear();
        }
        return shown_;
    }
};
enum class Access { Allowed, NoAPI, Unverified, Denied };
enum class Phase { Idle, Queued, Working };
enum class Kind { Ready, NoData, NoScopes, Due, Scheduled, Sync, Disabled, Retry, Failed, NoAPI, Unverified, Denied, Queued, Working, Complete };
struct Scope {
    int64_t success=0,attempt=0;
    bool fresh=false,automatic=false,failed=false,demandAllowed=true;
    Access access=Access::Allowed;
    Phase phase=Phase::Idle;
    Eligibility eligibility;
    std::string error;
    bool periodComplete=false;
    bool sessionBound=false; // age is provenance, not an aggregate freshness clock
};
inline Scope Observed(int64_t stamp,bool sessionBound,bool automatic=false){
    Scope s;s.success=stamp;s.fresh=stamp>0;s.sessionBound=sessionBound;s.automatic=automatic;
    s.eligibility={WaitReason::Current,0,false};
    return s;
}
std::string Duration(int64_t seconds);
std::string Age(int64_t stamp,int64_t now);
const char* Reason(WaitReason reason);
const char* AccessLabel(Access access);
inline bool Transient(const std::string& error){
    return error=="Rate limited; retry later"||error=="Transport failed or cancelled"||
        error=="HTTP 429"||error.rfind("HTTP 5",0)==0;
}
inline Kind Project(const Scope& s,int64_t now){
    if(s.phase==Phase::Working)return Kind::Working;
    if(s.phase==Phase::Queued)return Kind::Queued;
    if(s.access==Access::NoAPI)return Kind::NoAPI;
    if(s.access==Access::Unverified)return Kind::Unverified;
    if(s.access==Access::Denied)return Kind::Denied;
    if(s.failed){
        if(s.automatic&&Transient(s.error)&&s.eligibility.reason==WaitReason::Retry&&s.eligibility.at>now)
            return Kind::Retry;
        return Kind::Failed;
    }
    if(s.fresh)return Kind::Ready;
    if(!s.automatic)return Kind::Disabled;
    if(!s.demandAllowed)return Kind::Scheduled;
    if(s.eligibility.reason==WaitReason::Retry&&s.eligibility.at>now)return Kind::Retry;
    if(s.eligibility.due)return Kind::Due;
    if(s.eligibility.reason==WaitReason::ResetGrace||s.eligibility.reason==WaitReason::LogoutGrace)return Kind::Sync;
    if(s.eligibility.at>now)return Kind::Scheduled;
    return s.success>0?Kind::Scheduled:Kind::NoData;
}
// An independently observed completion may update activity before the full
// immutable data projection is published. Never substitute its coverage.
inline Scope WithActivityOutcome(Scope retained,const Scope& activity){
    retained.attempt=activity.attempt;retained.phase=activity.phase;
    retained.failed=activity.failed;retained.error=activity.error;
    retained.eligibility=activity.eligibility;
    return retained;
}
// Ordinary timed observations use the owner's existing success and attempt
// clocks; coverage does not depend on whether work is pending.
// A pending overlapping Live read defers only an otherwise eligible automatic
// request. It must not erase current evidence, a prior error, or a grace/retry.
inline Scope DeferAutomaticForLive(Scope s,bool pending){
    if(pending&&s.automatic&&s.access==Access::Allowed&&s.eligibility.due){
        s.eligibility.due=false;
        if(s.phase==Phase::Idle)s.phase=Phase::Working;
    }
    return s;
}
inline Scope TimedScope(int64_t success,int64_t attempt,int64_t now,int64_t interval,bool automatic){
    Scope s;s.success=success;s.attempt=attempt;s.automatic=automatic;
    s.fresh=RefreshEngine::TimedFresh(success,now,interval);
    s.eligibility=RefreshEngine::TimedEligibility(success,attempt,now,interval);
    return s;
}
const char* RetainedWarning(const Scope& s,int64_t now);
inline int Priority(Kind k){
    switch(k){
    case Kind::Working:return 100;
    case Kind::Queued:return 90;
    case Kind::NoAPI:return 85;
    case Kind::Denied:return 84;
    case Kind::Unverified:return 83;
    case Kind::Failed:return 80;
    case Kind::Retry:return 70;
    case Kind::Disabled:return 60;
    case Kind::Due:return 50;
    case Kind::Sync:return 40;
    case Kind::Scheduled:return 30;
    case Kind::NoData:return 20;
    case Kind::Complete:return 10;
    default:return 0;
    }
}
struct Aggregate {
    unsigned count=0;
    bool missing=false,sessionBound=false;
    unsigned confirmed=0,current=0,failed=0,restricted=0,automatic=0,working=0,queued=0;
    int64_t nextEligible=0;
    int64_t oldest=0,newest=0,retryAt=0,retryDeadline=0;
    Kind kind=Kind::Ready;
    std::string firstError;
    void Add(const Scope& s,int64_t now){
        ++count;sessionBound|=s.sessionBound;
        if(s.success<=0||s.success>now)missing=true;
        else {
            if(!oldest||s.success<oldest)oldest=s.success;
            newest=std::max(newest,s.success);
        }
        if(s.success>0&&s.success<=now){
            ++confirmed;
            if(s.fresh&&s.access==Access::Allowed)++current;
        }
        if(s.automatic)++automatic;
        if(s.phase==Phase::Working)++working;
        if(s.phase==Phase::Queued)++queued;
        // Eligibility is not a promise of dispatch.
        if(s.automatic&&s.demandAllowed&&s.access==Access::Allowed&&s.phase==Phase::Idle&&
           !s.failed&&!s.periodComplete&&!s.eligibility.due&&s.eligibility.at>now&&
           (s.eligibility.reason==WaitReason::Current||s.eligibility.reason==WaitReason::ActiveInterval||
            s.eligibility.reason==WaitReason::Stagger)&&
           (!nextEligible||s.eligibility.at<nextEligible))nextEligible=s.eligibility.at;
        if(s.failed){++failed;if(firstError.empty()&&!s.error.empty())firstError=s.error;}
        if(s.access!=Access::Allowed)++restricted;
        const auto next=Project(s,now);
        if(next==Kind::Retry&&(!retryAt||s.eligibility.at<retryAt))retryAt=s.eligibility.at;
        if(s.eligibility.reason==WaitReason::Retry&&s.eligibility.at>now&&(!retryDeadline||s.eligibility.at<retryDeadline))retryDeadline=s.eligibility.at;
        if(Priority(next)>Priority(kind))kind=next;
    }
    // Compose independent scoped inspections without discarding missing
    // observations or allowing a newer retrieval to mask an older one.
    void Merge(const Aggregate& other){
        if(!other.count)return;
        count+=other.count;missing=missing||other.missing;sessionBound|=other.sessionBound;
        confirmed+=other.confirmed;current+=other.current;failed+=other.failed;restricted+=other.restricted;
        automatic+=other.automatic;working+=other.working;queued+=other.queued;
        if(firstError.empty())firstError=other.firstError;
        if(other.nextEligible&&(!nextEligible||other.nextEligible<nextEligible))nextEligible=other.nextEligible;
        if(other.oldest&&(!oldest||other.oldest<oldest))oldest=other.oldest;
        newest=std::max(newest,other.newest);
        if(other.retryAt&&(!retryAt||other.retryAt<retryAt))retryAt=other.retryAt;
        if(other.retryDeadline&&(!retryDeadline||other.retryDeadline<retryDeadline))retryDeadline=other.retryDeadline;
        if(Priority(other.kind)>Priority(kind))kind=other.kind;
    }
    int64_t Timestamp()const{return count&&!missing?oldest:0;}
    Kind Status()const{return count?kind:Kind::NoScopes;}
};
// Optional activity never adds an observation or hides a primary exception.
inline Kind IndependentActivity(Kind primary,bool busy,bool queued){
    if(primary!=Kind::Ready&&primary!=Kind::Complete)return primary;
    return busy?Kind::Working:queued?Kind::Queued:primary;
}
// Roster completion is a separate notice, not proof of selected-character
// coverage. A matching error is genuine, but a success cannot hide a primary
// exception. All-account views may include any linked account's roster.
struct RosterProjection {Kind kind;const char* label=nullptr;bool matching=false;};
inline RosterProjection ProjectRosterNotice(Kind primary,const RosterNotice& notice,const std::string& visible,int64_t now,bool showSuccess){
    RosterProjection result{primary,nullptr,notice.Matches(visible)};
    if(!result.matching)return result;
    const bool eligible=primary==Kind::Ready||primary==Kind::Complete||primary==Kind::NoData||primary==Kind::NoScopes;
    const bool recent=notice.finished>0&&now>=notice.finished&&now-notice.finished<5;
    if(notice.fetching&&eligible){result.kind=Kind::Working;result.label="Refreshing character list";}
    else if(!notice.fetching&&recent&&notice.failed&&Priority(primary)<Priority(Kind::Failed)){
        result.kind=Kind::Failed;result.label="Character list failed";
    }else if(!notice.fetching&&recent&&!notice.failed&&showSuccess&&eligible){
        result.kind=Kind::Complete;result.label="Character list updated";
    }
    return result;
}
// Retrieval age is not freshness: an inactive character can remain current
// indefinitely. Keep the full-coverage timestamp contract for consumers.
std::string CoverageLabel(const Aggregate& a,int64_t now);
// Presentation only: pending work and failed attempts do not erase retained data.
std::string FreshnessLabel(const Aggregate& a);
// Ordinary evidence presentation: stale retained data is not a dispatch decision.
std::string RetainedFreshnessLabel(const Aggregate& a);

enum class Tone { Normal, Warning };
enum class FreshnessStyle { Strict, Retained };
// Ordinary retained evidence is not an error merely because its refresh
// interval elapsed. Report failed retrieval independently in activity.
inline Tone FreshnessTone(const Aggregate& a,FreshnessStyle style){
    if(!a.count)return Tone::Normal;
    if(a.missing||a.restricted||a.confirmed<a.count)return Tone::Warning;
    if(style==FreshnessStyle::Strict&&a.current<a.count)return Tone::Warning;
    return Tone::Normal;
}
struct DisplayRow { std::string label,value; Tone tone=Tone::Normal; };
using DisplayRows=std::vector<DisplayRow>;
// A single bounded exception, never a diagnostic transcript.
std::string CompactIssue(const std::string& raw);
void AppendRosterActivity(DisplayRows& rows,const RosterNotice& notice,const std::string& visible,int64_t now);
DisplayRow ScopeRow(const std::string& label,const Scope& s,int64_t now);
DisplayRow GroupRow(const std::string& label,const Aggregate& a,int64_t now=0,FreshnessStyle style=FreshnessStyle::Strict);
DisplayRows ActivityRows(const Aggregate& a,int64_t now,bool idle);
// One exhaustive label mapping; compact character diagnostics retain their
// established wording and minute-rounded retry countdown.
enum class LabelStyle { Activity, Compact };
std::string StatusLabel(Kind kind,int64_t now,int64_t retryAt,LabelStyle style);
std::string ActivityLabel(Kind kind,int64_t now=0,int64_t retryAt=0);
// Independent diagnostics never participate in the required coverage aggregate.
DisplayRow ScopeActivityRow(const std::string& label,const Scope& s,int64_t now);
// Derived availability has no retrieval timestamp. Use it only for an
// independent activity row, never for an aggregate of timed observations.
DisplayRow AvailabilityActivityRow(const std::string& label,bool available,bool working,bool failed,
        bool automatic,int64_t eligibleAt,int64_t now,const std::string& error={});
// Exact ID owners expose claims and independent failure/cooldown evidence.
inline Scope IdScope(int64_t success,int64_t now,int64_t interval,bool automatic,bool pending,bool failed,int64_t retrySeconds,const char* failure){
    auto scope=TimedScope(success,0,now,interval,automatic);
    scope.phase=pending?Phase::Queued:Phase::Idle;
    scope.failed=failed||retrySeconds>0;
    if(scope.failed)scope.error=failure;
    if(retrySeconds>0)scope.eligibility={WaitReason::Retry,RefreshEngine::AddSeconds(now,retrySeconds),false};
    return scope;
}
DisplayRow AggregateActivityRow(const std::string& label,const Aggregate& a,int64_t now);
std::string CoverageDetails(const Aggregate& a,int64_t now);
std::string OldestGroupRetrieval(const Aggregate& a,int64_t now);
std::string Label(Kind kind,int64_t now=0,int64_t retryAt=0);
std::string Describe(const Scope& s,int64_t now,int64_t sharedLogoutAt=0);
// Read-only phase registry for shared endpoint owners. Multiple consumers can
// queue behind one active owner for the same exact key. No admission semantics.
template<class Key> class WorkPhases {
    struct Counts { unsigned queued=0,working=0; };
    std::map<Key,Counts> rows_;
public:
    void Queue(const Key& key){++rows_[key].queued;}
    void Start(const Key& key){
        auto i=rows_.find(key);if(i==rows_.end()||!i->second.queued)return;
        --i->second.queued;++i->second.working;
    }
    void Finish(const Key& key,Phase phase){
        auto i=rows_.find(key);if(i==rows_.end())return;
        if(phase==Phase::Working&&i->second.working)--i->second.working;
        else if(phase==Phase::Queued&&i->second.queued)--i->second.queued;
        if(!i->second.queued&&!i->second.working)rows_.erase(i);
    }
    Phase Get(const Key& key)const{
        auto i=rows_.find(key);if(i==rows_.end())return Phase::Idle;
        return i->second.working?Phase::Working:i->second.queued?Phase::Queued:Phase::Idle;
    }
};
// Session-local observations only: never used to admit, cancel, dispatch,
// persist or retry a request. Caller owns mutex.
using CharacterKey=std::pair<std::string,std::string>;
struct CharacterWork {
    uint64_t generation=0;
    uint32_t requested=0,verified=0,failed=0,active=0;
    Phase phase=Phase::Idle;
    int64_t finished=0;
    std::string detail;
};
class CharacterBatch {
    std::map<CharacterKey,CharacterWork> rows_;
public:
    void Reset(){rows_.clear();}
    void Queue(const CharacterKey& key,uint64_t generation,uint32_t mask){
        if(!key.first.empty()&&!key.second.empty()&&mask)
            rows_[key]={generation,mask,0,0,0,Phase::Queued,0,{}};
    }
    void Start(const CharacterKey& key,uint64_t generation,uint32_t mask){
        if(!mask){rows_.erase(key);return;}
        Queue(key,generation,mask);
        auto i=rows_.find(key);if(i!=rows_.end())i->second.phase=Phase::Working;
    }
    void Activate(const CharacterKey& key,uint32_t mask){
        auto i=rows_.find(key);if(i!=rows_.end())i->second.active=mask&i->second.requested;
    }
    void Finish(const CharacterKey& key,uint32_t verified,int64_t now,const std::string& detail={},uint32_t deferred=0){
        auto i=rows_.find(key);if(i==rows_.end())return;
        auto& r=i->second;r.verified=verified&r.requested;r.failed=r.requested&~(r.verified|deferred);
        r.phase=Phase::Idle;r.active=0;r.finished=now;r.detail=detail;
    }
    void Stop(int64_t now,const std::string& detail){
        for(auto i=rows_.begin();i!=rows_.end();){
            if(i->second.phase==Phase::Queued){i=rows_.erase(i);continue;}
            if(i->second.phase==Phase::Working)Finish(i->first,0,now,detail);
            ++i;
        }
    }
    CharacterWork Get(const CharacterKey& key,uint64_t generation)const{
        auto i=rows_.find(key);
        return i!=rows_.end()&&generation&&i->second.generation==generation?i->second:CharacterWork{};
    }
};
}

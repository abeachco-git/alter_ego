#pragma once
#include "RefreshPolicy.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <vector>
#include <map>
#include <string>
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
};
inline std::string Duration(int64_t seconds){
    seconds=std::max<int64_t>(0,seconds);
    return std::to_string(seconds/60)+"m "+std::to_string(seconds%60)+"s";
}
inline std::string Age(int64_t stamp,int64_t now){
    if(stamp<=0)return "not available";
    if(stamp>now)return "future timestamp";
    const auto seconds=now-stamp;
    if(seconds<60)return "just now";
    if(seconds<3600)return std::to_string(seconds/60)+"m ago";
    if(seconds<86400)return std::to_string(seconds/3600)+"h ago";
    return std::to_string(seconds/86400)+"d ago";
}
inline const char* Reason(WaitReason reason){
    switch(reason){
    case WaitReason::Due:return "Refresh due";
    case WaitReason::ResetGrace:return "Reset propagation grace";
    case WaitReason::ActiveInterval:return "Active refresh interval";
    case WaitReason::Stagger:return "Staggered refresh";
    case WaitReason::LogoutGrace:return "Logout propagation grace";
    case WaitReason::SpecDebounce:return "Specialization change";
    case WaitReason::Retry:return "Retry cooldown";
    default:return "Current";
    }
}
inline const char* AccessLabel(Access access){
    switch(access){
    case Access::NoAPI:return "No API account";
    case Access::Unverified:return "Ownership unverified";
    case Access::Denied:return "Missing permission";
    default:return "Allowed";
    }
}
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
inline Scope TimedScope(int64_t success,int64_t attempt,int64_t now,int64_t interval,bool automatic){
    Scope s;s.success=success;s.attempt=attempt;s.automatic=automatic;
    s.fresh=RefreshEngine::TimedFresh(success,now,interval);
    s.eligibility=RefreshEngine::TimedEligibility(success,attempt,now,interval);
    return s;
}
inline const char* RetainedWarning(const Scope& s,int64_t now){
    if(s.access!=Access::Allowed)return AccessLabel(s.access);
    if(s.success<=0||s.success>now)return "Unverified data";
    if(s.failed)return s.fresh?"Refresh failed (cached data retained)":"Refresh failed (cached data due)";
    return s.fresh?"":"Refresh due";
}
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
    bool missing=false;
    unsigned confirmed=0,current=0,failed=0,restricted=0,automatic=0,working=0,queued=0;
    int64_t nextEligible=0;
    int64_t oldest=0,newest=0,retryAt=0,retryDeadline=0;
    Kind kind=Kind::Ready;
    std::string firstError;
    void Add(const Scope& s,int64_t now){
        ++count;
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
        count+=other.count;missing=missing||other.missing;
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
inline std::string CoverageLabel(const Aggregate& a,int64_t now){
    if(!a.count)return "No retrieval scopes";
    if(!a.newest)return "Not retrieved";
    if(a.missing)return "Incomplete retrieval";
    if(a.current==a.count&&!a.restricted)return "All scopes current";
    return "Oldest " + Age(a.oldest,now);
}
// Presentation only: pending work and failed attempts do not erase retained data.
inline std::string FreshnessLabel(const Aggregate& a){
    if(!a.count)return "No data selected";
    if(!a.confirmed)return "Not retrieved";
    if(a.missing||a.confirmed<a.count)return "Incomplete data";
    if(a.restricted)return "Data unverified";
    return a.current==a.count?"Up to date":"Refresh due";
}
enum class Tone { Normal, Warning };
struct DisplayRow { std::string label,value; Tone tone=Tone::Normal; };
using DisplayRows=std::vector<DisplayRow>;
// A single bounded exception, never a diagnostic transcript.
inline std::string CompactIssue(const std::string& raw){
    std::string result;
    bool space=false;
    for(unsigned char c:raw){
        if(c=='\r'||c=='\n'||c=='\t'||c==' '){space=!result.empty();continue;}
        if(space){result+=' ';space=false;}
        result+=static_cast<char>(c);
        if(result.size()>120){
            size_t end=117;
            while(end>0&&(static_cast<unsigned char>(result[end])&0xc0)==0x80)--end;
            result.resize(end);result+="...";break;
        }
    }
    return result;
}
inline void AppendRosterActivity(DisplayRows& rows,const RosterNotice& notice,const std::string& visible,int64_t now){
    if(!notice.Matches(visible))return;
    const bool recent=notice.finished>0&&now>=notice.finished&&now-notice.finished<5;
    if(!notice.fetching&&!notice.failed&&!recent)return;
    std::string value=notice.fetching?"Refreshing":notice.failed?"Refresh failed":"Complete";
    if(notice.fetching&&notice.failed)value+="; prior failure";
    if(notice.failed&&!notice.notice.empty())value+="; "+CompactIssue(notice.notice);
    rows.push_back({"Character list",value,notice.failed?Tone::Warning:Tone::Normal});
}
inline DisplayRow ScopeRow(const std::string& label,const Scope& s,int64_t now){
    if(s.access!=Access::Allowed)return {label,AccessLabel(s.access),Tone::Warning};
    if(s.success<=0||s.success>now)return {label,"Not retrieved",Tone::Warning};
    if(!s.fresh)return {label,Age(s.success,now)+" (due)",Tone::Warning};
    return {label,s.periodComplete?"Complete":Age(s.success,now)};
}
inline DisplayRow GroupRow(const std::string& label,const Aggregate& a,int64_t now=0){
    const bool current=a.count&&a.current==a.count&&!a.missing;
    std::string value=FreshnessLabel(a);
    if(current&&now&&a.oldest)value=a.oldest==a.newest?Age(a.oldest,now):"Oldest "+Age(a.oldest,now);
    return {label,value,current?Tone::Normal:Tone::Warning};
}
inline DisplayRows ActivityRows(const Aggregate& a,int64_t now,bool idle){
    DisplayRows rows;
    if(a.count)rows.push_back({"Automatic refresh",a.automatic==a.count?"Enabled":a.automatic?"Partially enabled":"Off"});
    if(a.working||a.queued){
        if(a.working)rows.push_back({"Active retrievals",std::to_string(a.working)});
        if(a.queued)rows.push_back({"Queued retrievals",std::to_string(a.queued)});
    }else if(idle&&a.nextEligible>now)
        rows.push_back({"Next eligible",Duration(a.nextEligible-now)});
    if(a.failed)rows.push_back({"Failed retrievals",std::to_string(a.failed),Tone::Warning});
    if(a.restricted)rows.push_back({"Unavailable datasets",std::to_string(a.restricted),Tone::Warning});
    return rows;
}
// One exhaustive label mapping; compact character diagnostics retain their
// established wording and minute-rounded retry countdown.
enum class LabelStyle { Activity, Compact };
inline std::string StatusLabel(Kind kind,int64_t now,int64_t retryAt,LabelStyle style){
    const bool compact=style==LabelStyle::Compact;
    switch(kind){
    case Kind::Ready:return "Ready";
    case Kind::NoData:return "Not retrieved";
    case Kind::NoScopes:return "No scopes";
    case Kind::Due:return "Refresh due";
    case Kind::Scheduled:return "Scheduled";
    case Kind::Working:return "Refreshing";
    case Kind::Queued:return "Queued";
    case Kind::Complete:return "Complete";
    case Kind::Retry:return retryAt>now?"Retry in "+(compact?std::to_string((retryAt-now-1)/60+1)+"m":Duration(retryAt-now)):(compact?"Retry cooldown":"Retry pending");
    case Kind::Sync:return "Awaiting sync";
    case Kind::Disabled:return compact?"Auto disabled":"Auto-refresh off";
    case Kind::NoAPI:return compact?"No API":"API unavailable";
    case Kind::Denied:return "Permission denied";
    case Kind::Unverified:return "Unverified";
    case Kind::Failed:return compact?"Failed":"Refresh failed";
    }
    return "Unknown status";
}
inline std::string ActivityLabel(Kind kind,int64_t now=0,int64_t retryAt=0){
    return StatusLabel(kind,now,retryAt,LabelStyle::Activity);
}
// Independent diagnostics never participate in the required coverage aggregate.
inline DisplayRow ScopeActivityRow(const std::string& label,const Scope& s,int64_t now){
    const auto kind=Project(s,now);
    auto value=ActivityLabel(kind,now,s.eligibility.at);
    if(s.failed&&kind!=Kind::Failed&&kind!=Kind::Retry)value+="; prior refresh failed";
    if(s.eligibility.reason==WaitReason::Retry&&s.eligibility.at>now&&kind!=Kind::Retry)
        value+="; retry in "+Duration(s.eligibility.at-now);
    if(s.automatic&&s.eligibility.reason==WaitReason::Stagger&&s.eligibility.at>now)
        value+="; eligible in "+Duration(s.eligibility.at-now);
    if(s.failed&&!s.error.empty())value+="; "+CompactIssue(s.error);
    return {label,value,s.failed||s.access!=Access::Allowed?Tone::Warning:Tone::Normal};
}
// Derived availability has no retrieval timestamp. Use it only for an
// independent activity row, never for an aggregate of timed observations.
inline DisplayRow AvailabilityActivityRow(const std::string& label,bool available,bool working,bool failed,
        bool automatic,int64_t eligibleAt,int64_t now,const std::string& error={}){
    Scope s;s.fresh=available;s.automatic=automatic;s.failed=failed;s.error=error;
    s.phase=working?Phase::Working:Phase::Idle;
    s.eligibility=eligibleAt>now?Eligibility{failed?WaitReason::Retry:WaitReason::Stagger,eligibleAt,false}:
        Eligibility{WaitReason::Due,now,!available};
    auto row=ScopeActivityRow(label,s,now);
    const auto kind=Project(s,now);
    const std::string coverage=available?"Available":"Missing";
    if(kind==Kind::Ready){
        // Retain any neutral admission countdown, replacing only "Ready".
        row.value.replace(0,std::string("Ready").size(),coverage);
    }else if(!available&&kind==Kind::NoData)row.value=coverage;
    else row.value=coverage+"; "+row.value;
    return row;
}
// Exact ID owners expose claims and independent failure/cooldown evidence.
inline Scope IdScope(int64_t success,int64_t now,int64_t interval,bool automatic,bool pending,bool failed,int64_t retrySeconds,const char* failure){
    auto scope=TimedScope(success,0,now,interval,automatic);
    scope.phase=pending?Phase::Queued:Phase::Idle;
    scope.failed=failed||retrySeconds>0;
    if(scope.failed)scope.error=failure;
    if(retrySeconds>0)scope.eligibility={WaitReason::Retry,RefreshEngine::AddSeconds(now,retrySeconds),false};
    return scope;
}
inline DisplayRow AggregateActivityRow(const std::string& label,const Aggregate& a,int64_t now){
    if(!a.count)return {label,"Not applicable"};
    std::string value;
    const auto append=[&](const std::string& part){if(!value.empty())value+="; ";value+=part;};
    if(a.working||a.queued)append(std::to_string(a.working+a.queued)+" pending");
    if(a.failed)append(std::to_string(a.failed)+" failed");
    if(a.retryDeadline>now)append("next retry eligible in "+Duration(a.retryDeadline-now));
    if(value.empty())value=a.automatic?FreshnessLabel(a):"Auto-refresh off";
    return {label,value,a.failed?Tone::Warning:Tone::Normal};
}
inline std::string CoverageDetails(const Aggregate& a,int64_t now){
    if(!a.count)return "No retrieval scopes";
    std::string result="Most recent retrieval: "+Age(a.newest,now)+
        "\nOldest retained retrieval: "+Age(a.oldest,now);
    if(a.missing)result+="\nComplete retrieval not confirmed for all scopes.";
    return result;
}
inline std::string OldestGroupRetrieval(const Aggregate& a,int64_t now){
    if(!a.count)return {};
    if(!a.oldest)return "; no confirmed retrieval";
    return "; oldest retained: "+Age(a.oldest,now)+(a.missing?" (incomplete)":"");
}
inline std::string Label(Kind kind,int64_t now=0,int64_t retryAt=0){
    return StatusLabel(kind,now,retryAt,LabelStyle::Compact);
}
inline std::string Describe(const Scope& s,int64_t now,int64_t sharedLogoutAt=0){
    std::string text=s.success<=0?"Not retrieved":s.success>now?"Unverified timestamp":s.periodComplete?"Complete for period":s.fresh?"Current":"Stale";
    text+="; last success: "+Age(s.success,now);
    if(s.attempt>0)text+="; last attempt: "+Age(s.attempt,now);
    if(s.access!=Access::Allowed)text+="; "+std::string(AccessLabel(s.access));
    else if(!s.automatic)text+="; automatic refresh disabled";
    else if(!s.demandAllowed)text+="; awaiting eligible account demand";
    else if(s.eligibility.reason!=WaitReason::Current&&
        !(sharedLogoutAt&&s.eligibility.reason==WaitReason::LogoutGrace&&s.eligibility.at==sharedLogoutAt)){
        text+="; "+std::string(Reason(s.eligibility.reason));
        if(s.eligibility.at>now)text+=" "+Duration(s.eligibility.at-now);
    }
    else if(s.eligibility.reason==WaitReason::Current&&s.eligibility.at>now)text+="; next eligible in "+Duration(s.eligibility.at-now);
    if(s.phase!=Phase::Idle)text+="; "+Label(s.phase==Phase::Queued?Kind::Queued:Kind::Working);
    if(!s.error.empty())text+="; "+s.error;
    return text;
}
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

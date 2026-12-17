#pragma once
// Demand-only acquisition for the additional private datasets. No timer,
// HTTP, UI or public metadata ownership. Production callers use the fixed
// live evidence gate; injected fixtures exercise this same worker path.
#include "PrivateObservations.h"
#include "ClearsReset.h"
#include "RefreshEngine.h"
#include "SectionRefresh.h"
#include "AutoRefreshPolicy.h"
#include <atomic>
#include <tuple>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace AlterEgo::PrivateAccountAcquisition {
namespace P=Cache::PrivateObservations;
enum class Kind { Simple, Rich, Daily };
struct Endpoint {
    const char* field;
    const char* path;
    Kind kind;
    bool unlocks,progression;
    int64_t interval;
    // A source-reviewed contract or fixture alone is NOT authenticated evidence.
    bool liveQualified=false;
    // Owner-approved Statistics retrieval: a live response must still pass
    // the exact codec and credential fence before it becomes evidence.
    const char* collectionFact=nullptr;
};
inline constexpr int64_t Day=ClearsReset::DailySeconds, SixHours=21600;
inline constexpr Endpoint Endpoints[]={
    {P::VerifiedSkinOwnership.field,"skins",Kind::Simple,true,false,Day,false,P::VerifiedSkinOwnership.field},
    {"mount_types","mounts/types",Kind::Simple,true,false,Day,false,"mount_types"},
    {"mount_skins","mounts/skins",Kind::Simple,true,false,Day,false,"mount_skins"},
    {"gliders","gliders",Kind::Simple,true,false,Day,false,"gliders"},
    {"minis","minis",Kind::Simple,true,false,Day,false,"minis"},
    {"outfits","outfits",Kind::Simple,true,false,Day,false,"outfits"},
    {"dyes","dyes",Kind::Simple,true,false,Day,false,"dyes"},
    {"titles","titles",Kind::Simple,true,false,Day,false,"titles"},
    {"novelties","novelties",Kind::Simple,true,false,Day,false,"novelties"},
    {"jadebots","jadebots",Kind::Simple,true,false,Day,false,"jadebots"},
    {"skiffs","skiffs",Kind::Simple,true,false,Day,false,"skiffs"},
    {"mailcarriers","mailcarriers",Kind::Simple,true,false,Day,false,"mailcarriers"},
    {"emotes","emotes",Kind::Simple,false,false,Day,false,"emotes"},
    {"home_nodes","home/nodes",Kind::Simple,true,true,Day,false,"home_nodes"},
    {"home_cats","home/cats?v=2019-03-22T00:00:00Z",Kind::Simple,true,true,Day,false,"home_cats"},
    {"account_recipes","recipes",Kind::Simple,true,false,Day,false,"account_recipes"},
    {"homestead_glyphs","homestead/glyphs",Kind::Simple,true,false,Day,false,"homestead_glyphs"},
    {"finishers","finishers",Kind::Rich,true,false,Day,false,"permanent_finishers"},
    {"homestead_decorations","homestead/decorations",Kind::Rich,true,false,Day,false,"placed_decoration_types"},
    {"masteries","masteries",Kind::Rich,false,true,SixHours},
    {"mastery_points","mastery/points",Kind::Rich,false,true,SixHours},
    {"account_progression","progression",Kind::Rich,true,true,Day},
    {"dailycrafting","dailycrafting",Kind::Daily,false,true,Day}
};
inline const Endpoint* Find(const std::string& field){
    for(const auto& endpoint:Endpoints)if(field==endpoint.field)return &endpoint;
    return nullptr;
}
inline const char* Source(const Endpoint& e){
    return e.kind==Kind::Simple?"account-collection":e.kind==Kind::Rich?"account-progression":"account-dailycrafting";
}
inline std::vector<std::string> Permissions(const Endpoint& e){
    std::vector<std::string> out{"account"};
    if(e.unlocks)out.emplace_back("unlocks");
    if(e.progression)out.emplace_back("progression");
    return out;
}
inline bool Permitted(const Endpoint& e,const std::set<std::string>& permissions){
    for(const auto& permission:Permissions(e))if(!permissions.count(permission))return false;
    return true;
}
inline bool Due(const Endpoint& e,const std::string& account,P::AccountObservationStamp stamp,
        int64_t failed,int64_t now,bool manual){
    const auto success=stamp.observedUs/1000000;
    const auto offset=RefreshEngine::Offset(account+"/"+e.field);
    if(e.kind!=Kind::Daily)
        return RefreshEngine::TimedEligibility(success,failed,now,e.interval,manual,0,offset).due;
    const auto epoch=ClearsReset::DailyEpoch(now);
    if(!epoch||!ClearsReset::GracePassed(epoch,now))return false; // even manual
    if(!manual&&stamp.resetEpoch==epoch&&SectionRefresh::VerifiedPeriod(success,now,epoch))return false;
    // No continuous polling after a verified daily observation. A failure
    // before the new reset cannot consume its first eligible attempt.
    return RefreshEngine::TimedEligibility(success,failed>=epoch?failed:0,now,e.interval,manual,epoch,offset).due;
}
enum class Outcome { Skipped, Cancelled, Failed, Committed, Deferred };
enum class Start { Unavailable, Deferred, Started };
struct CollectionRun {
    bool fullSync=false; // immutable after submission
    std::atomic<bool> visible{true},deferred{false};
    std::atomic<unsigned> failures{0};
};
// A visible visit can retry one neutral transport deferral. Failed HTTP
// attempts retain their normal endpoint cooldown and eligibility.
struct CollectionVisit {
    bool requested=false,manual=false,retried=false;
    int64_t retryAt=0;
    void Refresh(){manual=true;retried=false;retryAt=0;}
    bool Due(int64_t now,bool automatic)const{
        return now>=retryAt&&(manual||(!requested&&automatic));
    }
    void Record(Start result,int64_t now){
        if(result==Start::Deferred){retryAt=RefreshEngine::AddSeconds(now,1);return;}
        requested=true;manual=false;retryAt=0;
    }
    void Resume(int64_t now){
        if(retried)return;
        requested=false;retried=true;retryAt=RefreshEngine::AddSeconds(now,5);
    }
};
// Exact account, credential generation and endpoint single flight. Reuse
// ordinary retry timing rather than the public per-ID metadata registry.
using Key=std::tuple<std::string,uint64_t,std::string>;
class Admission {
    struct State {bool pending=false;int64_t failure=0,deferredUntil=0;};
    std::mutex mutex_;
    std::map<Key,State> states_;
    void Release(const Key& key,Outcome result,int64_t now){
        std::lock_guard<std::mutex> lock(mutex_);
        auto it=states_.find(key);if(it==states_.end())return;
        it->second.pending=false;
        if(result==Outcome::Failed){it->second.failure=now;it->second.deferredUntil=0;}
        else if(result==Outcome::Committed){it->second.failure=0;it->second.deferredUntil=0;}
        else if(result==Outcome::Deferred)it->second.deferredUntil=RefreshEngine::AddSeconds(now,5);
        if(!it->second.failure&&!it->second.deferredUntil)states_.erase(it);
    }
public:
    class Ticket {
        Admission* owner_;
        Key key_;
        friend class Admission;
    public:
        Ticket(Admission& owner,Key key,int64_t failed):owner_(&owner),key_(std::move(key)),failure(failed){}
        const int64_t failure;
        Ticket(const Ticket&)=delete;Ticket& operator=(const Ticket&)=delete;
        void Finish(Outcome result,int64_t now){
            if(owner_){auto* owner=owner_;owner_=nullptr;owner->Release(key_,result,now);}
        }
        ~Ticket(){Finish(Outcome::Cancelled,0);}
    };
    std::shared_ptr<Ticket> Claim(const Key& key,int64_t now,bool manual=false){
        std::lock_guard<std::mutex> lock(mutex_);
        for(auto i=states_.begin();i!=states_.end();){
            if(!i->second.pending&&i->second.deferredUntil<=now&&!RefreshEngine::RetryUntil(0,i->second.failure,now))i=states_.erase(i);else ++i;
        }
        if(states_.size()>=4096&&!states_.count(key))return {};
        auto& state=states_[key];if(state.pending||(!manual&&state.deferredUntil>now))return {};
        auto ticket=std::make_shared<Ticket>(*this,key,state.failure);
        state.pending=true;return ticket;
    }
    // Only after managed worker drain.
    void Reset(){std::lock_guard<std::mutex> lock(mutex_);states_.clear();}
};
// Inject read, transport, wall clock, current-account/demand checks and final
// commit so the production request path and offline regressions are identical.
// The final commit callback MUST fence the same admitted credential, not look
// up a possibly different account after the request. Demand is checked before
// dispatch; dispatched work may finish after view close, as elsewhere.
template<class Read,class Fetch,class Commit,class Alive,class Demand,class Clock>
Outcome Execute(const Endpoint& e,bool qualified,const std::string& account,
        const std::set<std::string>& permissions,bool manual,int64_t failed,
        Read read,Fetch fetch,Commit commit,Alive alive,Demand demand,Clock clock){
    if(!qualified||!CharacterIdentity::Text(account)||!Permitted(e,permissions))return Outcome::Skipped;
    if(!alive()||!demand())return Outcome::Cancelled;
    try{
        const auto prior=read();
        const auto before=clock();
        if(!Due(e,account,prior,failed,before/1000000,manual))return Outcome::Skipped;
        if(!alive()||!demand())return Outcome::Cancelled;
        // Request uses its own source stamp. This outer interval includes
        // queueing/transport and prevents an old-reset request being relabeled.
        const auto start=clock();
        const auto epoch=ClearsReset::DailyEpoch(start/1000000);
        if(e.kind==Kind::Daily&&!ClearsReset::GracePassed(epoch,start/1000000))return Outcome::Skipped;
        const auto result=fetch(e);
        const auto received=clock();
        if(!alive())return Outcome::Cancelled;
        if(result.Neutral())return Outcome::Deferred;
        if(result.status!=200||result.malformed||result.observedUs<start||result.observedUs>received)
            return Outcome::Failed;
        std::optional<P::DailyCraftingEvidence> daily;
        P::Fields fields;
        if(e.kind==Kind::Daily){
            if(!ClearsReset::DailyWindow(epoch,start/1000000,received/1000000))return Outcome::Failed;
            daily=P::DailyCraftingEvidence{epoch,received};
            if(!P::DailyCraftingWindow(result.observedUs,*daily))return Outcome::Failed;
            fields=P::ProjectDailyCrafting(result.data);
        }else if(e.kind==Kind::Simple)fields=P::ProjectAccountCollection(e.field,result.data);
        else fields=P::ProjectAccountProgress(e.field,result.data);
        if(!alive())return Outcome::Cancelled;
        if(commit(fields,result.observedUs,daily))return Outcome::Committed;
        return alive()?Outcome::Failed:Outcome::Cancelled;
    }catch(const Background::Cancelled&){return Outcome::Cancelled;}
    catch(const std::exception&){return alive()?Outcome::Failed:Outcome::Cancelled;}
}
}

#pragma once
#include "CacheDatabase.h"
#include "NativeInventoryCore.h"
#include <limits>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include "RefreshStatusCore.h"
namespace AlterEgo::NativeProgress {
using Json=nlohmann::json;
struct AchievementEntry {
    uint64_t epoch=0;
    bool loaded=false;
    std::chrono::steady_clock::time_point finished{};
    int64_t failedAt=0,deferredUntil=0;
    int errorStatus=0;
    std::string error;
    std::shared_ptr<const Cache::AchievementSnapshot> snapshot;
};
struct AchievementOwnerEvidence {
    RefreshEngine::Eligibility eligibility;
    int64_t failedAt=0;
    std::string error;
};
// Exact account and credential owner only; a broker's retained snapshot is
// not a substitute for the consumer's locally published coverage.
inline AchievementOwnerEvidence ProjectAchievementOwner(const std::string& account,
        const AchievementEntry* entry,std::optional<uint64_t> generation,
        int64_t localSuccess,int64_t interval,int64_t minimumEpoch,int64_t now){
    namespace F=RefreshEngine;
    if(entry&&(!generation||entry->epoch!=*generation))return {{F::WaitReason::Due,now,true},0,{}};
    AchievementOwnerEvidence result;
    const auto offset=F::Offset(account+"/achievements");
    if(entry){
        if(entry->failedAt>0&&entry->failedAt<=now){
            result.failedAt=entry->failedAt;result.error=entry->error.empty()?"Achievement retrieval failed":entry->error;
        }
        // Retain the original broker adoption and scheduling policy.
        if(entry->snapshot&&entry->snapshot->fetchedAt>localSuccess&&
           !F::TimedEligibility(entry->snapshot->fetchedAt,0,now,interval,false,minimumEpoch,offset).due){
            result.eligibility={F::WaitReason::Due,now,true};return result;
        }
    }
    result.eligibility=F::TimedEligibility(localSuccess,entry?entry->failedAt:0,now,interval,false,minimumEpoch,offset);
    if(entry&&minimumEpoch<=0)result.eligibility=F::PaceDeferred(result.eligibility,entry->deferredUntil,now);
    return result;
}
// Shared production try-lock adapter. Resolve credentials only after an entry
// is found, matching the existing admission path; no blocking broker wait.
template<class Generation>
inline std::optional<AchievementOwnerEvidence> TryInspectAchievementOwner(std::mutex& mutex,
        const std::map<std::string,AchievementEntry>& entries,const std::string& account,Generation generation,
        int64_t localSuccess,int64_t interval,int64_t minimumEpoch,int64_t now){
    std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
    if(!lock.owns_lock())return std::nullopt;
    const auto it=entries.find(account);
    return ProjectAchievementOwner(account,it==entries.end()?nullptr:&it->second,
        it==entries.end()?std::optional<uint64_t>{}:generation(),localSuccess,interval,minimumEpoch,now);
}
// Local watchdog/publication failure is independent of broker failure. A
// successful broker publication clears its own error, not the local one.
inline void ApplyAchievementOwnerEvidence(RefreshStatus::Scope& scope,const std::optional<AchievementOwnerEvidence>& evidence){
    if(!evidence){scope.demandAllowed=false;return;}
    scope.eligibility=evidence->eligibility;
    if(evidence->failedAt>0){
        scope.attempt=evidence->failedAt;
        if(!scope.failed){scope.error=evidence->error;scope.failed=true;}
        else if(scope.error!=evidence->error)scope.error+="; Shared: "+evidence->error;
    }
}
inline int Number(const Json& row,const char* key){
    const auto& j=row.at(key);
    const auto n=Cache::PrivateObservations::Number(j);
    if(n>(std::numeric_limits<int>::max)())throw std::runtime_error("Progress number outside range");
    return static_cast<int>(n);
}
inline Cache::AchievementSnapshot ParseAchievements(const Json& j,int64_t time,int64_t observedUs=0){
    if(!j.is_array())throw std::runtime_error("Invalid achievements response");
    Cache::AchievementSnapshot out;out.fetchedAt=time;out.observedUs=observedUs;
    for(const auto& row:j){
        Cache::AchievementProgress p;p.id=NativeInventory::ItemId(row.at("id"));
        p.done=row.at("done").get<bool>();
        p.current=row.contains("current")?Number(row,"current"):0;
        p.max=row.contains("max")?Number(row,"max"):0;
        p.repeated=row.contains("repeated")?Number(row,"repeated"):0;
        p.unlocked=row.value("unlocked",true);
        using P=Cache::AchievementProgress;
        p.sourceFields=0;
        if(row.contains("current"))*p.sourceFields|=P::Current;
        if(row.contains("max"))*p.sourceFields|=P::Max;
        if(row.contains("repeated"))*p.sourceFields|=P::Repeated;
        if(row.contains("unlocked"))*p.sourceFields|=P::Unlocked;
        if(row.contains("bits"))*p.sourceFields|=P::Bits;
        if(row.contains("bits")){
            if(!row.at("bits").is_array())throw std::runtime_error("Invalid achievement bits");
            for(const auto& b:row.at("bits")){
                if(!b.is_number_integer())throw std::runtime_error("Invalid achievement bit");
                const auto n=b.get<int64_t>();if(n<0||n>UINT32_MAX)throw std::runtime_error("Invalid achievement bit");
                p.completed_bits.insert(static_cast<uint32_t>(n));
            }
        }
        if(!out.entries.emplace(p.id,std::move(p)).second)throw std::runtime_error("Duplicate achievement ID");
    }
    return out;
}
struct Objective {
    uint32_t id=0;std::string title,track;
    int32_t acclaim=0;
    // Signed wide storage represents every unsigned 32-bit Live value
    // exactly and preserves nonnegative comparisons in legacy API logic.
    int64_t progress_current=0,progress_complete=0;
    bool claimed=false;
    // Transient display only; API/cache rows retain the default known reward.
    bool rewardKnown=true,liveOnly=false;
    // API/cache rows retain their established complete field contract.
    // Independent Live rows may carry membership without these measurements.
    bool requiredKnown=true,progressKnown=true,claimKnown=true,metadataKnown=true,liveObserved=false;
    bool liveProgress=false,liveClaim=false;
    std::optional<bool> observedCompletion{};
    bool isDone() const {return observedCompletion.value_or(requiredKnown&&progressKnown&&progress_complete>0&&progress_current>=progress_complete);}
};
struct Period {
    int32_t meta_progress_current=0,meta_progress_complete=0,meta_reward_astral=0;
    bool meta_reward_claimed=false;std::vector<Objective> objectives;
    // Display-only: a verified empty response is distinct from missing data.
    bool verifiedEmpty=false;
    bool membershipPartial=false,chestUnknown=false,liveMembership=false;
    // Exact for this process. Restored API-only periods have no competing
    // InGame receipts until the next provider observation.
    int64_t apiObservedUs=0;
};
struct VaultSummary {
    size_t claimed=0,completed=0;
    int64_t total=0,earned=0;
    bool unknownReward=false,unknownClaim=false,unknownProgress=false;
};
inline VaultSummary SummarizeVault(const Period& period){
    VaultSummary out;
    for(const auto& o:period.objectives){
        if(o.claimKnown&&o.claimed)++out.claimed;
        if((o.claimKnown&&o.claimed)||o.isDone())++out.completed;
        if(!o.claimKnown)out.unknownClaim=true;
        if(!o.isDone()&&!(o.claimKnown&&o.claimed)&&(!o.progressKnown||!o.requiredKnown))out.unknownProgress=true;
        if(o.rewardKnown){out.total+=o.acclaim;if(o.claimKnown&&o.claimed)out.earned+=o.acclaim;}
        else out.unknownReward=true;
    }
    out.total+=period.meta_reward_astral;
    if(period.meta_reward_claimed)out.earned+=period.meta_reward_astral;
    if(period.chestUnknown)out.unknownReward=true;
    return out;
}
inline int64_t VaultProgressNumber(const Json& row,const char* key){
    const auto n=Cache::PrivateObservations::Number(row.at(key));
    if(n>UINT32_MAX)throw std::runtime_error("Vault progress outside uint32 range");
    return n;
}
inline Period ParseVault(const Json& j,bool special){
    Period out;
    if(!special){
        out.meta_progress_current=Number(j,"meta_progress_current");
        out.meta_progress_complete=Number(j,"meta_progress_complete");
        out.meta_reward_astral=Number(j,"meta_reward_astral");
        out.meta_reward_claimed=j.at("meta_reward_claimed").get<bool>();
    }
    const auto& objectives=j.at("objectives");
    if(!objectives.is_array()||(!special&&objectives.empty()))throw std::runtime_error("Invalid Vault objectives");
    out.verifiedEmpty=objectives.empty();
    std::set<uint32_t> seen;
    for(const auto& raw:objectives){
        Objective o;o.id=NativeInventory::ItemId(raw.at("id"));
        if(!seen.insert(o.id).second)throw std::runtime_error("Duplicate Vault objective");
        o.title=raw.at("title").get<std::string>();o.track=raw.at("track").get<std::string>();
        if(o.title.empty())throw std::runtime_error("Missing objective title");
        o.acclaim=Number(raw,"acclaim");o.progress_current=VaultProgressNumber(raw,"progress_current");o.progress_complete=VaultProgressNumber(raw,"progress_complete");
        o.claimed=raw.at("claimed").get<bool>();out.objectives.push_back(std::move(o));
    }
    return out;
}
}

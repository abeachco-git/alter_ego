#pragma once
// Shared, testable rules for opportunistic refreshes.
// Period completion and staleness are separate: resets invalidate period
// caches before these checks, and manual Refresh always requests everything.
#include <algorithm>
#include <ctime>
#include <cstdint>
#include <optional>
#include <set>
#include "RefreshEngine.h"
#include "RefreshStatusCore.h"

namespace AlterEgo::SectionRefresh {
// Retained current-period evidence survives ordinary refresh failures.
inline bool VerifiedPeriod(int64_t success,int64_t now,int64_t minimumEpoch){
    return success>0&&success<=now&&success>=minimumEpoch;
}
// Period completion is valid only for the current verified epoch. The
// caller retains ownership of reset evidence and monotonic retry clocks.
inline RefreshStatus::Scope Inspect(int64_t success,int64_t now,int64_t interval,int64_t offset,
    int64_t minimumEpoch,int64_t resetReadyAt,bool completed,bool retryPending,
    int64_t retryRemaining,bool automatic,bool manual=false,bool blocked=false){
    namespace F=RefreshEngine;
    RefreshStatus::Scope out;out.success=success;out.automatic=automatic;
    const bool verified=VerifiedPeriod(success,now,minimumEpoch);
    out.periodComplete=verified&&completed&&!retryPending&&!blocked&&now>=resetReadyAt;
    out.fresh=out.periodComplete||(!retryPending&&!blocked&&now>=resetReadyAt&&F::TimedFresh(success,now,interval,minimumEpoch));
    if(blocked||now<resetReadyAt){out.eligibility={F::WaitReason::ResetGrace,resetReadyAt,false};return out;}
    if(!manual&&retryRemaining>0){out.eligibility={F::WaitReason::Retry,now+retryRemaining,false};return out;}
    if(manual||retryPending){out.eligibility={F::WaitReason::Due,now,true};return out;}
    if(out.periodComplete)return out;
    out.eligibility=F::TimedEligibility(success,0,now,interval,false,minimumEpoch,offset);
    return out;
}
enum class VaultChestState { Unknown, Incomplete, Available, Claimed };
template<class Period>
VaultChestState VaultChest(const Period& period){
    if(period.objectives.empty())return VaultChestState::Unknown;
    if(period.meta_reward_claimed)return VaultChestState::Claimed;
    if(period.meta_progress_complete<=0||period.meta_progress_current<0)return VaultChestState::Unknown;
    return period.meta_progress_current>=period.meta_progress_complete?
        VaultChestState::Available:VaultChestState::Incomplete;
}
// The observed Daily counter advances on individual reward claims.
// Count only distinct, coherent API-matched rows from the current display
// projection. This is a lower bound, not independent group chest state.
template<class Period>
std::optional<int32_t> DailyClaimProgressLowerBound(const Period& period){
    if(period.meta_reward_claimed||period.meta_progress_current<0||
       period.meta_progress_complete<=0||period.objectives.empty())return {};
    std::set<uint32_t> ids;
    int32_t claimed=0;
    for(const auto& o:period.objectives){
        if(!o.id||!ids.insert(o.id).second)return {};
        if(!o.liveOnly&&o.claimed&&o.isDone()){
            if(claimed<period.meta_progress_complete)++claimed;
        }
    }
    if(claimed<=period.meta_progress_current)return {};
    return claimed;
}
template<class Period>
bool VaultClaimed(const Period& period,bool requiresChest=false) {
    if (period.objectives.empty()) return false;
    for (const auto& objective : period.objectives)
        if (!objective.claimed) return false;
    // Daily/weekly group chest claims are independent of reward amount.
    if(requiresChest)return period.meta_reward_claimed;
    // Preserve the existing no-chest convention for other periods.
    return period.meta_reward_astral <= 0 || period.meta_reward_claimed;
}
template<class EntryContainer>
bool ClearsDone(const EntryContainer& entries) {
    return !entries.empty() &&
        std::all_of(entries.begin(), entries.end(),
                    [](const auto& entry) { return entry.done; });
}
} // namespace AlterEgo::SectionRefresh

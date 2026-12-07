#pragma once
// Canonical portable acquisition limits and timing, independent of private account demand.
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
namespace AlterEgo::RefreshEngine {
inline constexpr size_t PublicBulkIdLimit=200;
inline constexpr int64_t FailureSeconds=900, StaggerMaxSeconds=45;
inline int64_t Offset(const std::string& key){
    uint32_t h=2166136261u;
    for(unsigned char c:key){h^=c;h*=16777619u;}
    return h%(StaggerMaxSeconds+1); // stable 0-45 second spread on ordinary recurring requests
}
// Zero means no unresolved attempt. Equality is a possible same-second
// failure; successful producers clear their attempt. A newer success wins.
inline int64_t RetryUntil(int64_t success,int64_t attempt,int64_t now,
                          int64_t retry=FailureSeconds,bool manual=false){
    if(manual||attempt<=0||attempt<success||attempt>now||retry<=0||now-attempt>=retry)return 0;
    return attempt>std::numeric_limits<int64_t>::max()-retry?
        std::numeric_limits<int64_t>::max():attempt+retry;
}
enum class WaitReason { Current, Due, ActiveInterval, Stagger, LogoutGrace, SpecDebounce, Retry, ResetGrace };
struct Eligibility { WaitReason reason=WaitReason::Current; int64_t at=0; bool due=false; };
// Local admission pacing for ordinary consumers; never a failure clock.
inline Eligibility PaceDeferred(Eligibility ordinary,int64_t deferredUntil,int64_t now,bool manual=false){
    if(!manual&&deferredUntil>now&&(ordinary.due||(ordinary.at>0&&ordinary.at<deferredUntil))){
        if(ordinary.reason!=WaitReason::Retry)return {WaitReason::Stagger,deferredUntil,false};
    }
    return ordinary;
}
inline bool TimedFresh(int64_t success,int64_t now,int64_t interval,int64_t minimumEpoch=0){
    return success>0&&success<=now&&success>=minimumEpoch&&now-success<interval;
}
inline int64_t AddSeconds(int64_t stamp,int64_t seconds){
    return seconds>0&&stamp>std::numeric_limits<int64_t>::max()-seconds?
        std::numeric_limits<int64_t>::max():stamp+seconds;
}
// The ordinary clock, optional minimum epoch and recurring offset are
// common to status, timed owners and account-wide active storage.
inline Eligibility TimedEligibility(int64_t success,int64_t attempt,int64_t now,int64_t interval,
    bool manual=false,int64_t minimumEpoch=0,int64_t offset=0,int64_t retrySeconds=FailureSeconds){
    if(manual)return {WaitReason::Due,now,true};
    if(const auto retry=RetryUntil(success,attempt,now,retrySeconds))return {WaitReason::Retry,retry,false};
    if(success<=0||success>now||success<minimumEpoch)return {WaitReason::Due,now,true};
    const auto at=AddSeconds(AddSeconds(success,interval),offset);
    if(now>=at)return {WaitReason::Due,now,true};
    return {TimedFresh(success,now,interval,minimumEpoch)?WaitReason::Current:WaitReason::Stagger,at,false};
}
}

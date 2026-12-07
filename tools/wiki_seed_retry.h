#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>

namespace AlterEgo::WikiSeedHost {
// Bounded retry of the SAME request in an already working authenticated
// collection. HTTP 403 alone does not identify its cause; never retry an
// explicit permission/authentication denial or use an alternate identity.
inline constexpr unsigned WikiFailureLimit=5;
inline constexpr unsigned WikiDeferralLimit=3;
struct RetryDecision {
    bool retry=false;
    uint64_t seconds=0;
};
inline bool WikiTransient(long status,bool transportTransient,bool apiTemporary,
        bool denied,bool hardFailure,bool retryHeaderPresent,std::optional<uint64_t> retryAfter,
        bool acceptedHistory=false){
    if(denied||hardFailure||status==401||(retryHeaderPresent&&!retryAfter))return false;
    const bool established403=status==403&&acceptedHistory;
    if(status==403&&!established403&&!apiTemporary&&(!retryAfter||!*retryAfter))return false;
    return transportTransient||apiTemporary||status==429||status==502||status==503||
        status==504||established403||(status==403&&retryAfter&&*retryAfter);
}
// Authentication has no established session. Never treat an HTTP 403 as
// retryable at sign-in, even with a Retry-After; explicit denials remain blocked.
inline bool WikiAuthTransient(long status,bool transportTransient,bool apiTemporary,
        bool denied,bool hardFailure,bool retryHeaderPresent,std::optional<uint64_t> retryAfter){
    return status!=403&&WikiTransient(status,transportTransient,apiTemporary,denied,
        hardFailure,retryHeaderPresent,retryAfter,false);
}
// The next scheduled session is a new bounded retry sequence, but never
// shortens a recorded Retry-After or retries permanent access denials.
inline bool WikiNextDayDue(int64_t observed,int64_t notBefore,int64_t now){
    return observed>0&&notBefore>=observed&&now>=notBefore&&now/86400>observed/86400;
}
inline RetryDecision WikiRetry(long status,bool transportTransient,bool apiTemporary,
        bool denied,bool hardFailure,bool retryHeaderPresent,std::optional<uint64_t> retryAfter,
        unsigned consecutiveFailures,bool acceptedHistory=false){
    if(consecutiveFailures==0||consecutiveFailures>=WikiFailureLimit||
        !WikiTransient(status,transportTransient,apiTemporary,denied,hardFailure,retryHeaderPresent,retryAfter,acceptedHistory))return {};
    constexpr uint64_t delays[]={30,60,60,120};
    const uint64_t base=delays[consecutiveFailures-1];
    const auto delay=std::max(base,retryAfter.value_or(0));
    // If a server asks for a long delay, suspend instead of shortening it.
    // A later explicitly authorized resumption must respect that interval.
    if(delay>600)return {};
    return {true,delay};
}
class WikiRetryProgress {
    bool accepted_=false;
    unsigned failures_=0;
public:
    void AcceptedPage() noexcept{accepted_=true;failures_=0;}
    void RestoreAcceptedHistory(bool accepted,unsigned failures=0) noexcept{
        accepted_=accepted;failures_=std::min(failures,WikiFailureLimit);
    }
    unsigned Failures() const noexcept{return failures_;}
    bool AcceptedHistory() const noexcept{return accepted_;}
    // The caller has durably recorded a query-scope deferral.
    // This is a new independent query, not a renewed attempt at the failed one.
    void DeferredScope() noexcept{failures_=0;}
    RetryDecision Failure(long status,bool transient,bool temporary,bool denied,bool hardFailure,
            bool retryHeaderPresent,std::optional<uint64_t> retryAfter,bool authenticated){
        if(failures_<WikiFailureLimit)++failures_;
        return WikiRetry(status,transient,temporary,denied,hardFailure,retryHeaderPresent,retryAfter,
            failures_,authenticated&&accepted_);
    }
};
}

#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>

namespace AlterEgo::WikiSeedHost {
// Pure host policy. A bare 403 or an explicit permission/authentication
// denial never becomes retryable merely because the operator requested a scan.
struct RetryDecision {
    bool retry=false;
    uint64_t seconds=0;
};
inline RetryDecision WikiRetry(long status,bool transportTransient,bool apiTemporary,
        bool denied,bool hardFailure,bool retryHeaderPresent,std::optional<uint64_t> retryAfter,
        unsigned consecutiveFailures){
    if(denied||hardFailure||status==401||consecutiveFailures>=3||
        (retryHeaderPresent&&!retryAfter))return {};
    if(status==403&&!apiTemporary&&(!retryAfter||!*retryAfter))return {};
    const bool transient=transportTransient||apiTemporary||status==429||
        status==502||status==503||status==504||(status==403&&retryAfter&&*retryAfter);
    if(!transient)return {};
    const uint64_t base=consecutiveFailures==1?30:60;
    const auto delay=std::max(base,retryAfter.value_or(0));
    // If a server asks for a long delay, suspend instead of shortening it.
    // A later explicitly authorized resumption must respect that interval.
    if(delay>600)return {};
    return {true,delay};
}
}

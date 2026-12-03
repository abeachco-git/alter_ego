#pragma once
namespace AlterEgo::LoadoutAlert {
// A confirmed difference is a state, not an unread event. Unknown observations
// never assert mismatch. Pending refresh preserves the last confirmed state
// only while the exact character and expectation context remain unchanged.
enum class Observation { Unavailable, Awaiting, Match, Difference, Unverified };
inline constexpr bool Next(bool previous,bool sameContext,Observation evidence){
    return evidence==Observation::Difference||
        (evidence==Observation::Awaiting&&sameContext&&previous);
}
}

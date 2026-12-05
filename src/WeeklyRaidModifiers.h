#pragma once
#include <array>
#include <cstdint>
// Preserve the existing authored fallback; no new live source admission.
namespace AlterEgo::WeeklyRaidModifiers {
#include "WikiWeeklyRaidModifiers.inc"
inline constexpr int64_t Week=7*86400;
inline int Index(int64_t now){
    const auto diff=now-AnchorUtc;
    auto weeks=diff/Week;
    if(diff<0&&diff%Week!=0)--weeks;
    return static_cast<int>(((weeks+AnchorIndex)%8+8)%8);
}
inline uint32_t Emboldened(int64_t now){return Wings[Index(now)];}
inline uint32_t CallOfTheMists(int64_t now){return Wings[(Index(now)+CallOffset)%Wings.size()];}
}

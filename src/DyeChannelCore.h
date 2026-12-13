#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace AlterEgo::DyeChannels {
inline constexpr std::size_t PositionCount=4;
// -1 unknown, 0 known absent, 1 supported. Counts alone do not prove positions.
inline int Channel(int count,const std::vector<std::string>& materials,int position){
    if(position<0||static_cast<std::size_t>(position)>=PositionCount)return 0;
    if(position<(int)materials.size())return materials[position].empty()?0:1;
    if(count<0)return -1;
    if(!materials.empty()||count==0)return 0;
    return -1;
}
// Retrieved equipment supplies ordered observations for the actual item.
// Default skin metadata (including a count) is not evidence that a
// character-specific observed position is absent. Never compact holes.
inline int PositiveObserved(const std::vector<int>& dyes,std::size_t position){
    if(position>=PositionCount||position>=dyes.size())return 0;
    return dyes[position]>0?dyes[position]:0;
}
}

#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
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
enum class State { Unknown, Ambiguous, Remover, Color };
struct Observation {
    State state=State::Unknown;
    int id=0;
};
inline Observation Observe(const std::vector<int>& dyes,std::size_t position){
    if(position>=PositionCount||position>=dyes.size()||dyes[position]<0)return {};
    const auto id=dyes[position];
    if(id==0)return {State::Ambiguous,0}; // retrieved null or legacy zero
    if(id==1)return {State::Remover,1}; // public dye identity, not applicability
    return {State::Color,id};
}
inline int PositiveObserved(const std::vector<int>& dyes,std::size_t position){
    return Observe(dyes,position).id;
}
// API and durable cache share a positional representation. Null/legacy zero
// alone cannot prove applicability or removal. Invalid positions remain
// unknown without invalidating other equipment attributes or shifting dyes.
inline std::vector<int> ParseRetrieved(const nlohmann::json& field){
    if(!field.is_array()||field.size()>PositionCount)return {};
    std::vector<int> result;
    result.reserve(field.size());
    for(const auto& value:field){
        int id=-1;
        if(value.is_null())id=0;
        else if(value.is_number_unsigned()){
            const auto v=value.get<uint64_t>();
            if(v<=static_cast<uint64_t>(std::numeric_limits<int>::max()))id=static_cast<int>(v);
        }else if(value.is_number_integer()){
            const auto v=value.get<int64_t>();
            if(v>=0&&v<=std::numeric_limits<int>::max())id=static_cast<int>(v);
        }
        result.push_back(id);
    }
    return result;
}
}

#pragma once
#include <cstddef>
#include <array>
#include <map>
#include <optional>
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
inline constexpr int Unknown=-1, Inapplicable=-2;
using Layout=std::array<int,PositionCount>;
inline constexpr Layout UnknownLayout{-1,-1,-1,-1};
struct Geometry {
    std::optional<Layout> defaults;
    std::map<std::string,Layout> overrides;
    Layout For(const std::string& race,const std::string& gender)const{
        if(!defaults)return UnknownLayout;
        if(overrides.empty())return *defaults;
        if((race!="Asura"&&race!="Charr"&&race!="Human"&&race!="Norn"&&race!="Sylvari")||
            (gender!="Male"&&gender!="Female"))return UnknownLayout;
        const auto it=overrides.find(race+gender);
        return it==overrides.end()?*defaults:it->second;
    }
    bool operator==(const Geometry& other)const{return defaults==other.defaults&&overrides==other.overrides;}
};
inline nlohmann::json GeometryJson(const Geometry& g){
    if(!g.defaults)return nullptr;
    return nlohmann::json{{"default",*g.defaults},{"overrides",g.overrides}};
}
inline Geometry ParseGeometry(const nlohmann::json& j){
    Geometry g;
    if(!j.is_object()||!j.contains("default")||!j.contains("overrides"))return g;
    const auto layout=[](const nlohmann::json& v)->std::optional<Layout>{
        if(!v.is_array()||v.size()!=PositionCount)return {};
        Layout a{};
        for(size_t i=0;i<a.size();++i){
            if(!v[i].is_number_integer()||v[i]<-1||v[i]>1)return {};
            a[i]=v[i].get<int>();
        }
        return a;
    };
    g.defaults=layout(j.at("default"));
    const auto& overrides=j.at("overrides");
    if(!g.defaults||!overrides.is_object()||overrides.size()>32)return {};
    for(const auto& [key,v]:overrides.items()){
        const auto a=layout(v);
        if(key.empty()||key.size()>64||!a)return {};
        g.overrides.emplace(key,*a);
    }
    return g;
}
// Missing skin on a retrieved API row is its default convention; malformed
// or null skin evidence is unavailable. The nullable cache column stores
// unknown separately from the existing numeric zero/default convention.
inline std::optional<uint32_t> RetrievedSkin(const nlohmann::json& row,bool missingIsDefault){
    const auto it=row.find("skin");
    if(it==row.end())return missingIsDefault?std::optional<uint32_t>(0):std::nullopt;
    if(it->is_number_unsigned()){
        const auto n=it->get<uint64_t>();
        if(n<=UINT32_MAX)return static_cast<uint32_t>(n);
    }else if(it->is_number_integer()){
        const auto n=it->get<int64_t>();
        if(n>=0&&n<=UINT32_MAX)return static_cast<uint32_t>(n);
    }
    return {};
}
enum class State { Unknown, Ambiguous, Inapplicable, Remover, Color };
struct Observation {
    State state=State::Unknown;
    int id=0;
};
inline Observation Observe(const std::vector<int>& dyes,std::size_t position){
    if(position>=PositionCount||position>=dyes.size())return {};
    if(dyes[position]==Inapplicable)return {State::Inapplicable,0};
    if(dyes[position]<0)return {};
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

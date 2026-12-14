#pragma once
// Character-domain measurements. Missing cached measurements remain absent;
// fresh complete scopes require valid source fields. Reuse the checked integer
// conversion used by the durable character codecs.
#include "CharacterCacheNumbers.h"
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace AlterEgo::CharacterMeasurements {
using Json=nlohmann::json;
inline std::optional<int> Read(const Json& row,const char* key,int minimum=0,int maximum=(std::numeric_limits<int>::max)()){
    if(!row.is_object()||!row.contains(key))return std::nullopt;
    try{
        const int n=Cache::CharacterCacheNumbers::Integer<int>(row.at(key));
        if(n>=minimum&&n<=maximum)return n;
    }catch(const std::exception&){}
    return std::nullopt;
}
inline int Require(const Json& row,const char* key,int minimum=0,int maximum=(std::numeric_limits<int>::max)()){
    const auto value=Read(row,key,minimum,maximum);
    if(!value)throw std::runtime_error("Missing or invalid character measurement");
    return *value;
}
struct Craft {std::string discipline;std::optional<int> rating;bool active=false;};
struct Crafting {std::vector<Craft> rows;bool complete=false;};
inline Crafting DecodeCrafting(const Json& rows){
    Crafting out;
    if(!rows.is_array())return out;
    out.complete=true;
    for(const auto& row:rows){
        if(!row.is_object()||!row.contains("discipline")||!row.at("discipline").is_string()||
            !row.contains("active")||!row.at("active").is_boolean()){
            out.complete=false;continue;
        }
        auto name=row.at("discipline").get<std::string>();
        if(name.empty()){out.complete=false;continue;}
        const auto rating=Read(row,"rating");
        if(!rating)out.complete=false;
        out.rows.push_back({std::move(name),rating,row.at("active").get<bool>()});
    }
    std::stable_sort(out.rows.begin(),out.rows.end(),[](const Craft& a,const Craft& b){return a.active&&!b.active;});
    return out;
}
inline Json EncodeCrafting(const std::vector<std::string>& disciplines,const std::vector<int>& ratings,
                           const std::vector<bool>& active){
    auto rows=Json::array();
    for(size_t i=0;i<disciplines.size();++i){
        Json row={{"discipline",disciplines[i]}};
        if(i<ratings.size()&&ratings[i]>=0)row["rating"]=ratings[i];
        if(i<active.size())row["active"]=active[i];
        rows.push_back(std::move(row));
    }
    return rows;
}
inline std::string RatingText(int rating){return rating>=0?std::to_string(rating):"Unknown";}
}

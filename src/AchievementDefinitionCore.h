#pragma once
#include "AchievementNamesCore.h"
#include <memory>
#include <limits>
namespace AlterEgo::AchievementDefinitions {
using Json=nlohmann::json;
struct Bit {
    std::string type;
    uint32_t item_id=0;
    std::string text;
};
struct Definition {
    uint32_t id=0;
    std::string name,description,requirement,icon_url,type;
    std::vector<std::string> flags;
    int max_count=0,total_ap=0;
    std::vector<Bit> bits;
    std::vector<uint32_t> prerequisites;
};
using Ptr=std::shared_ptr<const Definition>;
inline int Nonnegative(const Json& value){
    if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||
       value.get<uint64_t>()>static_cast<uint64_t>((std::numeric_limits<int>::max)()))
        throw std::runtime_error("Invalid achievement tier");
    return value.get<int>();
}
inline Definition ParseApi(const Json& row){
    Definition d;
    d.id=AchievementNames::Id(row.at("id"));d.name=row.at("name").get<std::string>();
    if(d.name.empty())throw std::runtime_error("Empty achievement name");
    d.description=row.at("description").get<std::string>();d.requirement=row.at("requirement").get<std::string>();
    d.icon_url=row.value("icon","");d.type=row.at("type").get<std::string>();
    if(d.type.empty()||!row.at("flags").is_array()||!row.at("tiers").is_array())
        throw std::runtime_error("Incomplete achievement definition");
    for(const auto& flag:row.at("flags"))d.flags.push_back(flag.get<std::string>());
    if(row.contains("prerequisites")){
        if(!row.at("prerequisites").is_array())throw std::runtime_error("Invalid achievement prerequisites");
        for(const auto& id:row.at("prerequisites"))d.prerequisites.push_back(AchievementNames::Id(id));
    }
    if(row.contains("bits")){
        if(!row.at("bits").is_array())throw std::runtime_error("Invalid achievement bits");
        for(const auto& bit:row.at("bits")){
            Bit b;b.type=bit.at("type").get<std::string>();
            if(b.type.empty())throw std::runtime_error("Invalid achievement bit");
            if(bit.contains("id"))b.item_id=AchievementNames::Id(bit.at("id"));
            b.text=bit.value("text","");d.bits.push_back(std::move(b));
        }
    }
    for(const auto& tier:row.at("tiers")){
        const auto count=Nonnegative(tier.at("count")),points=Nonnegative(tier.at("points"));
        if(count<d.max_count||points>(std::numeric_limits<int>::max)()-d.total_ap)
            throw std::runtime_error("Invalid achievement tiers");
        d.max_count=count;d.total_ap+=points;
    }
    return d;
}
inline Json Encode(const Definition& d){
    Json bits=Json::array();
    for(const auto& bit:d.bits)bits.push_back({{"type",bit.type},{"item_id",bit.item_id},{"text",bit.text}});
    return {{"id",d.id},{"name",d.name},{"description",d.description},{"requirement",d.requirement},
        {"icon_url",d.icon_url},{"type",d.type},{"flags",d.flags},{"max_count",d.max_count},
        {"total_ap",d.total_ap},{"prerequisites",d.prerequisites},{"bits",std::move(bits)}};
}
}

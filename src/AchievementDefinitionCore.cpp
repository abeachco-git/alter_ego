#include "AchievementDefinitionCore.h"

namespace AlterEgo::AchievementDefinitions {
Definition ParseApi(const Json& row){
    Definition d;
    d.id=AchievementNames::Id(row.at("id"));d.name=row.at("name").get<std::string>();
    d.description=row.at("description").get<std::string>();d.requirement=row.at("requirement").get<std::string>();
    // Some valid ArenaNet definitions omit the top-level type. The existing
    // string projection uses empty for unreported type; present non-text is invalid.
    d.icon_url=row.value("icon","");d.type=row.value("type",std::string{});
    if(!row.at("flags").is_array()||!row.at("tiers").is_array())
        throw std::runtime_error("Incomplete achievement definition");
    for(const auto& flag:row.at("flags"))d.flags.push_back(flag.get<std::string>());
    if(row.contains("prerequisites")){
        if(!row.at("prerequisites").is_array())throw std::runtime_error("Invalid achievement prerequisites");
        for(const auto& id:row.at("prerequisites"))d.prerequisites.push_back(AchievementNames::Id(id));
    }
    if(row.contains("bits")){
        const auto bits=ProjectBits(row.at("bits"),true);
        if(bits.is_array())for(const auto& bit:bits)d.bits.push_back(DisplayBit(bit));
    }
    for(const auto& tier:row.at("tiers")){
        const auto count=Nonnegative(tier.at("count")),points=Nonnegative(tier.at("points"));
        if(count<d.max_count||points>(std::numeric_limits<int>::max)()-d.total_ap)
            throw std::runtime_error("Invalid achievement tiers");
        d.max_count=count;d.total_ap+=points;
    }
    ApplyDetails(d,ExtraFields(row));
    return d;
}

Definition DecodeStored(const Json& row){
    Definition d;
    d.id=AchievementNames::Id(row.at("id"));
    d.name=row.at("name").get<std::string>();
    d.description=row.at("description").get<std::string>();
    d.requirement=row.at("requirement").get<std::string>();
    d.icon_url=row.at("icon_url").get<std::string>();
    d.type=row.at("type").get<std::string>();
    d.flags=row.at("flags").get<std::vector<std::string>>();
    d.max_count=Nonnegative(row.at("max_count"));
    d.total_ap=Nonnegative(row.at("total_ap"));
    d.prerequisites=row.at("prerequisites").get<std::vector<uint32_t>>();
    if(row.contains("bits")&&row.at("bits").is_array())
        for(const auto& bit:ProjectBits(row.at("bits"),false))d.bits.push_back(DisplayBit(bit));
    ApplyDetails(d,ExtraFields(row));
    return d;
}

PublicSource::Normalized NormalizeApiBatch(const std::set<uint32_t>& expected,const Json& raw,
        std::map<uint32_t,Ptr>* definitions){
    return PublicSource::Normalize("achievements",&expected,raw,AchievementNames::Id,[&](const Json& row){
        auto d=ParseApi(row);
        auto projected=EncodeObservation(d,row);
        if(definitions)definitions->emplace(d.id,std::make_shared<const Definition>(std::move(d)));
        return projected;
    });
}
}

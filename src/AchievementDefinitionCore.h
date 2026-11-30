#pragma once
#include "AchievementNamesCore.h"
#include <memory>
#include <limits>
#include <optional>
#include "ReferenceExtras.h"
namespace AlterEgo::AchievementDefinitions {
using Json=nlohmann::json;
struct Bit {
    std::string type;
    uint32_t item_id=0;
    std::string text;
};
struct Tier { int count=0,points=0; };
struct Reward {
    std::string type;
    std::optional<uint32_t> id;
    std::optional<int> count;
    std::optional<std::string> region;
};
struct Definition {
    uint32_t id=0;
    std::string name,description,requirement,icon_url,type;
    std::vector<std::string> flags;
    int max_count=0,total_ap=0;
    std::vector<Bit> bits;
    std::vector<uint32_t> prerequisites;
    std::optional<std::string> locked_text;
    std::optional<int> point_cap;
    std::optional<std::vector<Tier>> tiers;
    std::optional<std::vector<Reward>> rewards;
};
using Ptr=std::shared_ptr<const Definition>;
inline int Nonnegative(const Json& value){
    if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||
       value.get<uint64_t>()>static_cast<uint64_t>((std::numeric_limits<int>::max)()))
        throw std::runtime_error("Invalid achievement tier");
    return value.get<int>();
}
// ArenaNet reports -1 as an explicit point-cap sentinel, not a negative tier.
inline int PointCap(const Json& value){
    if(value.is_number_integer()&&!value.is_number_unsigned()&&value.get<int64_t>()==-1)return -1;
    try{return Nonnegative(value);}
    catch(const std::runtime_error&){throw std::runtime_error("Invalid achievement point cap");}
}
// Keep source collection-bit ordinals even for blank recipe-unlock records.
// Only the source id spelling differs from the transient SQL projection.
inline Json ProjectBits(const Json& bits,bool api){
    if(bits.is_null())return nullptr;
    if(!bits.is_array()||bits.size()>65536)throw std::runtime_error("Invalid achievement bits");
    Json out=Json::array();
    for(const auto& bit:bits){
        if(!bit.is_object())throw std::runtime_error("Invalid achievement bit");
        Json value=Json::object();
        for(const char* key:{"type","text"}){
            if(!bit.contains(key))continue;
            const auto& v=bit.at(key);
            if(!v.is_null()&&(!v.is_string()||v.get_ref<const std::string&>().size()>8192||
                (std::string(key)=="type"&&v.get_ref<const std::string&>().empty())))
                throw std::runtime_error("Invalid achievement bit text");
            value[key]=v;
        }
        const char* idKey=api?"id":"item_id";
        if(bit.contains(idKey)){
            const auto& id=bit.at(idKey);
            value["item_id"]=id.is_null()?Json(nullptr):Json(api?AchievementNames::Id(id):ReferenceExtras::Unsigned(id));
        }
        out.push_back(std::move(value));
    }
    return out;
}
inline Bit DisplayBit(const Json& row){
    Bit b;
    if(row.contains("type")&&!row.at("type").is_null())b.type=row.at("type").get<std::string>();
    if(row.contains("item_id")&&!row.at("item_id").is_null())b.item_id=row.at("item_id").get<uint32_t>();
    if(row.contains("text")&&!row.at("text").is_null())b.text=row.at("text").get<std::string>();
    return b;
}
inline Json ExtraFields(const Json& row);
inline void ApplyDetails(Definition& d,const Json& extras){
    if(extras.contains("locked_text"))d.locked_text=extras.at("locked_text").get<std::string>();
    if(extras.contains("point_cap"))d.point_cap=extras.at("point_cap").get<int>();
    if(extras.contains("tiers")){
        d.tiers.emplace();
        for(const auto& t:extras.at("tiers"))d.tiers->push_back({t.at("count").get<int>(),t.at("points").get<int>()});
    }
    if(extras.contains("rewards")){
        d.rewards.emplace();
        for(const auto& v:extras.at("rewards")){
            Reward reward;reward.type=v.at("type").get<std::string>();
            if(v.contains("id"))reward.id=v.at("id").get<uint32_t>();
            if(v.contains("count"))reward.count=v.at("count").get<int>();
            if(v.contains("region"))reward.region=v.at("region").get<std::string>();
            d.rewards->push_back(std::move(reward));
        }
    }
}
inline Definition ParseApi(const Json& row){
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
// Preserve the complete validated source observation independently of display.
inline Json ExtraFields(const Json& row){
    Json out=Json::object();
    if(row.contains("locked_text")){
        const auto& v=row.at("locked_text");
        if(!v.is_string()||v.get_ref<const std::string&>().size()>8192)throw std::runtime_error("Invalid locked text");
        out["locked_text"]=v;
    }
    if(row.contains("point_cap"))out["point_cap"]=PointCap(row.at("point_cap"));
    if(row.contains("tiers")){
        const auto& tiers=row.at("tiers");
        if(!tiers.is_array()||tiers.size()>4096)throw std::runtime_error("Invalid achievement tiers");
        out["tiers"]=Json::array();
        int previous=0,total=0;
        for(const auto& t:tiers){
            const int count=Nonnegative(t.at("count")),points=Nonnegative(t.at("points"));
            if(count<previous||points>(std::numeric_limits<int>::max)()-total)throw std::runtime_error("Invalid achievement tiers");
            previous=count;total+=points;
            out["tiers"].push_back({{"count",count},{"points",points}});
        }
    }
    if(row.contains("rewards")){
        const auto& rewards=row.at("rewards");
        if(!rewards.is_array()||rewards.size()>4096)throw std::runtime_error("Invalid achievement rewards");
        out["rewards"]=Json::array();
        for(const auto& reward:rewards){
            auto type=ReferenceExtras::Text(reward.at("type"));
            if(type.empty())throw std::runtime_error("Empty achievement reward type");
            Json v={{"type",type}};
            if(reward.contains("id"))v["id"]=AchievementNames::Id(reward.at("id"));
            if(reward.contains("count"))v["count"]=Nonnegative(reward.at("count"));
            if(reward.contains("region"))v["region"]=ReferenceExtras::Text(reward.at("region"));
            out["rewards"].push_back(std::move(v));
        }
    }
    return out;
}
// SQL projection uses normalized bit keys and retains the same validated
// optional details as the live observation. No render-time database access.
inline Definition DecodeStored(const Json& row){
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
inline bool HasFlag(const Definition& d,const std::string& flag){
    return std::find(d.flags.begin(),d.flags.end(),flag)!=d.flags.end();
}
inline Json Encode(const Definition& d){
    Json bits=Json::array();
    for(const auto& bit:d.bits)bits.push_back({{"type",bit.type},{"item_id",bit.item_id},{"text",bit.text}});
    return {{"id",d.id},{"name",d.name},{"description",d.description},{"requirement",d.requirement},
        {"icon_url",d.icon_url},{"type",d.type},{"flags",d.flags},{"max_count",d.max_count},
        {"total_ap",d.total_ap},{"prerequisites",d.prerequisites},{"bits",std::move(bits)}};
}
inline Json EncodeObservation(const Definition& d,const Json& raw){
    auto row=Encode(d);
    ReferenceExtras::Merge(row,ExtraFields(raw));
    if(raw.contains("bits"))row["bits"]=ProjectBits(raw.at("bits"),true);
    else row.erase("bits");
    return row;
}
// Qualify all retained fields within the per-ID isolation boundary.
inline PublicSource::Normalized NormalizeApiBatch(const std::set<uint32_t>& expected,const Json& raw,
        std::map<uint32_t,Ptr>* definitions=nullptr){
    return PublicSource::Normalize("achievements",&expected,raw,AchievementNames::Id,[&](const Json& row){
        auto d=ParseApi(row);
        auto projected=EncodeObservation(d,row);
        if(definitions)definitions->emplace(d.id,std::make_shared<const Definition>(std::move(d)));
        return projected;
    });
}
}

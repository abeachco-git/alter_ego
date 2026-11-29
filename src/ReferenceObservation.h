#pragma once
#include "ReferenceMetadataCache.h"
#include "SkillEditCore.h"
#include <climits>
namespace AlterEgo {
using nlohmann::json;
    // Strip HTML-like tags from GW2 API descriptions
    inline std::string StripHtmlTags(const std::string& input) {
        std::string result;
        result.reserve(input.size());
        bool in_tag = false;
        for (size_t i = 0; i < input.size(); i++) {
            if (input[i] == '<') {
                if (i + 3 < input.size() && input[i+1] == 'b' && input[i+2] == 'r' && input[i+3] == '>') {
                    result += '\n';
                    i += 3;
                    continue;
                }
                in_tag = true;
            } else if (input[i] == '>') {
                in_tag = false;
            } else if (!in_tag) {
                result += input[i];
            }
        }
        return result;
    }

    // Parse network data to the durable projection before touching live state.
    inline json ReferenceObservation(Cache::ReferenceDataset dataset,const json& raw){
        using D=Cache::ReferenceDataset;
        const auto id=Cache::ReferenceId(raw.at("id"));
        const auto name=raw.at("name").get<std::string>();
        if(!id||name.empty())throw std::runtime_error("Invalid reference identity");
        json row={{"id",id},{"name",name}};
        if(dataset!=D::ItemStats)row["icon"]=raw.value("icon",std::string{});
        switch(dataset){
        case D::Specializations:
            for(const char* key:{"background","profession","profession_icon","profession_icon_big"})
                row[key]=raw.value(key,std::string{});
            row["elite"]=raw.value("elite",false);
            if(raw.contains("weapon_trait"))row["weapon_trait"]=Cache::SpecializationWeaponTrait(raw.at("weapon_trait"));
            for(const char* key:{"minor_traits","major_traits"}){
                row[key]=json::array();
                if(raw.contains(key)){
                    if(!raw.at(key).is_array())throw std::runtime_error("Invalid trait list");
                    for(const auto& v:raw.at(key))row[key].push_back(Cache::ReferenceId(v));
                }
            }
            break;
        case D::Traits:
        case D::Skills:
            row["description"]=StripHtmlTags(raw.value("description",std::string{}));
            if(raw.contains("facts"))row["facts"]=raw.at("facts");
            ReferenceExtras::Merge(row,ReferenceExtras::Project(raw,dataset==D::Skills));
            if(dataset==D::Traits){
                for(const char* key:{"tier","order"}){
                    const auto value=Cache::ReferenceInteger(raw,key);
                    if(value<0||value>INT_MAX)throw std::runtime_error("Invalid trait position");
                    row[key]=value;
                }
                row["slot"]=raw.value("slot",std::string{});
            }else{
                row["type"]=raw.value("type",std::string{});
                row["specialization"]=raw.contains("specialization")?Cache::ReferenceId(raw.at("specialization")):0u;
                row["professions"]=raw.value("professions",std::vector<std::string>{});
                if(auto flag=SkillEdit::NoUnderwaterFlag(raw))row["no_underwater"]=*flag;
            }
            break;
        case D::ItemStats:
            return ReferenceExtras::StatObservation(raw);
        default:throw std::runtime_error("Unsupported partial reference dataset");
        }
        return row;
    }

// Public color API projection. Missing material RGB uses the base color,
// matching the existing live renderer; malformed RGB is never accepted.
inline json DyeObservation(const json& raw){
    const auto id=Cache::ReferenceId(raw.at("id"));
    const auto name=raw.at("name").get<std::string>();
    if(id>INT_MAX||name.empty())throw std::runtime_error("Invalid dye");
    auto rgb=[](const json& a){
        if(!a.is_array()||a.size()!=3)throw std::runtime_error("Invalid dye RGB");
        const json wrapper={{"rgb",a}};
        return json::array({Cache::ReferenceChannel(wrapper,"rgb",0),
            Cache::ReferenceChannel(wrapper,"rgb",1),Cache::ReferenceChannel(wrapper,"rgb",2)});
    };
    auto base=rgb(raw.at("base_rgb"));
    json row={{"id",id},{"name",name},{"base",base}};
    for(const char* key:{"cloth","leather","metal"})
        row[key]=raw.contains(key)&&raw.at(key).contains("rgb")?rgb(raw.at(key).at("rgb")):base;
    json extras=raw;
    extras["material_properties"]=json::object();
    for(const char* key:{"cloth","leather","metal","fur"})if(raw.contains(key))
        extras["material_properties"][key]=raw.at(key);
    ReferenceExtras::Merge(row,ReferenceExtras::ProjectDye(extras));
    return row;
}
}

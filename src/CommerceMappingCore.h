#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
namespace AlterEgo::CommerceMapping {
using Json=nlohmann::json;
    // Cultural armor vendor prices (coin) by tier and slot.
    // Prices are fixed and never change.
    inline int GetCulturalArmorPrice(int level, const std::string& slot) {
        // Tier from item level: T1=35, T2=60, T3=80
        int tier = 0;
        if (level <= 35) tier = 1;
        else if (level <= 60) tier = 2;
        else tier = 3;

        // slot from item details.type: Boots, Coat, Gloves, Helm, Leggings, Shoulders
        std::string s = slot;
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){return static_cast<char>(std::tolower(c));});

        if (tier == 1) {
            if (s == "boots")     return 3400;
            if (s == "gloves")    return 3400;
            if (s == "helm")      return 4000;
            if (s == "shoulders") return 4000;
            if (s == "leggings")  return 6000;
            if (s == "coat")      return 8000;
        } else if (tier == 2) {
            if (s == "boots")     return 20000;
            if (s == "gloves")    return 20000;
            if (s == "helm")      return 20000;
            if (s == "shoulders") return 20000;
            if (s == "leggings")  return 35000;
            if (s == "coat")      return 50000;
        } else if (tier == 3) {
            if (s == "boots")     return 100000;
            if (s == "gloves")    return 100000;
            if (s == "helm")      return 100000;
            if (s == "shoulders") return 100000;
            if (s == "leggings")  return 175000;
            if (s == "coat")      return 250000;
        }
        return 0;
    }


// Exact deterministic skin links from consumable details; callers own item
// type eligibility and market policy. Preserve the existing Commerce contract.
template<class Add> inline void VisitUnlockSkins(const Json& details,Add add){
    if(!details.is_object())return;
    const auto kind=details.value("type",std::string());
    if((kind=="Unlock"||kind=="Transmutation")&&details.contains("skins")&&details["skins"].is_array())
        for(const auto& id:details["skins"])if(id.is_number_unsigned())add(id.get<uint32_t>());
}

template<class Tradeable>
inline void Observe(const Json& item,const Tradeable& tradeable,
    std::unordered_map<uint32_t,std::vector<uint32_t>>& skin_map,
    std::unordered_map<uint32_t,std::string>& item_names,
    std::unordered_map<uint32_t,int>& vendor_map){
    const auto item_id=item.at("id").get<uint32_t>();
    const auto type=item.value("type",std::string{});
    const uint32_t default_skin=item.value("default_skin",uint32_t(0));
    const bool equipment=type=="Armor" || type=="Weapon" || type=="Back";
    if(tradeable.count(item_id)) {
        auto add=[&](uint32_t skin) {
            if(!skin) return;
            auto& ids=skin_map[skin];
            if(std::find(ids.begin(),ids.end(),item_id)==ids.end()) ids.push_back(item_id);
            item_names[item_id]=item.value("name",std::string());
        };
        if(equipment) add(default_skin);
        if(type=="Consumable"&&item.contains("details"))VisitUnlockSkins(item["details"],add);
    }
    if(!equipment || !default_skin) return;

    // Detect cultural armor: Armor with race restrictions
    if (type == "Armor" && item.contains("restrictions") &&
        item["restrictions"].is_array() && !item["restrictions"].empty()) {
        bool hasRace = false;
        for (const auto& r : item["restrictions"]) {
            std::string rs = r.get<std::string>();
            if (rs == "Asura" || rs == "Charr" || rs == "Human" ||
                rs == "Norn" || rs == "Sylvari") {
                hasRace = true;
                break;
            }
        }
        if (hasRace) {
            int level = item.value("level", 0);
            std::string slot;
            if (item.contains("details") && item["details"].is_object()) {
                slot = item["details"].value("type", "");
            }
            int vendorPrice = GetCulturalArmorPrice(level, slot);
            if (vendorPrice > 0) {
                auto old=vendor_map.find(default_skin);
                if(old==vendor_map.end() || vendorPrice<old->second) vendor_map[default_skin]=vendorPrice;
            }
        }
    }
}
inline Json Encode(const std::unordered_map<uint32_t,std::vector<uint32_t>>& skin_map,
    const std::unordered_map<uint32_t,std::string>& item_names,
    const std::unordered_map<uint32_t,int>& vendor_map){
    Json skins=Json::object(),names=Json::object(),vendors=Json::object();
    for(const auto& kv:skin_map)skins[std::to_string(kv.first)]=kv.second;
    for(const auto& kv:item_names)names[std::to_string(kv.first)]=kv.second;
    for(const auto& kv:vendor_map)vendors[std::to_string(kv.first)]=kv.second;
    return {{"version",2},{"skins",skins},{"names",names},{"vendors",vendors}};
}
}

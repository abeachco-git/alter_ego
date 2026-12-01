#pragma once
// Shared public definition formatting. No equipped-instance presentation or private state.
#include <string>
#include <vector>
#include <cstdint>
#include <limits>
#include <optional>
#include <algorithm>
#include <utility>
namespace AlterEgo::TooltipCore {
inline const char* FriendlyAttribute(const std::string& attr){
    if(attr=="CritDamage")return "Ferocity";
    if(attr=="ConditionDamage")return "Condition Damage";
    if(attr=="ConditionDuration")return "Expertise";
    if(attr=="BoonDuration")return "Concentration";
    if(attr=="Healing"||attr=="HealingPower")return "Healing Power";
    if(attr=="AgonyResistance")return "Agony Resistance";
    return attr.c_str();
}
// Definition-only facts. No instance ownership, binding, selected stats or
// inferred effective effects. Consumers choose the parts appropriate to context.
enum ItemDefinitionPart : unsigned {
    ItemType=1u, ItemCombat=2u, ItemAttributes=4u, ItemEffects=8u,
    ItemDescription=16u, ItemAcquisition=32u, ItemUtility=64u, ItemAll=127u
};
struct ItemDefinitionLine { unsigned part; std::string text; };
inline const char* WeaponTypeLabel(const std::string& name){
    if(name=="Harpoon")return "Spear";
    if(name=="Speargun")return "Harpoon Gun";
    return name.c_str();
}
template<class Json> std::vector<ItemDefinitionLine> DefinitionLines(
    const std::string& type,const std::string& rarity,const std::string& description,
    const Json& details,unsigned parts=ItemAll,bool showFixedHeading=true){
    std::vector<ItemDefinitionLine> out;
    auto add=[&](unsigned part,std::string line){
        if(!(parts&part)||line.empty())return;
        if((part==ItemEffects||part==ItemDescription)&&std::any_of(out.begin(),out.end(),[&](const auto& prior){return prior.text==line;}))return;
        out.push_back({part,std::move(line)});
    };
    auto str=[](const Json& j,const char* key){
        if(!j.is_object())return std::string{};
        auto it=j.find(key);return it!=j.end()&&it->is_string()?it->template get<std::string>():std::string{};
    };
    auto integer=[](const Json& j,const char* key)->std::optional<int64_t>{
        if(!j.is_object())return std::nullopt;
        auto it=j.find(key);if(it==j.end())return std::nullopt;
        if(it->is_number_unsigned()){
            const auto v=it->template get<uint64_t>();
            if(v>static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))return std::nullopt;
            return static_cast<int64_t>(v);
        }
        if(it->is_number_integer())return it->template get<int64_t>();
        return std::nullopt;
    };
    auto subtype=str(details,"type"),weight=str(details,"weight_class");
    if(subtype.empty())subtype=type;
    if(!subtype.empty())subtype=WeaponTypeLabel(subtype);
    add(ItemType,weight.empty()?subtype:subtype.empty()?weight:weight+" "+subtype);
    const auto defense=integer(details,"defense"),lo=integer(details,"min_power"),hi=integer(details,"max_power");
    if(defense&&*defense>0)add(ItemCombat,"Defense: "+std::to_string(*defense));
    if(lo&&hi&&*lo>=0&&*hi>=*lo)add(ItemCombat,"Weapon Strength: "+std::to_string(*lo)+" - "+std::to_string(*hi));
    const auto charges=integer(details,"charges");
    if(charges&&*charges>=0&&*charges<=UINT32_MAX)add(ItemUtility,"Definition charges: "+std::to_string(*charges));
    const auto size=integer(details,"size");
    if(type=="Bag"&&size&&*size>=0&&*size<=UINT32_MAX)add(ItemUtility,"Capacity: "+std::to_string(*size)+" slots");
    if(type=="Weapon"){
        const auto damage=str(details,"damage_type");
        if(!damage.empty())add(ItemCombat,"Damage type: "+damage);
    }
    if(details.is_object()){
        const auto slots=details.find("infusion_slots");
        if(slots!=details.end()&&slots->is_array()&&slots->size()<=128&&
           std::all_of(slots->begin(),slots->end(),[](const auto& s){return s.is_object();}))
            add(ItemUtility,"Definition infusion slots: "+std::to_string(slots->size()));
    }
    const bool legendaryRelic=type=="Relic"&&rarity=="Legendary";
    if(details.is_object()){
        auto infix=details.find("infix_upgrade");
        if(infix!=details.end()&&infix->is_object()){
            auto attrs=infix->find("attributes");
            if((parts&ItemAttributes)&&attrs!=infix->end()&&attrs->is_array()){
                bool first=true;
                for(const auto& attr:*attrs){
                    const auto name=str(attr,"attribute");const auto mod=integer(attr,"modifier");
                    if(name.empty()||!mod||!*mod)continue;
                    if(first){if(showFixedHeading)add(ItemAttributes,"Fixed definition attributes");first=false;}
                    add(ItemAttributes,(*mod>0?"+":"")+std::to_string(*mod)+" "+FriendlyAttribute(name));
                }
            }
            auto buff=infix->find("buff");
            if(!legendaryRelic&&buff!=infix->end())add(ItemEffects,str(*buff,"description"));
        }
        auto bonuses=details.find("bonuses");
        if(!legendaryRelic&&(parts&ItemEffects)&&bonuses!=details.end()&&bonuses->is_array()){
            size_t index=0;
            for(const auto& bonus:*bonuses){
                ++index;if(bonus.is_string()&&!bonus.template get_ref<const std::string&>().empty())
                    add(ItemEffects,"("+std::to_string(index)+"): "+bonus.template get<std::string>());
            }
        }
    }
    if(legendaryRelic)add(ItemDescription,"The API does not expose which relic effect this legendary relic is emulating.");
    else add(ItemDescription,description);
    return out;
}
}

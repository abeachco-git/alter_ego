#pragma once
#include "GearEditCore.h"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <limits>
namespace AlterEgo::GearEdit {
using GearJson=nlohmann::json;
// Child customization owns a lossless copy. A provisional missing slot is
// available to controls but is never returned to the parent on inspection.
struct ComponentSlotDraft {
    GearJson original,working;
    std::string slot;
    bool insertedGear=false,insertedSlot=false;
    bool Begin(const GearJson& source,const std::string& key){
        if(!source.is_object()||(source.contains("gear")&&!source.at("gear").is_object()))return false;
        original=working=source;slot=key;
        insertedGear=!working.contains("gear");
        if(insertedGear)working["gear"]=GearJson::object();
        insertedSlot=!working.at("gear").contains(slot);
        if(insertedSlot)working["gear"][slot]=GearJson::object();
        return true;
    }
    GearJson Result() const{
        auto result=working;
        if(insertedSlot&&result.contains("gear")&&result.at("gear").contains(slot)&&result.at("gear").at(slot)==GearJson::object())
            result["gear"].erase(slot);
        if(insertedGear&&result.contains("gear")&&result.at("gear").empty())result.erase("gear");
        return result;
    }
    bool Changed() const{return Result()!=original;}
};
// Apply an explicit field operation without constructing absent slots for
// rejected or no-op edits. Both context paste and bulk buttons use this path.
template<class Apply> size_t EditComponentSlots(GearJson& data,const std::vector<std::string>& slots,Apply apply){
    if(!data.is_object()||(data.contains("gear")&&!data.at("gear").is_object()))return 0;
    size_t changed=0;
    for(const auto& slot:slots){
        const bool present=data.contains("gear")&&data.at("gear").contains(slot);
        const auto original=present?data.at("gear").at(slot):GearJson::object();
        auto candidate=original;
        if(apply(slot,candidate)&&candidate!=original){
            data["gear"][slot]=std::move(candidate);++changed;
        }
    }
    return changed;
}
// Only a Weapons component owns terrestrial physical weapon configuration.
// A shared upgrade component must not inherit an offhand restriction from
// an unrelated Loadout or imported non-owned extension.
template<class IsBlocked> bool ComponentPhysicalSlotBlocked(const std::string& kind,IsBlocked isBlocked){
    return kind=="weapons"&&isBlocked();
}
inline bool ComponentOwnsField(const std::string& kind,const std::string& slot,CopyField field);
// Preserve unknown slot fields on explicit mode changes. The standalone
// Infusions component owns only terrestrial infusion fields, not aquatic gear.
inline void ClearComponentInfusionSlots(GearJson& data) {
    if(!data.contains("gear")||!data["gear"].is_object())return;
    auto& gear=data["gear"];
    for(auto it=gear.begin();it!=gear.end();){
        bool removed=false;
        if(ComponentOwnsField("infusions",it.key(),CopyField::Infusions)&&it.value().is_object())for(const char* key:{"infusion_ids","infusion_attributes","infusion_snapshot","infusion"})
            removed=it.value().erase(key)>0||removed;
        if(removed&&it.value().empty())it=gear.erase(it);else ++it;
    }
    if(gear.empty())data.erase("gear");
}
inline void ClearComponentInfusionTotals(GearJson& data) {
    for(const char* key:{"infusion_totals","infusion_summary_present","infusion_ar_total","infusion_stat_totals"})data.erase(key);
}
inline bool ComponentOwnsField(const std::string& kind,const std::string& slot,CopyField field){
    const bool water=kind=="aquatic"&&EquipmentChoice::IsAquaticGearSlot(slot);
    const bool armor=slot=="Helm"||slot=="Shoulders"||slot=="Coat"||slot=="Gloves"||slot=="Leggings"||slot=="Boots";
    const bool weapon=slot=="WeaponA1"||slot=="WeaponA2"||slot=="WeaponB1"||slot=="WeaponB2";
    const bool trinket=slot=="Backpack"||slot=="Accessory1"||slot=="Accessory2"||slot=="Amulet"||slot=="Ring1"||slot=="Ring2";
    if(field==CopyField::Stats)return water||(kind=="armor"&&armor)||(kind=="trinkets"&&trinket)||(kind=="weapons"&&weapon);
    if(field==CopyField::Upgrade)return water||(kind=="runes"&&armor)||(kind=="sigils"&&weapon);
    if(field==CopyField::Infusions)return (water||(kind=="infusions"&&(armor||weapon||trinket)))&&slot!="Amulet"&&slot!="Relic";
    return field==CopyField::Relic&&kind=="relic";
}
// Restore only fields owned by the terrestrial infusion component. Never
// overwrite the whole gear object when returning to a prior draft mode.
inline void RestoreComponentInfusionSlots(GearJson& data,const GearJson& prior){
    if(!prior.contains("gear")||!prior.at("gear").is_object())return;
    if(data.contains("gear")&&!data.at("gear").is_object())return;
    for(auto it=prior.at("gear").begin();it!=prior.at("gear").end();++it){
        if(!ComponentOwnsField("infusions",it.key(),CopyField::Infusions)||!it.value().is_object())continue;
        if(data.contains("gear")&&data.at("gear").contains(it.key())&&!data.at("gear").at(it.key()).is_object())continue;
        for(const char* key:{"infusion_ids","infusion_attributes","infusion_snapshot","infusion"})
            if(it.value().contains(key))data["gear"][it.key()][key]=it.value().at(key);
    }
}
// A standalone weapon edit can invalidate its exact identity and displace
// its own offhand, but must not mutate independently referenced upgrades.
inline bool ApplyComponentWeaponChange(GearJson& gear,const std::string& slot,const std::string& next,bool twoHanded){
    if(!gear.is_object()||!gear.contains(slot)||!gear.at(slot).is_object()||
       !EquipmentChoice::WeaponEnvironmentAllowed(slot,next))return false;
    auto& item=gear.at(slot);
    auto existing=item.find("weapon_type");
    if(existing!=item.end()&&!existing->is_string())return false;
    const auto current=existing==item.end()?std::string{}:existing->get<std::string>();
    const auto plan=EquipmentChoice::PlanWeaponChange(slot,current,next,twoHanded);
    if(!plan.changed)return false;
    if(next.empty())item.erase("weapon_type");else item["weapon_type"]=next;
    item.erase("item_id");item.erase("item_name");
    if(!plan.displacedOffhand.empty()&&gear.contains(plan.displacedOffhand)){
        auto& offhand=gear[plan.displacedOffhand];
        if(offhand.is_object()){
            for(const char* key:{"weapon_type","item_id","item_name","stat_id","stat_name"})offhand.erase(key);
            if(offhand.empty())gear.erase(plan.displacedOffhand);
        }
        // Unrecognized imported evidence is retained, even when displaced.
    }
    return true;
}
// Exact item changes are deliberately independent of stats and installed
// upgrades. Preserve opaque imported representations until explicitly resolved.
inline bool ComponentExactItemEditable(const GearJson& part){
    return part.is_object()&&(!part.contains("item_id")||
        (part.at("item_id").is_number_integer()&&part.at("item_id")>=0&&part.at("item_id")<=UINT32_MAX))&&
        (!part.contains("item_name")||part.at("item_name").is_string());
}
inline bool ApplyComponentExactItem(GearJson& part,uint32_t id){
    if(!ComponentExactItemEditable(part))return false;
    if(part.contains("item_id")&&part.at("item_id")==id&&id)return false;
    if(id)part["item_id"]=id;else part.erase("item_id");
    part.erase("item_name");return true;
}
// Accept only known, typed fields. Never reinterpret an unfamiliar imported
// representation as an empty value or silently overwrite it on paste.
template<class Slot> bool ReadComponentField(const GearJson& part,CopyField field,
    bool armor,Slot& out,bool requirePresent=true){
    if(!part.is_object())return false;
    bool any=false;
    auto id=[&](const char* key,uint32_t& dest){
        if(!part.contains(key))return true;
        any=true;const auto& v=part.at(key);
        if(!v.is_number_integer()||v<0||v>std::numeric_limits<uint32_t>::max())return false;
        dest=v.get<uint32_t>();return true;
    };
    auto str=[&](const char* key,std::string& dest){
        if(!part.contains(key))return true;
        any=true;const auto& v=part.at(key);if(!v.is_string())return false;
        dest=v.get<std::string>();return true;
    };
    bool ok=false;
    if(field==CopyField::Stats)ok=id("stat_id",out.stat_id)&&str("stat_name",out.stat_name);
    if(field==CopyField::Upgrade){
        if(armor)ok=id("rune_id",out.rune_id)&&str("rune",out.rune);
        else ok=id("sigil_id",out.sigil_id)&&str("sigil",out.sigil)&&id("sigil2_id",out.sigil2_id)&&str("sigil2",out.sigil2);
    }
    if(field==CopyField::Infusions){
        ok=true;
        if(part.contains("infusion_ids")){
            any=true;const auto& a=part.at("infusion_ids");
            if(!a.is_array())return false;
            for(const auto& v:a){
                if(!v.is_number_integer()||v<0||v>std::numeric_limits<uint32_t>::max())return false;
                out.infusion_ids.push_back(v.get<uint32_t>());
            }
        }
        if(part.contains("infusion_attributes")){
            any=true;const auto& a=part.at("infusion_attributes");
            if(!a.is_array())return false;
            for(const auto& v:a){if(!v.is_string())return false;out.infusion_attributes.push_back(v.get<std::string>());}
        }
        if(part.contains("infusion_snapshot")){
            any=true;if(!part.at("infusion_snapshot").is_boolean())return false;
            out.infusion_snapshot=part.at("infusion_snapshot").get<bool>();
        }
        if(!str("infusion",out.infusion))return false;
        if(requirePresent&&!HasInfusionRequirements(out))return false;
        if(requirePresent&&!out.infusion.empty()&&out.infusion_ids.empty()&&out.infusion_attributes.empty()&&!out.infusion_snapshot)return false;
    }
    return ok&&(!requirePresent||any);
}
template<class Slot> void WriteComponentField(GearJson& part,CopyField field,bool armor,const Slot& value){
    auto id=[&](const char* key,uint32_t v){if(v)part[key]=v;else part.erase(key);};
    auto str=[&](const char* key,const std::string& v){if(!v.empty())part[key]=v;else part.erase(key);};
    if(field==CopyField::Stats){id("stat_id",value.stat_id);str("stat_name",value.stat_name);}
    if(field==CopyField::Upgrade){
        if(armor){id("rune_id",value.rune_id);str("rune",value.rune);}
        else {id("sigil_id",value.sigil_id);str("sigil",value.sigil);id("sigil2_id",value.sigil2_id);str("sigil2",value.sigil2);}
    }
    if(field==CopyField::Infusions){
        part["infusion_ids"]=value.infusion_ids;part["infusion_attributes"]=value.infusion_attributes;
        part["infusion_snapshot"]=value.infusion_snapshot;str("infusion",value.infusion);
    }
}
// Single-field bulk copy preserves every other recorded position, including
// opaque imported evidence in the adjacent slot.
template<class Slot> bool ApplyComponentUpgradePosition(GearJson& part,const std::string& kind,
    const std::string& slot,const Slot& source,bool armor,size_t index,int capacity){
    if(!ComponentOwnsField(kind,slot,CopyField::Upgrade)||!part.is_object())return false;
    const char* id=armor?"rune_id":index?"sigil2_id":"sigil_id";
    const char* name=armor?"rune":index?"sigil2":"sigil";
    if((part.contains(id)&&(!part.at(id).is_number_integer()||part.at(id)<0||part.at(id)>UINT32_MAX))||
       (part.contains(name)&&!part.at(name).is_string()))return false;
    Slot result{};
    if(!CopyUpgradePosition(result,source,armor,index,capacity))return false;
    const uint32_t value=armor?result.rune_id:index?result.sigil2_id:result.sigil_id;
    const auto& label=armor?result.rune:index?result.sigil2:result.sigil;
    if(value)part[id]=value;else part.erase(id);
    if(!label.empty())part[name]=label;else part.erase(name);
    return true;
}
template<class Slot> bool ApplyComponentInfusionGroupSlot(GearJson& dest,const std::string& kind,const std::string& slot,
    const Slot& source,SocketCapacity capacity){
    if(!ComponentOwnsField(kind,slot,CopyField::Infusions))return false;
    Slot value{};
    if(!ReadComponentField(dest,CopyField::Infusions,false,value,false)||!CopyInfusionGroupSlot(value,source,capacity))return false;
    WriteComponentField(dest,CopyField::Infusions,false,value);return true;
}
template<class Slot> bool ApplyComponentField(GearJson& dest,CopyField field,bool armor,
    const Slot& source,int capacity,bool capacityVerified=true){
    Slot value{};
    if(!ReadComponentField(dest,field,armor,value,false))return false;
    if(field==CopyField::Stats)CopyStats(value,source);
    else if(field==CopyField::Upgrade){if(armor)CopyRune(value,source);else CopySigils(value,source,capacity);}
    else if(field==CopyField::Infusions){if(capacity<=0||!CopyInfusions(value,source,capacity,capacityVerified))return false;}
    else return false;
    WriteComponentField(dest,field,armor,value);return true;
}
}

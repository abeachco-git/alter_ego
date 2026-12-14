#pragma once
// Shared, UI-independent infusion totals and minimum-only comparisons.
#include "EquipmentSocketEvidence.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>
#include <cstdint>
#include <limits>

namespace AlterEgo {
struct InfusionSummary {
    bool present = false;
    bool complete = true; // False if public metadata is unavailable.
    int agonyResistance = 0;
    std::map<std::string, int> stats;
    // Metadata completeness and observed socket coverage are independent.
    // A partial positive total is a lower bound, not a complete inventory.
    bool observationsComplete = true;
};
// The existing typed fields encode the two modes without a schema rewrite.
 // A mixed legacy projection must be resolved explicitly, never silently
 // prefer one side or compare both. Empty recorded slots are meaningful.
enum class InfusionMode { Slots, Totals, Conflict };
inline InfusionMode ResolveInfusionMode(bool totals,bool slots){
    return !totals?InfusionMode::Slots:slots?InfusionMode::Conflict:InfusionMode::Totals;
}
enum class InfusionConfiguration { LandA, LandB, WaterA, WaterB };
inline bool InfusionSlotEligible(const std::string& slot) {
    return slot!="Amulet"&&slot!="Relic";
}
inline const char* InfusionConfigurationLabel(InfusionConfiguration c) {
    switch(c){
    case InfusionConfiguration::LandA:return "Terrestrial Set I";
    case InfusionConfiguration::LandB:return "Terrestrial Set II";
    case InfusionConfiguration::WaterA:return "Aquatic Set I";
    case InfusionConfiguration::WaterB:return "Aquatic Set II";
    }
    return "Unknown configuration";
}
inline bool InfusionSlotInConfiguration(const std::string& slot,InfusionConfiguration c) {
    const bool water=c==InfusionConfiguration::WaterA||c==InfusionConfiguration::WaterB;
    if(slot=="Helm")return !water;
    if(slot=="HelmAquatic"||slot=="Breather")return water;
    if(slot=="WeaponA1"||slot=="WeaponA2")return c==InfusionConfiguration::LandA;
    if(slot=="WeaponB1"||slot=="WeaponB2")return c==InfusionConfiguration::LandB;
    if(slot=="WeaponAquaticA"||slot=="AquaticA")return c==InfusionConfiguration::WaterA;
    if(slot=="WeaponAquaticB"||slot=="AquaticB")return c==InfusionConfiguration::WaterB;
    return slot=="Shoulders"||slot=="Coat"||slot=="Gloves"||slot=="Leggings"||slot=="Boots"||
        slot=="Backpack"||slot=="Accessory1"||slot=="Accessory2"||slot=="Ring1"||slot=="Ring2";
}
struct LiveInfusionInputs {
    std::vector<uint32_t> ids;
    bool complete=false;
};
template<class Resolve,class NoSockets>
LiveInfusionInputs CollectLiveInfusionInputs(InfusionConfiguration config,bool verifiedTab,
                                             Resolve resolve,NoSockets noSockets,bool retrievedLists=false){
    // A complete set of exact row observations is sufficient even if the
    // source has no full-tab scope stamp. Missing rows still require that stamp.
    LiveInfusionInputs out;out.complete=true;
    for(const char* slot:{"Helm","Shoulders","Coat","Gloves","Leggings","Boots",
        "Backpack","Accessory1","Accessory2","Ring1","Ring2","WeaponA1","WeaponA2",
        "WeaponB1","WeaponB2","HelmAquatic","WeaponAquaticA","WeaponAquaticB"}){
        if(!InfusionSlotInConfiguration(slot,config))continue;
        const auto row=resolve(slot);
        if(row.ambiguous||row.physicalOnly){out.complete=false;continue;}
        if(!row.item){if(!verifiedTab)out.complete=false;continue;}
        const auto& item=*row.item;
        if(item.explicitly_empty)continue;
        if(!item.id){out.complete=false;continue;}
        for(auto id:item.infusions)if(id)out.ids.push_back(id);
        if(!SocketEvidence::RetrievedListKnown(item.infusions,verifiedTab&&retrievedLists)&&
            !SocketEvidence::InfusionsComplete(item,noSockets(item)))out.complete=false;
    }
    return out;
}
template<class HasSlot> std::vector<InfusionConfiguration> InfusionConfigurations(HasSlot has) {
    using C=InfusionConfiguration;
    const bool a=has("WeaponA1")||has("WeaponA2"),b=has("WeaponB1")||has("WeaponB2");
    const bool wa=has("WeaponAquaticA")||has("AquaticA"),wb=has("WeaponAquaticB")||has("AquaticB");
    std::vector<C> configs;
    if(a||!b)configs.push_back(C::LandA);
    if(b)configs.push_back(C::LandB);
    if(wa||(!wb&&(has("HelmAquatic")||has("Breather"))))configs.push_back(C::WaterA);
    if(wb)configs.push_back(C::WaterB);
    return configs;
}
// A retrieved list can carry positive observations without proving that
// the remaining sockets are empty. Only explicit collection completeness
// may manufacture the saved empty-list marker.
template<class Slot,class Equipment> void CaptureObservedInfusions(Slot& dst,const Equipment& src){
    dst.infusion_ids=src.infusions;
    dst.infusion_snapshot=src.infusions_observed;
}
template<class Slot> bool HasSlotInfusionData(const Slot& s) {
    return s.infusion_snapshot || !s.infusion.empty() ||
        std::any_of(s.infusion_ids.begin(),s.infusion_ids.end(),[](auto id){return id!=0;}) ||
        std::any_of(s.infusion_attributes.begin(),s.infusion_attributes.end(),[](const auto& a){return !a.empty();});
}
template<class Build> InfusionMode GetInfusionMode(const Build& b) {
    const bool totals=b.infusion_summary_present || !b.infusion_totals.empty();
    const bool slots=std::any_of(b.gear.begin(),b.gear.end(),[](const auto& entry){
        return InfusionSlotEligible(entry.first)&&HasSlotInfusionData(entry.second);
    });
    return ResolveInfusionMode(totals,slots);
}
template<class Build> void ForgetAggregateInfusions(Build& b) {
    b.infusion_summary_present=false;b.infusion_ar_total=0;
    b.infusion_stat_totals.clear();b.infusion_totals.clear();
}
template<class Build> void ForgetSlotInfusions(Build& b) {
    for(auto& entry:b.gear){
        if(!InfusionSlotEligible(entry.first))continue;
        auto& s=entry.second;s.infusion_ids.clear();s.infusion_attributes.clear();
        s.infusion_snapshot=false;s.infusion.clear();
    }
}
template<class Build> bool SetNumericInfusionTotals(Build& b,const InfusionSummary& total) {
    if(!total.complete||!total.observationsComplete)return false;
    ForgetSlotInfusions(b);ForgetAggregateInfusions(b);
    b.infusion_summary_present=true;b.infusion_ar_total=total.agonyResistance;
    b.infusion_stat_totals=total.stats;return true;
}
// Restore only infusion fields, not gear identities, stats or other edits.
// A removed gear slot is not recreated by toggling an unsaved mode.
template<class Build> void RestoreSlotInfusions(Build& b,const Build& previous) {
    ForgetSlotInfusions(b);ForgetAggregateInfusions(b);
    for(auto& entry:b.gear) {
        if(!InfusionSlotEligible(entry.first))continue;
        const auto old=previous.gear.find(entry.first);
        if(old==previous.gear.end()||old->second.item_id!=entry.second.item_id||
            old->second.weapon_type!=entry.second.weapon_type)continue;
        auto& s=entry.second;const auto& v=old->second;
        s.infusion_ids=v.infusion_ids;s.infusion_attributes=v.infusion_attributes;
        s.infusion_snapshot=v.infusion_snapshot;s.infusion=v.infusion;
    }
}
inline int AgonyRequirement(int savedTotal) {
    return std::min(150, std::max(0, savedTotal));
}
// GW2 item buffs commonly read "+9 Agony Resistance"; fall back to the
// standard "Agony Infusion +9" item name. Never infer a value from an item ID.
inline int ParseAgonyResistance(const std::string& text) {
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    size_t at = lower.find("agony resistance");
    if (at != std::string::npos) {
        size_t end = at;
        while (end > 0 && std::isspace(static_cast<unsigned char>(lower[end - 1]))) --end;
        size_t begin = end;
        while (begin > 0 && std::isdigit(static_cast<unsigned char>(lower[begin - 1]))) --begin;
        if (begin > 0 && lower[begin - 1] == '+' && begin < end)
            return std::min(1000, std::stoi(lower.substr(begin, end - begin)));
    }
    at = lower.find("agony infusion +");
    if (at != std::string::npos) {
        at += std::string("agony infusion +").size();
        size_t end = at;
        while (end < lower.size() && std::isdigit(static_cast<unsigned char>(lower[end]))) ++end;
        if (end > at) return std::min(1000, std::stoi(lower.substr(at, end - at)));
    }
    return 0;
}
// Shared cache-only item calculation for both the equipment detail and
// automatic component names. The caller owns metadata availability.
template<class Item> InfusionSummary SummarizeInfusionItem(const Item& item) {
    InfusionSummary result{true,true,0,{}};
    if(!item.details.is_object()){result.complete=false;return result;}
    int agonyAttr=0,agonyBuff=0;
    const auto infix=item.details.find("infix_upgrade");
    if(infix!=item.details.end()&&infix->is_object()){
        const auto attrs=infix->find("attributes");
        if(attrs!=infix->end()&&attrs->is_array())for(const auto& a:*attrs){
            if(!a.is_object())continue;
            const auto attr=a.value("attribute",std::string());
            const auto mod=a.find("modifier");
            if(attr.empty()||mod==a.end()||!mod->is_number())continue;
            const auto raw=mod->template get<double>();
            if(!(raw>0&&raw<=100000))continue;
            const int value=static_cast<int>(raw);
            if(attr=="AgonyResistance")agonyAttr+=value;
            else result.stats[attr=="HealingPower"?"Healing":attr]+=value;
        }
        const auto buff=infix->find("buff");
        if(buff!=infix->end()&&buff->is_object()){
            const auto desc=buff->find("description");
            if(desc!=buff->end()&&desc->is_string())
                agonyBuff=ParseAgonyResistance(desc->template get<std::string>());
        }
    }
    if(!agonyAttr&&!agonyBuff)agonyBuff=ParseAgonyResistance(item.description);
    if(!agonyAttr&&!agonyBuff)agonyBuff=ParseAgonyResistance(item.name);
    result.agonyResistance=agonyAttr?agonyAttr:agonyBuff;
    return result;
}
inline void AccumulateInfusionSummary(InfusionSummary& total,const InfusionSummary& item,int count=1){
    if(count<=0)return;
    total.present=total.present||item.present;
    total.complete=total.complete&&item.complete;
    if(!item.complete)return;
    const auto add=[count](int current,int value){
        return static_cast<int>(std::min<int64_t>(std::numeric_limits<int>::max(),int64_t(current)+int64_t(count)*value));
    };
    total.agonyResistance=add(total.agonyResistance,item.agonyResistance);
    for(const auto& [attr,value]:item.stats)total.stats[attr]=add(total.stats[attr],value);
}
// A name reports the conservative componentwise minimum, not the sum of
// mutually exclusive equipment configurations. Missing stats mean zero only
// when both summaries are complete.
inline InfusionSummary MinimumInfusionSummary(InfusionSummary a,const InfusionSummary& b){
    a.present=a.present||b.present;
    a.complete=a.complete&&b.complete;
    a.observationsComplete=a.observationsComplete&&b.observationsComplete;
    a.agonyResistance=std::min(a.agonyResistance,b.agonyResistance);
    for(auto it=a.stats.begin();it!=a.stats.end();){
        const auto other=b.stats.find(it->first);
        if(other==b.stats.end()||other->second<=0)it=a.stats.erase(it);
        else{it->second=std::min(it->second,other->second);++it;}
    }
    return a;
}
struct InfusionShortfall {
    std::string attribute; // Agony Resistance or canonical attribute name.
    int required = 0;
    int current = 0;
};
inline std::vector<InfusionShortfall> CompareInfusionTotals(
    const InfusionSummary& saved, const InfusionSummary& live) {
    std::vector<InfusionShortfall> issues;
    if (!saved.present || !saved.complete || !live.complete ||
        !saved.observationsComplete || !live.observationsComplete)
        return issues; // Unknown is not a confirmed shortage.
    const int ar = AgonyRequirement(saved.agonyResistance);
    if (ar > live.agonyResistance)
        issues.push_back({"Agony Resistance", ar, live.agonyResistance});
    for (const auto& [attr, total] : saved.stats) {
        if (total <= 0) continue;
        auto it = live.stats.find(attr);
        int actual = it == live.stats.end() ? 0 : it->second;
        if (actual < total) issues.push_back({attr, total, actual});
    }
    return issues;
}
} // namespace AlterEgo
